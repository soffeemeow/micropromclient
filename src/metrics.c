#include "metrics.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <inttypes.h>

static char* prometheus_get_metric_type_name(prometheus_metric_type_t type) {
    switch (type) {
        case PROMETHEUS_METRIC_TYPE_GAUGE:
            return "gauge";
        case PROMETHEUS_METRIC_TYPE_COUNTER:
            return "counter";
        case PROMETHEUS_METRIC_TYPE_HISTOGRAM:
            return "histogram";
        default:
            return NULL;
    }
}

static bool prometheus_is_generic_metric_type(prometheus_metric_type_t type) {
    return type == PROMETHEUS_METRIC_TYPE_COUNTER || type == PROMETHEUS_METRIC_TYPE_GAUGE;
}

bool prometheus_is_valid_metric(prometheus_metric_handle_t metric) {
    if (!metric) return false;
    if (metric->type == PROMETHEUS_METRIC_TYPE_RESERVED) return false;

    if (!metric->name) return false;
    if (metric->num_labels > 0 && !metric->label_names) return false;

    if (metric->type == PROMETHEUS_METRIC_TYPE_HISTOGRAM) {
        if (!metric->histogram) return false;
        if (!metric->histogram->buckets_ref) return false;
        if (metric->histogram->buckets_count == 0) return false;
    } else if (prometheus_is_generic_metric_type(metric->type)) {
        if (!metric->generic) return false;
    } else {
        return false;
    }

    return true;
}

// if `buffer` is `NULL`, nothing will be written anywhere
// instead just number of bytes needed to clone provided labelset will be returned
// also `cloned_labelset` will be ignored, so it can be safely set to `NULL` as well
static size_t clone_labelset(char* buffer, uint32_t length, char** src_labelset, char*** cloned_labelset) {
    if (!src_labelset || length == 0) return 0;

    size_t offset = 0;

    char** arr = (void*)buffer + offset;
    offset += sizeof(char*) * length;

    for (uint32_t i = 0; i < length; i++) {
        if (!src_labelset[i]) {
            if (buffer) {
                arr[i] = NULL;
            }
            continue;
        }
        size_t label_length = strlen(src_labelset[i]) + 1;
        if (buffer) {
            arr[i] = buffer + offset;
            memcpy(arr[i], src_labelset[i], label_length);
        }
        offset += label_length;
    }
    
    if (buffer && cloned_labelset) {
        *cloned_labelset = arr;
    }
    return offset;
}

static prometheus_err_t setup_new_metric(
    const prometheus_metric_config_t* config, 
    const prometheus_buckets_config_t* buckets, 
    prometheus_metric_type_t type, 
    prometheus_metric_handle_t* metric_return) 
{
    if (!config->name) {
        return PROMETHEUS_ERR_INVALID_ARG;
    }

    if (type == PROMETHEUS_METRIC_TYPE_RESERVED) {
        return PROMETHEUS_ERR_INVALID_ARG;
    }

    if (type == PROMETHEUS_METRIC_TYPE_HISTOGRAM && !buckets) {
        return PROMETHEUS_ERR_INVALID_ARG;
    }

    if (config->num_labels != 0 && !config->labels) {
        return PROMETHEUS_ERR_INVALID_ARG;
    }

    // alloc for substruct
    size_t substruct_size = 0;
    if (prometheus_is_generic_metric_type(type)) {
        substruct_size = sizeof(prometheus_generic_metric_values_t);
    } else if (type == PROMETHEUS_METRIC_TYPE_HISTOGRAM) {
        substruct_size = sizeof(prometheus_histogram_metric_values_t) + sizeof(float)*buckets->num_buckets;
    } else {
        return PROMETHEUS_ERR_INVALID_ARG;
    }

    // alloc for labels
    size_t labels_size = 0;
    if (config->num_labels > 0) {
        labels_size = clone_labelset(NULL, config->num_labels, config->labels, NULL);
    }

    // alloc for main struct + substruct + labels list + labels
    prometheus_metric_handle_t metric = calloc(sizeof(prometheus_metric_t) + substruct_size + labels_size, 1);

    // set substruct's pointer on address right after the main struct
    if (type == PROMETHEUS_METRIC_TYPE_HISTOGRAM) {
        metric->histogram = (void*)metric + sizeof(prometheus_metric_t);
        metric->histogram->buckets_ref = (void*)metric + sizeof(prometheus_metric_t) + sizeof(prometheus_histogram_metric_values_t);
        metric->histogram->buckets_count = buckets->num_buckets;
        for (uint32_t i = 0; i < buckets->num_buckets; i++) {
            metric->histogram->buckets_ref[i] = buckets->buckets[i];
        }
    } else {
        metric->generic = (void*)metric + sizeof(prometheus_metric_t);
    }

    // add cloned labelset after main struct and substruct
    clone_labelset(
        (void*)metric + sizeof(prometheus_metric_t) + substruct_size, 
        config->num_labels,
        config->labels,
        &metric->label_names
    );

    metric->name = config->name;
    metric->help = config->help;
    metric->num_labels = config->num_labels;
    metric->type = type;

    *metric_return = metric;

    return PROMETHEUS_OK;
}

// frees allocated memory of all structures related to this metric including itself 
prometheus_err_t prometheus_delete_metric(prometheus_metric_handle_t metric) {
    if (!metric) return PROMETHEUS_ERR_INVALID_ARG;
    if (!prometheus_is_valid_metric(metric)) return PROMETHEUS_ERR_INVALID_ARG;

    prometheus_err_t result = prometheus_metric_reset(metric);
    if (result < 0) return result;

    free(metric);

    return PROMETHEUS_OK;
}

prometheus_err_t prometheus_metric_reset(prometheus_metric_handle_t metric) {
    if (!metric) return PROMETHEUS_ERR_INVALID_ARG;
    if (!prometheus_is_valid_metric(metric)) return PROMETHEUS_ERR_INVALID_ARG;

    if (prometheus_is_generic_metric_type(metric->type)) {
        if (!metric->generic) {
            return PROMETHEUS_ERR_BROKEN_METRIC;
        }

        prometheus_generic_metric_labelset_node_t* node = metric->generic->start;
        while (node) {
            prometheus_generic_metric_labelset_node_t* next = node->next;
            free(node);
            node = next;
        }

        metric->generic->start = NULL;
        metric->generic->end = NULL;

        return PROMETHEUS_OK;
    }
    
    if (metric->type == PROMETHEUS_METRIC_TYPE_HISTOGRAM) {
        if (!metric->histogram) {
            return PROMETHEUS_ERR_BROKEN_METRIC;
        }

        prometheus_histogram_metric_labelset_node_t* node = metric->histogram->start;
        while (node) {
            prometheus_histogram_metric_labelset_node_t* next = node->next;
            free(node);
            node = next;
        }

        metric->histogram->start = NULL;
        metric->histogram->end = NULL;

        return PROMETHEUS_OK;
    }

    return PROMETHEUS_ERR_INVALID_ARG;
}

static bool is_null_labelset(uint32_t length, char** labelset) {
    if (!labelset) return true;
    
    bool all_null = true;
    for (uint32_t i = 0; i < length; i++) {
        if (labelset[i]) {
            all_null = false;
            break;
        }
    }

    return all_null;
}

static bool compare_labelsets(uint32_t length, char** labelset1, char** labelset2) {
    if (!labelset1 && !labelset2) return true;

    if (is_null_labelset(length, labelset1) && is_null_labelset(length, labelset2)) {
        return true;
    }

    if (is_null_labelset(length, labelset1) != is_null_labelset(length, labelset2)) {
        return false;
    }

    bool labelsets_equal = true;
    for (uint32_t i = 0; i < length; i++) {
        if ((!labelset1[i] && labelset2[i]) || (!labelset2[i] && labelset1[i])) {
            labelsets_equal = false;
            break;
        }

        if (strcmp(labelset1[i], labelset2[i]) != 0) {
            labelsets_equal = false;
            break;
        }
    }

    return labelsets_equal;
}

prometheus_err_t prometheus_new_counter(const prometheus_metric_config_t *config, prometheus_metric_handle_t* metric_return) {
    return setup_new_metric(config, NULL, PROMETHEUS_METRIC_TYPE_COUNTER, metric_return);
}

prometheus_err_t prometheus_new_gauge(const prometheus_metric_config_t *config, prometheus_metric_handle_t* metric_return) {
    return setup_new_metric(config, NULL, PROMETHEUS_METRIC_TYPE_GAUGE, metric_return);
}

prometheus_err_t prometheus_new_histogram(const prometheus_metric_config_t *config, const prometheus_buckets_config_t *buckets, prometheus_metric_handle_t* metric_return) {
    return setup_new_metric(config, buckets, PROMETHEUS_METRIC_TYPE_HISTOGRAM, metric_return);
}

static prometheus_generic_metric_labelset_node_t* find_or_create_generic_linked_list_node(prometheus_metric_handle_t metric, char** labels) {
    if (!metric || !metric->generic) {
        return NULL;
    }

    if (labels && is_null_labelset(metric->num_labels, labels)) {
        labels = NULL;
    }

    prometheus_generic_metric_labelset_node_t* prev_node = NULL;
    prometheus_generic_metric_labelset_node_t* node = metric->generic->start;
    while (node) {
        if (compare_labelsets(
            metric->num_labels, 
            labels, 
            node->label_values
        )) break;
        prev_node = node;
        node = node->next;
    }
    
    if (!node) {
        size_t labels_size = clone_labelset(NULL, metric->num_labels, labels, NULL);

        node = calloc(sizeof(prometheus_generic_metric_labelset_node_t) + labels_size, 1);

        if (labels_size > 0) {
            char* labelset_buffer = (void*)node + sizeof(prometheus_generic_metric_labelset_node_t);

            clone_labelset(
                labelset_buffer, 
                metric->num_labels, 
                labels,
                &node->label_values
            );
        }
        
        if (prev_node) {
            prev_node->next = node;
        } else {
            metric->generic->start = node;
        }
    }

    return node;
}

static prometheus_histogram_metric_labelset_node_t* find_or_create_histogram_linked_list_node(prometheus_metric_handle_t metric, char** labels) {
    if (!metric || !metric->histogram) {
        return NULL;
    }

    if (labels && is_null_labelset(metric->num_labels, labels)) {
        labels = NULL;
    }

    prometheus_histogram_metric_labelset_node_t* prev_node = NULL;
    prometheus_histogram_metric_labelset_node_t* node = metric->histogram->start;
    while (node) {
        if (compare_labelsets(
            metric->num_labels, 
            labels, 
            node->label_values
        )) break;
        prev_node = node;
        node = node->next;
    }
    
    if (!node) {
        size_t labels_size = clone_labelset(NULL, metric->num_labels, labels, NULL);

        node = calloc(
            sizeof(prometheus_histogram_metric_labelset_node_t) + 
            sizeof(uint64_t) * metric->histogram->buckets_count +
            labels_size,
            1
        );
        
        node->histogram_bucket_hits = (void*)node + sizeof(prometheus_histogram_metric_labelset_node_t);

        if (labels_size > 0) {
            char* labelset_buffer = (void*)node + 
                sizeof(prometheus_histogram_metric_labelset_node_t) + 
                sizeof(uint64_t) * metric->histogram->buckets_count;

            clone_labelset(
                labelset_buffer,
                metric->num_labels,
                labels,
                &node->label_values
            );
        }

        if (prev_node) {
            prev_node->next = node;
        } else {
            metric->histogram->start = node;
        }
    }

    return node;
}

// labelset with all values = `NULL` is valid labelset
// labelset of `labels` = `NULL` is the same one as of `labels[0..n]` = `NULL`
// if `labels` is not `NULL`, it must be the length of `metric->num_labels`
prometheus_err_t prometheus_generic_set(prometheus_metric_handle_t metric, char** labels, double value) {
    if (!metric) return PROMETHEUS_ERR_INVALID_ARG;
    if (!prometheus_is_generic_metric_type(metric->type)) return PROMETHEUS_ERR_INVALID_ARG;
    if (!metric->generic) return PROMETHEUS_ERR_BROKEN_METRIC;

    prometheus_generic_metric_labelset_node_t* node = find_or_create_generic_linked_list_node(metric, labels);
    if (!node) return PROMETHEUS_ERR;
    
    node->value = value;

    return PROMETHEUS_OK;
}

prometheus_err_t prometheus_histogram_observe(prometheus_metric_handle_t metric, char** labels, double value) {
    if (!metric || metric->type != PROMETHEUS_METRIC_TYPE_HISTOGRAM) return PROMETHEUS_ERR_INVALID_ARG;
    if (!metric->histogram) return PROMETHEUS_ERR_BROKEN_METRIC;

    prometheus_histogram_metric_labelset_node_t* node = find_or_create_histogram_linked_list_node(metric, labels);
    if (!node) return PROMETHEUS_ERR;

    for(uint32_t i = 0; i < metric->histogram->buckets_count; i++) {
        if (value <= metric->histogram->buckets_ref[i]) {
            node->histogram_bucket_hits[i] += 1;
        }
    }
    node->histogram_sum += value;
    node->histogram_count += 1;
    
    return PROMETHEUS_OK;
}

static int write_metric_header(char* out, size_t limit, char* name, char* help, char* type) {
    if (!out || !name || !type) return -1;

    int offset = 0;
    
    int result = snprintf(out + offset, limit - offset, "# TYPE %s %s\n", name, type);
    if (result < 0) return -1;
    offset += result;

    if (help) {
        result = snprintf(out + offset, limit - offset, "# HELP %s %s\n", name, help);
        if (result < 0) return -1;
        offset += result;
    }
    return offset;
}

static int write_labels(char* out, size_t limit, uint32_t length, char** names, char** values) {
    if (!out) return -1;
    if (!names && length != 0) return -1;
    if (!values || length == 0) return 0;

    if (is_null_labelset(length, names) || is_null_labelset(length, values)) {
        return 0;
    }
    
    int offset = 0;
    
    if ((offset + 1) < limit) {
        out[offset] = '{';
    }
    offset += 1;

    for (int i = 0; i < length; i += 1) {
        if (!names[i] || !values[i]) continue;

        if (offset > 1) {
            if ((offset + 1) < limit) {
                out[offset] = ',';
            }
            offset += 1;
        }

        int result = snprintf(out + offset, limit - offset, "%s=\"%s\"", names[i], values[i]);
        if (result < 0) return -1;
        offset += result;
    }

    if ((offset + 1) < limit) {
        out[offset] = '}';
    }
    offset += 1;

    return offset;
}

static int write_generic_metric(char* buffer, size_t limit, prometheus_metric_handle_t metric) {
    int offset = 0;

    int result = write_metric_header(
        buffer + offset,
        limit - offset,
        metric->name,
        metric->help,
        prometheus_get_metric_type_name(metric->type)
    );
    if (result < 0) return -1;
    offset += result;

    prometheus_generic_metric_labelset_node_t* node = metric->generic->start;
    while (node) {
        result = snprintf(buffer + offset, limit - offset, "%s", metric->name);
        if (result < 0) return -1;
        offset += result;

        result = write_labels(
            buffer + offset,
            limit - offset,
            metric->num_labels, 
            metric->label_names, 
            node->label_values
        );
        if (result < 0) return -1;
        offset += result;

        result = snprintf(buffer + offset, limit - offset, " %lf\n", node->value);
        if (result < 0) return -1;
        offset += result;

        node = node->next;
    }

    if ((offset + 1) < limit) {
        buffer[offset] = '\n';
    }
    offset += 1;

    return offset;
}

static int write_histogram_metric(char* buffer, size_t limit, prometheus_metric_handle_t metric) {
    int offset = 0;

    int result = write_metric_header(
        buffer + offset,
        limit - offset,
        metric->name,
        metric->help,
        prometheus_get_metric_type_name(metric->type)
    );
    if (result < 0) return -1;
    offset += result;

    // alloc memory for 
    // - label names with one extra label for "le"
    // - label values with one extra label for "le"
    // - sprintf buffer for "le" value

    void* label_buff = malloc((sizeof(char*) * (metric->num_labels+1) * 2));
    char** names_with_le = label_buff;
    char** values_with_le = label_buff + sizeof(char*) * (metric->num_labels+1);

    char le_value[64];

    names_with_le[0] = "le";
    values_with_le[0] = le_value;

    for (uint32_t j = 0; j < metric->num_labels; j++) {
        names_with_le[j + 1] = metric->label_names[j];
    }

    // #FIXME: i don't like how its all looking down there...

    prometheus_histogram_metric_labelset_node_t* node = metric->histogram->start;
    while (node) {
        for (uint32_t j = 0; j < metric->num_labels; j++) {
            values_with_le[j + 1] = node->label_values[j];
        }

        for(uint32_t i = 0; i < metric->histogram->buckets_count; i++) {
            snprintf(values_with_le[0], sizeof(le_value), "%f", metric->histogram->buckets_ref[i]);

            result = snprintf(buffer + offset, limit - offset, "%s_bucket", metric->name);
            if (result < 0) return -1;
            offset += result;

            result = write_labels(
                buffer + offset,
                limit - offset,
                metric->num_labels + 1, 
                names_with_le,
                values_with_le
            );
            if (result < 0) return -1;
            offset += result;

            result = snprintf(buffer + offset, limit - offset, " %"PRIu64"\n", node->histogram_bucket_hits[i]);
            if (result < 0) return -1;
            offset += result;
        }

        snprintf(values_with_le[0], sizeof(le_value), "+Inf");
        result = snprintf(buffer + offset, limit - offset, "%s_bucket", metric->name);
        if (result < 0) return -1;
        offset += result;

        result = write_labels(
            buffer + offset,
            limit - offset,
            metric->num_labels + 1, 
            names_with_le,
            values_with_le
        );
        if (result < 0) return -1;
        offset += result;

        result = snprintf(buffer + offset, limit - offset, " %"PRIu64"\n", node->histogram_count);
        if (result < 0) return -1;
        offset += result;


        result = snprintf(buffer + offset, limit - offset, "%s_count", metric->name);
        if (result < 0) return -1;
        offset += result;

        result = write_labels(
            buffer + offset,
            limit - offset,
            metric->num_labels, 
            metric->label_names, 
            node->label_values
        );
        if (result < 0) return -1;
        offset += result;

        result = snprintf(buffer + offset, limit - offset, " %"PRIu64"\n", node->histogram_count);
        if (result < 0) return -1;
        offset += result;

        result = snprintf(buffer + offset, limit - offset, "%s_sum", metric->name);
        if (result < 0) return -1;
        offset += result;

        result = write_labels(
            buffer + offset,
            limit - offset,
            metric->num_labels, 
            metric->label_names, 
            node->label_values
        );
        if (result < 0) return -1;
        offset += result;

        result = snprintf(buffer + offset, limit - offset, " %lf\n", node->histogram_sum);
        if (result < 0) return -1;
        offset += result;

        node = node->next;
    }

    free(label_buff);

    if ((offset + 1) < limit) {
        buffer[offset] = '\n';
    }
    offset += 1;

    return offset;
}

int prometheus_write_metric(char* buffer, size_t limit, prometheus_metric_handle_t metric) {
    if (!buffer) return PROMETHEUS_ERR_INVALID_ARG;
    if (!prometheus_is_valid_metric(metric)) return PROMETHEUS_ERR_INVALID_ARG;

    if (metric->type == PROMETHEUS_METRIC_TYPE_HISTOGRAM) {
        return write_histogram_metric(buffer, limit, metric);
    }

    if (prometheus_is_generic_metric_type(metric->type)) {
        return write_generic_metric(buffer, limit, metric);
    }

    return PROMETHEUS_ERR_INVALID_ARG;
}
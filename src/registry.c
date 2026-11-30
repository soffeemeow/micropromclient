#include "registry.h"
#include "errors.h"
#include "metrics.h"
#include <stdlib.h>
#include <stdio.h>
#include <inttypes.h>

prometheus_err_t prometheus_new_registry(const prometheus_registry_cfg_t* config, prometheus_registry_handle_t* registry_return) {
    if (!config) return PROMETHEUS_ERR_INVALID_ARG;
    if (!registry_return) return PROMETHEUS_ERR_INVALID_ARG;

    if (config->metrics_limit == 0 || config->callbacks_limit == 0) {
        return PROMETHEUS_ERR_INVALID_ARG;
    }

    size_t metrics_size = sizeof(prometheus_metric_handle_t) * config->metrics_limit;
    size_t callbacks_size = sizeof(prometheus_registry_scrape_callback_t) * config->callbacks_limit;

    prometheus_registry_handle_t registry = malloc(sizeof(prometheus_registry_t) + metrics_size + callbacks_size);

    registry->metrics = (void*)registry + sizeof(prometheus_registry_t);
    registry->callbacks = (void*)registry + sizeof(prometheus_registry_t) + metrics_size;

    for (size_t i = 0; i < registry->metrics_limit; i++) {
        registry->metrics[i] = NULL;
    }

    for (size_t i = 0; i < registry->callbacks_limit; i++) {
        registry->callbacks[i] = NULL;
    }

    registry->features = config->features;
    registry->callbacks_limit = config->callbacks_limit;
    registry->callbacks_count = 0;
    registry->metrics_limit = config->metrics_limit;
    registry->metrics_count = 0;

    *registry_return = registry;

    return PROMETHEUS_OK;
}

static int find_metric_index(prometheus_registry_handle_t registry, prometheus_metric_handle_t metric) {
    for (uint32_t i = 0; i < registry->metrics_limit; i++) {
        if (!metric && registry->metrics[i] == NULL) return i;

        if (registry->metrics[i] == NULL) continue;
        if (registry->metrics[i] == metric) {
            return i;
        }
    }
    return -1;
}

static int find_callback_index(prometheus_registry_handle_t registry, prometheus_registry_scrape_callback_t callback) {
    for (uint32_t i = 0; i < registry->callbacks_limit; i++) {
        if (!callback && registry->callbacks[i] == NULL) return i;

        if (registry->callbacks[i] == NULL) continue;
        if (registry->callbacks[i] == callback) return i;
    }
    return -1;
}

prometheus_err_t prometheus_registry_register_metric(prometheus_registry_handle_t registry, prometheus_metric_handle_t metric) {
    if (!registry || !metric) return PROMETHEUS_ERR_INVALID_ARG;

    if (registry->metrics_count + 1 > registry->metrics_limit) {
        return PROMETHEUS_ERR_OUT_OF_SPACE;
    }

    if (!prometheus_is_valid_metric(metric)) return PROMETHEUS_ERR_INVALID_ARG;

    if (registry->metrics_count > 0 && find_metric_index(registry, metric) != -1) {
        return PROMETHEUS_ERR_INVALID_ARG;
    }

    int i = find_metric_index(registry, NULL);
    if (i == -1) {
        return PROMETHEUS_ERR_OUT_OF_SPACE;
    }

    registry->metrics[i] = metric;
    registry->metrics_count += 1;

    return PROMETHEUS_OK;
}


prometheus_err_t prometheus_registry_unregister_metric(prometheus_registry_handle_t registry, prometheus_metric_handle_t metric) {
    if (!registry || !metric) return PROMETHEUS_ERR_INVALID_ARG;

    if (registry->metrics_count == 0) return PROMETHEUS_ERR_NOT_FOUND;

    int i = find_metric_index(registry, metric);
    if (i == -1) return PROMETHEUS_ERR_NOT_FOUND;

    registry->metrics[i] = NULL;
    registry->metrics_count -= 1;

    return PROMETHEUS_OK;
}

int prometheus_registry_scrape_all(char* buffer, size_t limit, prometheus_registry_handle_t registry) {
    if (!registry || !buffer) return PROMETHEUS_ERR_INVALID_ARG;

    for (uint32_t i = 0; i < registry->callbacks_limit; i++) {
        if (registry->callbacks[i] == NULL) continue;
        
        prometheus_err_t result = registry->callbacks[i]();
        
        if (result != PROMETHEUS_OK) {
            return PROMETHEUS_ERR_CALLBACK_FAIL;
        }
    }

    int offset = 0;

    for (uint32_t i = 0; i < registry->metrics_limit; i++) {
        if (!registry->metrics[i]) continue;

        int status_or_length = prometheus_write_metric(buffer + offset, limit - offset, registry->metrics[i]);
        if (status_or_length < 0) {
            return PROMETHEUS_ERR;
        }
        offset += status_or_length;
    }

    if (registry->features & PROMETHEUS_REGISTRY_FEATURES_REGISTRY_METRICS) {
        offset += snprintf(buffer + offset, limit - offset, "# TYPE registry_metrics_limit gauge\nregistry_metrics_limit %"PRIu32"\n\n", registry->metrics_limit);
        offset += snprintf(buffer + offset, limit - offset, "# TYPE registry_metrics_registered gauge\nregistry_metrics_registered %"PRIu32"\n\n", registry->metrics_count);
        offset += snprintf(buffer + offset, limit - offset, "# TYPE registry_callbacks_limit gauge\nregistry_callbacks_limit %"PRIu32"\n\n", registry->callbacks_limit);
        offset += snprintf(buffer + offset, limit - offset, "# TYPE registry_callbacks_registered gauge\nregistry_callbacks_registered %"PRIu32"\n\n", registry->callbacks_count);
    }

    // ===================================================
    // DO NOT ADD ANYTHING TO THE BUFFER AFTER THIS BLOCK!
    // vvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvv
    if (registry->features & PROMETHEUS_REGISTRY_FEATURES_SCRAPE_METRICS) {
        offset += snprintf(buffer + offset, limit - offset, "# TYPE registry_scrape_buffer_size_limit_bytes gauge\nregistry_scrape_buffer_size_limit_bytes %zu\n\n", limit);
        offset += snprintf(buffer + offset, limit - offset, "# TYPE registry_scrape_buffer_size_bytes gauge\nregistry_scrape_buffer_size_bytes ");
        int value_len = snprintf(buffer + offset, limit - offset, "%d\n", offset);
        int value_len_after = snprintf(buffer + offset, limit - offset, "%d\n", offset + value_len);
        while (value_len_after - value_len > 0) {
            value_len = value_len_after;
            value_len_after = snprintf(buffer + offset, limit - offset, "%d\n", offset + value_len);
        }
        offset += value_len_after;
    }
    // ^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^
    // DO NOT ADD ANYTHING TO THE BUFFER AFTER THIS BLOCK!
    // ===================================================

    return offset;
}

prometheus_err_t prometheus_registry_register_scrape_callback(prometheus_registry_handle_t registry, prometheus_registry_scrape_callback_t callback) {
    if (!registry || !callback) return PROMETHEUS_ERR_INVALID_ARG;

    if (registry->callbacks_count + 1 > registry->callbacks_limit) {
        return PROMETHEUS_ERR_OUT_OF_SPACE;
    }

    if (registry->callbacks_count > 0 && find_callback_index(registry, callback) != -1) {
        return PROMETHEUS_ERR_INVALID_ARG;
    }

    int i = find_callback_index(registry, NULL);
    if (i == -1) {
        return PROMETHEUS_ERR_OUT_OF_SPACE;
    }

    registry->callbacks[i] = callback;
    registry->callbacks_count += 1;

    return PROMETHEUS_OK;
}

prometheus_err_t prometheus_registry_unregister_scrape_callback(prometheus_registry_handle_t registry, prometheus_registry_scrape_callback_t callback) {
    if (!registry || !callback) return PROMETHEUS_ERR_INVALID_ARG;

    if (registry->callbacks_count == 0) return PROMETHEUS_ERR_NOT_FOUND;

    int i = find_callback_index(registry, callback);
    if (i == -1) return PROMETHEUS_ERR_NOT_FOUND;

    registry->callbacks[i] = NULL;
    registry->callbacks_count -= 1;

    return PROMETHEUS_OK;
}

#pragma once
#include <stdint.h>
#include <stddef.h>
#include "errors.h"

typedef enum {
    PROMETHEUS_METRIC_TYPE_RESERVED     = 0,
    PROMETHEUS_METRIC_TYPE_GAUGE        = 1,
    PROMETHEUS_METRIC_TYPE_COUNTER      = 2,
    PROMETHEUS_METRIC_TYPE_HISTOGRAM    = 3,
} prometheus_metric_type_t;

typedef struct prometheus_generic_metric_labelset_node_t {
    double value;                                               // metric value (counter/gauge/etc.)
    char** label_values;                                        // labelset
    struct prometheus_generic_metric_labelset_node_t* next;     // next item in the linked list
} prometheus_generic_metric_labelset_node_t;

typedef struct prometheus_histogram_metric_labelset_node_t {
    uint64_t* histogram_bucket_hits;                            // arary with per bucket number of hits 
    uint64_t histogram_count;                                   // total number of samples observed
    double histogram_sum;                                       // sum of observed samples
    char** label_values;                                        // labelset
    struct prometheus_histogram_metric_labelset_node_t* next;   // next item in the linked list
} prometheus_histogram_metric_labelset_node_t;

typedef struct prometheus_generic_metric_values_t {
    prometheus_generic_metric_labelset_node_t* start;           // start of the linked list with values per labelset
    prometheus_generic_metric_labelset_node_t* end;             // end of the linked list with values per labelset
} prometheus_generic_metric_values_t;

typedef struct prometheus_histogram_metric_values_t {    
    prometheus_histogram_metric_labelset_node_t* start;         // start of the linked list with values per labelset
    prometheus_histogram_metric_labelset_node_t* end;           // end of the linked list with values per labelset
    uint32_t buckets_count;                                     // number of buckets
    float* buckets_ref;                                         // reference values for buckets
} prometheus_histogram_metric_values_t;

typedef struct prometheus_metric_config_t {
    char* name;                                                 // name of the metric `[a-zA-Z_:][a-zA-Z0-9_:]*`
    char* help;                                                 // help message in the metric header
    uint32_t num_labels;                                        // number of labels for this metric
    char** labels;                                              // list of label names for this metric
} prometheus_metric_config_t;

typedef struct prometheus_buckets_config_t {
    uint32_t num_buckets;                                       // number of buckets
    const float* buckets;                                       // buckets values
} prometheus_buckets_config_t;

typedef struct prometheus_metric_t {
    char* name;                                                 // name of the metric
    char* help;                                                 // help message in the metric header
    char** label_names;                                         // list of label names for this metric
    prometheus_generic_metric_values_t* generic;                // if `NULL`, then not applicable to this metric `type`
    prometheus_histogram_metric_values_t* histogram;            // if `NULL`, then not applicable to this metric `type`
    uint32_t num_labels;                                        // number of labels for this metric
    prometheus_metric_type_t type;                              // type of this metric (should be used before checking `generic` or `histogram` for `NULL`)
} prometheus_metric_t;

// please don't modify internals of this struct it can blow up
// use methods from this header instead 🥺🥺🥺
typedef struct prometheus_metric_t* prometheus_metric_handle_t;

prometheus_err_t prometheus_new_counter(const prometheus_metric_config_t *config, prometheus_metric_handle_t* metric_return);
prometheus_err_t prometheus_new_gauge(const prometheus_metric_config_t *config, prometheus_metric_handle_t* metric_return);
prometheus_err_t prometheus_new_histogram(const prometheus_metric_config_t *config, const prometheus_buckets_config_t *buckets, prometheus_metric_handle_t* metric_return);

prometheus_err_t prometheus_delete_metric(prometheus_metric_handle_t metric);

bool prometheus_is_valid_metric(prometheus_metric_handle_t metric);

// set value of the metric with type `PROMETHEUS_METRIC_TYPE_GAUGE` or `PROMETHEUS_METRIC_TYPE_COUNTER`
prometheus_err_t prometheus_generic_set(prometheus_metric_handle_t metric, char** labels, double value);

// add new observation value to the metric with type `PROMETHEUS_METRIC_TYPE_HISTOGRAM`
prometheus_err_t prometheus_histogram_observe(prometheus_metric_handle_t metric, char** labels, double value);

// remove all labelsets and their values from metric 
prometheus_err_t prometheus_metric_reset(prometheus_metric_handle_t metric);

// write string representation of the metric to `buffer`
int prometheus_write_metric(char* buffer, size_t limit, prometheus_metric_handle_t metric);

#define __prometheus_histogram_num_buckets(...) (sizeof((float[]){0, ##__VA_ARGS__}) / sizeof(float)-1)

// create `prometheus_buckets_config_t` from list of floating point numbers provided via arguments
#define PROMETHEUS_HISTOGRAM_CREATE_BUCKETS(...) (prometheus_buckets_config_t) {\
    .num_buckets = __prometheus_histogram_num_buckets(__VA_ARGS__),\
    .buckets = (float[]) { __VA_ARGS__ }\
}

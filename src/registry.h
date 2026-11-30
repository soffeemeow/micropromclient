#pragma once
#include <stdint.h>
#include <stddef.h>
#include "errors.h"
#include "metrics.h"

#define PROMETHEUS_REGISTRY_FEATURES_SCRAPE_METRICS     (1 << 0)
#define PROMETHEUS_REGISTRY_FEATURES_REGISTRY_METRICS   (1 << 1)
#define PROMETHEUS_REGISTRY_FEATURES_RESERVED3          (1 << 2)
#define PROMETHEUS_REGISTRY_FEATURES_RESERVED4          (1 << 3)
#define PROMETHEUS_REGISTRY_FEATURES_RESERVED5          (1 << 4)
#define PROMETHEUS_REGISTRY_FEATURES_RESERVED6          (1 << 5)
#define PROMETHEUS_REGISTRY_FEATURES_RESERVED7          (1 << 6)
#define PROMETHEUS_REGISTRY_FEATURES_RESERVED8          (1 << 7)

typedef prometheus_err_t (*prometheus_registry_scrape_callback_t)();

typedef struct prometheus_registry_cfg_t {
    uint32_t metrics_limit;
    uint32_t callbacks_limit;
    uint8_t features;
} prometheus_registry_cfg_t;

typedef struct prometheus_registry_t {
    prometheus_metric_handle_t* metrics;
    prometheus_registry_scrape_callback_t* callbacks;
    uint32_t metrics_limit;
    uint32_t metrics_count;
    uint32_t callbacks_limit;
    uint32_t callbacks_count;
    uint8_t features;
} prometheus_registry_t;

typedef struct prometheus_registry_t* prometheus_registry_handle_t;

prometheus_err_t prometheus_new_registry(const prometheus_registry_cfg_t* config, prometheus_registry_handle_t* registry_return);

prometheus_err_t prometheus_registry_register_metric(prometheus_registry_handle_t registry, prometheus_metric_handle_t metric);
prometheus_err_t prometheus_registry_unregister_metric(prometheus_registry_handle_t registry, prometheus_metric_handle_t metric);

prometheus_err_t prometheus_registry_register_scrape_callback(prometheus_registry_handle_t registry, prometheus_registry_scrape_callback_t callback);
prometheus_err_t prometheus_registry_unregister_scrape_callback(prometheus_registry_handle_t registry, prometheus_registry_scrape_callback_t callback);

int prometheus_registry_scrape_all(char* buffer, size_t limit, prometheus_registry_handle_t registry);

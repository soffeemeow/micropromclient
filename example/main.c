#include <stdio.h>
#include <stdlib.h>
#include <inttypes.h>
#include "metrics.h"
#include "registry.h"

int main(void) {
    // define metrics configuration
    char* test_gauge_labels[2] = { "env", "sensor" };
    const prometheus_metric_config_t test_gauge_cfg = {
        .name = "some_test_gauge",
        .help = "Gauge metric we will be testing with",
        .num_labels = sizeof(test_gauge_labels) / sizeof(char*),
        .labels = test_gauge_labels,
    };

    prometheus_metric_handle_t test_gauge = NULL;
    prometheus_new_gauge(&test_gauge_cfg, &test_gauge);

    char* test_histogram_labels[2] = { "bebe", "wewe" };
    const prometheus_metric_config_t test_histogram_cfg = {
        .name = "test_histogram",
        .help = "Histogram metric to test things",
        .num_labels = sizeof(test_histogram_labels) / sizeof(char*),
        .labels = test_histogram_labels,
    };

    prometheus_buckets_config_t buckets = PROMETHEUS_HISTOGRAM_CREATE_BUCKETS(0, 0.1, 0.25, 0.5, 1.0, 2.0);

    prometheus_metric_handle_t test_histogram = NULL;
    prometheus_new_histogram(&test_histogram_cfg, &buckets, &test_histogram);

    // create registry
    const prometheus_registry_cfg_t registry_cfg = {
        .metrics_limit = 10,
        .callbacks_limit = 10,
        .features = PROMETHEUS_REGISTRY_FEATURES_SCRAPE_METRICS | PROMETHEUS_REGISTRY_FEATURES_REGISTRY_METRICS,
    };

    prometheus_registry_handle_t registry = NULL;
    prometheus_new_registry(&registry_cfg, &registry);

    // add metrics to the registry
    prometheus_registry_register_metric(registry, test_gauge);
    prometheus_registry_register_metric(registry, test_histogram);

    // observe some values
    char* labels[2];

    labels[0] = "test";
    labels[1] = "meow";
    prometheus_generic_set(test_gauge, labels, 10.0);

    labels[0] = "test";
    labels[1] = "weom";
    prometheus_generic_set(test_gauge, labels, 5.0);

    labels[0] = "blabla";
    labels[1] = NULL;
    prometheus_generic_set(test_gauge, labels, 15.0);

    labels[0] = NULL;
    labels[1] = NULL;
    prometheus_generic_set(test_gauge, labels, 20.0);
    
    prometheus_generic_set(test_gauge, NULL, 30.0);

    labels[0] = "this_is_test";
    labels[1] = "blabla";
    prometheus_histogram_observe(test_histogram, labels, 1.5);
    prometheus_histogram_observe(test_histogram, labels, 0.125);
    prometheus_histogram_observe(test_histogram, labels, 5);

    labels[0] = "other";
    labels[1] = "labelset";
    prometheus_histogram_observe(test_histogram, labels, 4);
    prometheus_histogram_observe(test_histogram, labels, 0.67);
    prometheus_histogram_observe(test_histogram, labels, 1.25);

    // allocate scrape buffer and run scrape
    const size_t alloc_size = 10000;
    
    char* buff = malloc(alloc_size);
    size_t length = prometheus_registry_scrape_all(buff, alloc_size, registry);

    printf("%s\n", buff);
    printf("scrape produced %d bytes\n", length);

    printf("\n=========================RESET=========================\n\n");

    prometheus_metric_reset(test_histogram);
    prometheus_metric_reset(test_gauge);

    labels[0] = "after_reset";
    labels[1] = "only_this_will_stay";
    prometheus_generic_set(test_gauge, labels, 30.0);

    length = prometheus_registry_scrape_all(buff, alloc_size, registry);
    
    printf("%s\n", buff);
    printf("scrape produced %d bytes\n", length);

    return 0;
}

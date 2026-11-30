#pragma once

// negative values = err, 0 = ok
typedef int prometheus_err_t;

#define PROMETHEUS_OK                   0
#define PROMETHEUS_ERR                  -1
#define PROMETHEUS_ERR_INVALID_ARG      -2
#define PROMETHEUS_ERR_BROKEN_METRIC    -3
#define PROMETHEUS_ERR_OUT_OF_SPACE     -4
#define PROMETHEUS_ERR_NOT_FOUND        -4
#define PROMETHEUS_ERR_CALLBACK_FAIL    -5

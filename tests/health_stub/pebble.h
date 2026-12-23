// Minimal HealthService interface for a host-only adapter regression test.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <time.h>
#include <string.h>
typedef enum {
  HealthMetricStepCount,
  HealthMetricSleepSeconds,
  HealthMetricHeartRateBPM
} HealthMetric;
typedef int32_t HealthValue;
typedef enum {
  HealthServiceAccessibilityMaskAvailable = 1,
  HealthServiceAccessibilityMaskNoPermission = 2,
  HealthServiceAccessibilityMaskNotSupported = 4,
  HealthServiceAccessibilityMaskNotAvailable = 8
} HealthServiceAccessibilityMask;
typedef struct {
  bool is_invalid;
  uint8_t heart_rate_bpm;
} HealthMinuteData;
HealthServiceAccessibilityMask health_service_metric_accessible(HealthMetric, time_t, time_t);
HealthValue health_service_sum_today(HealthMetric);
HealthValue health_service_sum(HealthMetric, time_t, time_t);
HealthValue health_service_peek_current_value(HealthMetric);
uint32_t health_service_get_minute_history(HealthMinuteData *, uint32_t, time_t *, time_t *);
time_t time_start_of_today(void);

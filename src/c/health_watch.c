#include "health_watch.h"

// The sensor stays under Pebble Health's control. No custom HRM sampling
// period and no upload of any measurements.
static HealthMinuteData minute_data[PULSE_MINUTES];
static time_t last_read, history_read, history_day;

void health_forget(HealthStats *out) {
  memset(out, 0, sizeof *out);
  memset(minute_data, 0, sizeof minute_data);
  last_read = history_read = history_day = 0;
}
static bool accessible(HealthStats *out, HealthMetric metric, time_t start, time_t end) {
  HealthServiceAccessibilityMask mask = health_service_metric_accessible(metric, start, end);
  if (mask & HealthServiceAccessibilityMaskNoPermission)
    out->no_permission = true;
  return (mask & HealthServiceAccessibilityMaskAvailable) != 0;
}
// Find the first UTC second of the prior local date, including 23/25-hour
// DST transition days. Avoid assuming yesterday was exactly 86400 seconds.
static time_t previous_day(time_t end) {
  time_t before = end - 1;
  struct tm target = *localtime(&before);
  time_t lo = end - 27 * 3600, hi = before;
  while (lo < hi) {
    time_t mid = lo + (hi - lo) / 2;
    struct tm t = *localtime(&mid);
    if (t.tm_year < target.tm_year || (t.tm_year == target.tm_year && t.tm_yday < target.tm_yday))
      lo = mid + 1;
    else
      hi = mid;
  }
  return lo;
}
static void read_day(HealthStats *out, unsigned i, time_t start, time_t end, bool today) {
  uint8_t bit = 1u << i;
  out->steps_mask &= ~bit;
  out->sleep_mask &= ~bit;
  if (end <= start)
    return;
  if (accessible(out, HealthMetricStepCount, start, end)) {
    HealthValue value = today ? health_service_sum_today(HealthMetricStepCount)
                              : health_service_sum(HealthMetricStepCount, start, end);
    if (value >= 0) {
      out->steps[i] = value;
      out->steps_mask |= bit;
    }
  }
  if (accessible(out, HealthMetricSleepSeconds, start, end)) {
    HealthValue value = today ? health_service_sum_today(HealthMetricSleepSeconds)
                              : health_service_sum(HealthMetricSleepSeconds, start, end);
    if (value >= 0 && value <= 27 * 3600) {
      out->sleep[i] = value;
      out->sleep_mask |= bit;
    }
  }
}
static void read_pulse(HealthStats *out, time_t now) {
  time_t window_end = now / 60 * 60;
  time_t window_start = window_end - PULSE_MINUTES * 60;
  uint8_t bpm[PULSE_MINUTES] = {0};
  out->bpm = 0;
  if (accessible(out, HealthMetricHeartRateBPM, window_start, window_end)) {
    time_t actual_start = window_start, actual_end = window_end;
    uint32_t n =
        health_service_get_minute_history(minute_data, PULSE_MINUTES, &actual_start, &actual_end);
    for (uint32_t i = 0; i < n && i < PULSE_MINUTES; i++) {
      time_t at = actual_start + i * 60;
      if (at >= window_start && at < window_end && at < actual_end && !minute_data[i].is_invalid) {
        unsigned index = (at - window_start) / 60;
        bpm[index] = minute_data[i].heart_rate_bpm;
      }
    }
  }
  pulse_summarize(bpm, out->pulse);
  if (accessible(out, HealthMetricHeartRateBPM, now, now)) {
    HealthValue value = health_service_peek_current_value(HealthMetricHeartRateBPM);
    if (value > 0 && value <= UINT8_MAX)
      out->bpm = value;
  }
  // If the current filtered value is unavailable, use a recorded minute only
  // when recent. The value is still a recent observation, not instantaneous.
  if (!out->bpm)
    for (int i = PULSE_MINUTES - 1; i >= PULSE_MINUTES - 14; i--)
      if (bpm[i]) {
        out->bpm = bpm[i];
        break;
      }
  memset(minute_data, 0, sizeof minute_data);
}
void health_read(HealthStats *out, time_t now) {
  if (last_read && now >= last_read && now / 60 == last_read / 60)
    return;
  last_read = now;
  time_t today = time_start_of_today();
  out->no_permission = false;
  read_day(out, HEALTH_DAYS - 1, today, now, true);
  // Query past full-day totals every half hour, after a date/timezone change,
  // or on the first visit to Health. The daily plots are not minute buckets.
  if (!history_read || now < history_read || now - history_read >= 1800 || history_day != today ||
      out->no_permission) {
    time_t end = today;
    for (int i = HEALTH_DAYS - 2; i >= 0; i--) {
      time_t start = previous_day(end);
      read_day(out, i, start, end, false);
      end = start;
    }
    history_read = now;
    history_day = today;
  }
  read_pulse(out, now);
  // Each metric was queried independently; a missing heart-rate permission
  // must not suppress accessible steps or sleep.
}

// Only request the selected metrics while the complication workspace is
// visible. Keep a distinct minute cache, without querying weekly totals.
static time_t comp_read_at, comp_day;
static uint8_t comp_mask;

void complication_health_forget(ComplicationHealth *out) {
  *out = (ComplicationHealth)EMPTY_COMP_HEALTH;
  comp_read_at = comp_day = 0;
  comp_mask = 0;
}

static bool comp_access(HealthMetric metric, time_t start, time_t end) {
  return (health_service_metric_accessible(metric, start, end) &
          HealthServiceAccessibilityMaskAvailable) != 0;
}

void complication_health_read(ComplicationHealth *out, uint8_t mask, time_t now) {
  if (!mask) {
    complication_health_forget(out);
    return;
  }
  time_t today = time_start_of_today();
  if (comp_read_at && now >= comp_read_at && now / 60 == comp_read_at / 60 &&
      today == comp_day && mask == comp_mask)
    return;
  comp_read_at = now;
  comp_day = today;
  comp_mask = mask;
  *out = (ComplicationHealth)EMPTY_COMP_HEALTH;
  if ((mask & COMP_H_STEPS) && today <= now && comp_access(HealthMetricStepCount, today, now)) {
    HealthValue v = health_service_sum_today(HealthMetricStepCount);
    if (v >= 0) out->steps = v;
  }
  if ((mask & COMP_H_SLEEP) && today <= now && comp_access(HealthMetricSleepSeconds, today, now)) {
    HealthValue v = health_service_sum_today(HealthMetricSleepSeconds);
    if (v >= 0 && v <= 27 * 3600) out->sleep = v;
  }
  if (!(mask & COMP_H_PULSE))
    return;
  if (comp_access(HealthMetricHeartRateBPM, now, now)) {
    HealthValue v = health_service_peek_current_value(HealthMetricHeartRateBPM);
    if (v > 0 && v <= UINT8_MAX) {
      out->bpm = v;
      return;
    }
  }
  // Same 14-minute recency criterion as Health, but only that interval.
  time_t end = now / 60 * 60, start = end - 14 * 60;
  if (comp_access(HealthMetricHeartRateBPM, start, end)) {
    HealthMinuteData recent[14];
    time_t a = start, b = end;
    uint32_t n = health_service_get_minute_history(recent, 14, &a, &b);
    for (uint32_t i = 0; i < n && i < 14; ++i) {
      time_t at = a + i * 60;
      if (at >= start && at < end && at < b && !recent[i].is_invalid && recent[i].heart_rate_bpm)
        out->bpm = recent[i].heart_rate_bpm;
    }
  }
}

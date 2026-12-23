// Host regression for the watch's data adapter, including DST and missing samples.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "../src/c/health_watch.h"
static time_t clock_now;
static unsigned calls, previous_steps, reads;
static bool deny_hr, deny_all, missing_hr;
static bool found_short_day;
static int current_hr;

time_t time_start_of_today(void) {
  struct tm t = *localtime(&clock_now);
  t.tm_hour = t.tm_min = t.tm_sec = 0;
  t.tm_isdst = -1;
  return mktime(&t);
}
HealthServiceAccessibilityMask health_service_metric_accessible(HealthMetric metric, time_t a,
                                                                time_t b) {
  calls++;
  assert(b >= a);
  if (deny_all || (deny_hr && metric == HealthMetricHeartRateBPM))
    return HealthServiceAccessibilityMaskNoPermission;
  if (missing_hr && metric == HealthMetricHeartRateBPM)
    return HealthServiceAccessibilityMaskNotAvailable;
  return HealthServiceAccessibilityMaskAvailable;
}
HealthValue health_service_sum_today(HealthMetric m) {
  return m == HealthMetricStepCount ? 6802 : 7 * 3600 + 42 * 60;
}
HealthValue health_service_sum(HealthMetric m, time_t start, time_t end) {
  assert(localtime(&start)->tm_hour == 0);
  assert(localtime(&end)->tm_hour == 0);
  if (end - start == 23 * 3600)
    found_short_day = true;
  if (m == HealthMetricStepCount) {
    previous_steps++;
    return previous_steps % 6 * 1000;
  }
  return 8 * 3600;
}
HealthValue health_service_peek_current_value(HealthMetric m) {
  (void)m;
  return current_hr;
}
uint32_t health_service_get_minute_history(HealthMinuteData *d, uint32_t max, time_t *start,
                                           time_t *end) {
  reads++;
  if (max == 14) {
    assert(*end - *start == 840);
    for (int i = 0; i < 14; i++) d[i] = (HealthMinuteData){.is_invalid = true};
    d[9] = (HealthMinuteData){.heart_rate_bpm = 74};
    d[12] = (HealthMinuteData){.heart_rate_bpm = 85};
    d[13] = (HealthMinuteData){.is_invalid = true, .heart_rate_bpm = 255};
    return 14;
  }
  assert(max == 120 && *end - *start == 7200);
  // Only newest 30 minutes available; don't remap this to the oldest bucket.
  *start = *end - 1800;
  for (int i = 0; i < 30; i++)
    d[i] = (HealthMinuteData){.is_invalid = true};
  d[1] = (HealthMinuteData){.heart_rate_bpm = 60};
  d[5] = (HealthMinuteData){.heart_rate_bpm = 80};
  d[9] = (HealthMinuteData){.heart_rate_bpm = 100};
  d[19] = (HealthMinuteData){.heart_rate_bpm = 120};
  d[28] = (HealthMinuteData){.is_invalid = true, .heart_rate_bpm = 255};
  return 30;
}
int main(void) {
  setenv("TZ", "America/New_York", 1);
  tzset();
  struct tm clock = {.tm_year = 126, .tm_mon = 2, .tm_mday = 9, .tm_hour = 12, .tm_isdst = -1};
  clock_now = mktime(&clock);
  HealthStats st = {0};
  health_read(&st, clock_now);
  assert(found_short_day && previous_steps == 6 && reads == 1);
  assert(st.steps_mask == 127 && st.sleep_mask == 127 && st.steps[6] == 6802 &&
         st.sleep[6] == 27720);
  assert(!st.pulse[0].n && !st.pulse[1].n && !st.pulse[2].n);
  PulseBox b = st.pulse[3];
  assert(b.n == 4 && b.low == 60 && b.q1 == 75 && b.median == 90 && b.q3 == 105 && b.high == 120);
  assert(st.bpm == 120); // recent fallback excludes invalid newer sample.
  unsigned prev = calls;
  health_read(&st, clock_now + 4);
  assert(calls == prev);
  clock_now += 60;
  health_read(&st, clock_now);
  assert(reads == 2 && previous_steps == 6);
  deny_hr = true;
  clock_now += 60;
  health_read(&st, clock_now);
  assert(!st.bpm && !st.pulse[3].n && st.steps_mask == 127 && st.sleep_mask == 127);
  deny_hr = false;
  missing_hr = true;
  clock_now += 60;
  health_read(&st, clock_now);
  assert(!st.bpm && !st.pulse[3].n && st.steps_mask == 127);
  deny_all = true;
  clock_now += 60;
  health_read(&st, clock_now);
  assert(st.no_permission && !st.steps_mask && !st.sleep_mask && !st.bpm);
  health_forget(&st);
  assert(!st.no_permission && !st.steps_mask && !st.sleep_mask);
  deny_all = missing_hr = false;
  ComplicationHealth ch = EMPTY_COMP_HEALTH;
  prev = calls;
  unsigned prev_reads = reads;
  complication_health_read(&ch, COMP_H_STEPS, clock_now);
  assert(ch.steps == 6802 && ch.bpm == -1 && ch.sleep == -1);
  assert(calls == prev + 1 && reads == prev_reads);
  complication_health_read(&ch, COMP_H_STEPS, clock_now+4);
  assert(calls == prev + 1);
  complication_health_read(&ch, COMP_H_PULSE, clock_now);
  assert(ch.bpm == 85 && ch.steps == -1 && reads == prev_reads+1);
  current_hr = 92;
  clock_now += 60;
  complication_health_read(&ch, COMP_H_PULSE | COMP_H_SLEEP, clock_now);
  assert(ch.bpm == 92 && ch.sleep == 27720 && reads == prev_reads+1);
  deny_hr = true;
  clock_now += 60;
  complication_health_read(&ch, COMP_H_PULSE, clock_now);
  assert(ch.bpm == -1 && reads == prev_reads+1);
  prev = calls;
  complication_health_read(&ch, 0, clock_now);
  assert(calls == prev && ch.bpm == -1 && ch.steps == -1 && ch.sleep == -1);
  puts("Complications health adapter: selected-only queries, caching, pulse fallback and permissions passed.");
  puts("Health adapter: partial history placement, sparse readings, DST, permissions and refresh "
       "cadence passed.");
  return 0;
}

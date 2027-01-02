#ifdef HOST
#include <math.h>
#include <string.h>
#else
#include <pebble.h>
#endif
#include "render.h"

// Zero denotes a malformed order. The active list can be shorter than PAGES.
int positions(uint32_t order, uint8_t *pages) {
  int n = 0, mask = 0;
  while (order) {
    int digit = order % 10;
    if (n >= PAGES || digit == 0 || digit > PAGES || (mask & (1 << digit)))
      return 0;
    mask |= 1 << digit;
    pages[n++] = digit - 1;
    order /= 10;
  }
  for (int i = 0; i < n / 2; i++) {
    uint8_t t = pages[i];
    pages[i] = pages[n - 1 - i];
    pages[n - 1 - i] = t;
  }
  return n;
}

bool complications_valid(const uint8_t *slots) {
  for (int i = 0; i < COMP_SLOTS; i++)
    if (slots[i] >= COMP_COUNT)
      return false;
  return true;
}

uint8_t complication_health_mask(const uint8_t *slots) {
  uint8_t mask = 0;
  for (int i = 0; i < COMP_SLOTS; i++) {
    if (slots[i] == COMP_STEPS) mask |= COMP_H_STEPS;
    if (slots[i] == COMP_PULSE) mask |= COMP_H_PULSE;
    if (slots[i] == COMP_SLEEP) mask |= COMP_H_SLEEP;
  }
  return mask;
}

// Mean lunar elongation plus the dominant periodic corrections. Use UTC,
// so the phase advances even without GPS or the phone. Units are 0.001 degrees.
static int sine(int md, int amplitude) {
#ifdef HOST
  return (int)(sin((md % 360000) * 3.141592653589793 / 180000.0) * amplitude);
#else
  int a = (md % 360000 + 360000) % 360000;
  return sin_lookup((a * 1024) / 5625) * amplitude / TRIG_MAX_RATIO;
#endif
}
static int mean_angle(int base, int motion, int days, int rem) {
  // motion in millionths of a degree/day
  return (base + (int)(((int64_t)days * motion) / 1000) +
          (int)(((int64_t)rem * motion) / 86400000)) %
         360000;
}
int phase_degrees(int32_t utc) {
  int t = utc - 946728000; // J2000 noon
  int d = t / 86400, r = t % 86400;
  int D = mean_angle(297850, 12190749, d, r);
  int M = mean_angle(357529, 985600, d, r);
  int L = mean_angle(134963, 13064993, d, r);
  int F = mean_angle(93272, 13229350, d, r);
  int angle = D + sine(L, 6289) + sine(2 * D - L, 1274) + sine(2 * D, 658) + sine(2 * L, 214) -
              sine(M, 2100) - sine(2 * F, 114) + sine(2 * D - 2 * L, 59) + sine(2 * D - M - L, 57) +
              sine(2 * D + L, 53) + sine(2 * D - M, 46) - sine(M - L, 41) - sine(D, 35) -
              sine(2 * M, 20);
  return ((angle + 720500) / 1000) % 360;
}

static bool track_valid(const uint8_t *track, int count) {
  for (int i = 0; i < count; i++)
    if (track[i] < 108 || track[i] > 200)
      return false;
  return true;
}
bool horizon_valid(const uint8_t *track) { return track_valid(track, 66); }
bool layered_horizon_valid(const uint8_t *track) { return track_valid(track, 99); }
bool palette_valid(const uint8_t *pal) {
  for (int i = 0; i < PALETTE_BYTES; i++)
    if (pal[i] < 192)
      return false;
  return pal[0] != pal[8] && pal[0] != pal[1];
}

bool synced_theme_valid(const SyncedTheme *theme) {
  return (theme->kind > SYNC_THEME_NONE && theme->kind <= THEME_COUNT) ||
         (theme->kind == SYNC_THEME_CUSTOM && palette_valid(theme->colors));
}

bool synced_theme_from_packet(SyncedTheme *out, int index, const uint8_t *colors) {
  SyncedTheme theme = {0};
  if (index >= 0 && index < THEME_COUNT) {
    theme.kind = index + 1;
  } else if (index == -1 && colors && palette_valid(colors)) {
    theme.kind = SYNC_THEME_CUSTOM;
    memcpy(theme.colors, colors, sizeof theme.colors);
  } else {
    return false;
  }
  *out = theme;
  return true;
}

bool settings_valid(const Settings *s) {
  uint8_t pages[PAGES];
  int n = positions(s->order, pages);
  if (s->theme >= THEME_COUNT || s->home >= PAGES || s->live > 1 || s->shake > 1 || s->colon > 1 ||
      s->metric > 1 || s->delay > 120 || s->animate > 1 || s->local > 1 || s->follow > 1 ||
      s->note[32])
    return false;
  for (int i = 0; i < n; i++)
    if (pages[i] == s->home)
      return true;
  return false;
}

// Read the exact previous persisted wire layouts. The 0.2.x uint16 order
// could not hold six digits, so the new struct is stored under a new key.
bool settings_import_legacy(Settings *dst, const uint8_t *data, int length) {
  if (length != 7 && length != 46)
    return false;
  Settings candidate = DEFAULT_PREFS;
  memcpy(&candidate, data, 7);
  if (length == 46) {
    candidate.animate = data[7];
    candidate.local = data[8];
    candidate.follow = data[9];
    candidate.order = data[10] | ((uint32_t)data[11] << 8);
    memcpy(candidate.note, data + 12, 33);
  }
  if (!settings_valid(&candidate))
    return false;
  *dst = candidate;
  return true;
}

// Type 7 quantiles, rounded to the nearest BPM for display. Ignore missing
// minute samples (0). The whiskers describe the actual observed range.
static uint8_t quantile(const uint8_t *sorted, int n, int p) {
  int rank = (n - 1) * p;
  int i = rank / 4, r = rank % 4;
  if (!r)
    return sorted[i];
  return (sorted[i] * (4 - r) + sorted[i + 1] * r + 2) / 4;
}
void pulse_summarize(const uint8_t *minute_bpm, PulseBox *out) {
  const int width = PULSE_MINUTES / PULSE_INTERVALS;
  for (int b = 0; b < PULSE_INTERVALS; b++) {
    uint8_t sorted[PULSE_MINUTES / PULSE_INTERVALS];
    int n = 0;
    for (int i = 0; i < width; i++) {
      uint8_t v = minute_bpm[b * width + i];
      if (!v)
        continue;
      int j = n++;
      while (j > 0 && sorted[j - 1] > v) {
        sorted[j] = sorted[j - 1];
        j--;
      }
      sorted[j] = v;
    }
    out[b] = (PulseBox){0};
    if (n) {
      out[b] = (PulseBox){n,
                          sorted[0],
                          quantile(sorted, n, 1),
                          quantile(sorted, n, 2),
                          quantile(sorted, n, 3),
                          sorted[n - 1]};
    }
  }
}
uint32_t history_median(const uint32_t *values, uint8_t mask, unsigned count) {
  uint32_t sorted[HEALTH_DAYS];
  unsigned n = 0;
  for (unsigned i = 0; i < count && i < HEALTH_DAYS; i++) {
    if (!(mask & (1u << i)))
      continue;
    unsigned j = n++;
    while (j > 0 && sorted[j - 1] > values[i]) {
      sorted[j] = sorted[j - 1];
      j--;
    }
    sorted[j] = values[i];
  }
  // Caller checks the mask to distinguish a missing median from a true zero.
  if (!n)
    return 0;
  uint32_t a = sorted[(n - 1) / 2], b = sorted[n / 2];
  return a + (b - a) / 2;
}

// Each record is ID, absolute expiry (little endian), label and value.
static bool catalog_text(const uint8_t *text, unsigned size) {
  bool ended = false;
  for (unsigned i = 0; i < size; i++) {
    if (!text[i]) ended = true;
    else if (ended || text[i] < 32 || text[i] > 126) return false;
  }
  return true;
}
void catalog_receive(Face *f, const uint8_t *data, unsigned size) {
  if (size % CATALOG_RECORD_BYTES || size > CATALOG_RECORD_BYTES * CATALOG_PACKET_RECORDS)
    return;
  for (unsigned offset = 0; offset < size; offset += CATALOG_RECORD_BYTES) {
    const uint8_t *record = data + offset;
    int index = record[0] - COMP_CATALOG_FIRST;
    if (index < 0 || index >= CATALOG_COUNT) continue;
    uint32_t until = (uint32_t)record[1] | (uint32_t)record[2] << 8 |
                     (uint32_t)record[3] << 16 | (uint32_t)record[4] << 24;
    const uint8_t *label = record + 5, *value = label + NATIVE_LABEL - 1;
    // The wire reserves 8/22 printable characters; both buffers add a NUL.
    if (until > INT32_MAX || !catalog_text(label, NATIVE_LABEL - 1) ||
        !catalog_text(value, NATIVE_VALUE - 1))
      continue;
    NativeReading reading = {.until = (int32_t)until};
    memcpy(reading.label, label, NATIVE_LABEL - 1);
    memcpy(reading.value, value, NATIVE_VALUE - 1);
    f->catalog[index] = reading;
  }
}
bool metric_available(int32_t now, int value, int32_t at, int ttl) {
  int64_t age = (int64_t)now - at;
  return value >= 0 && value <= 100 && at > 0 && age >= -30 && age < ttl;
}
static unsigned catalog_available(const Face *f, int mode, uint8_t *available) {
  static const uint8_t starts[] = {25, 32, 42, 50, 62, COMP_ROTATE_ALL};
  int first = 0, last = CATALOG_COUNT;
  if (mode != COMP_ROTATE_ALL) {
    int group = mode - COMP_ROTATE_POWER;
    first = starts[group] - COMP_CATALOG_FIRST;
    last = starts[group + 1] - COMP_CATALOG_FIRST;
  }
  unsigned count = 0;
  if ((mode == COMP_ROTATE_ALL || mode == COMP_ROTATE_POWER) &&
      metric_available(f->now, f->phone, f->phone_at, 155))
    available[count++] = COMP_PHONE;
  if (mode == COMP_ROTATE_ALL || mode == COMP_ROTATE_SYSTEM) {
    if (metric_available(f->now, f->cpu, f->cpu_at, 35))
      available[count++] = COMP_CPU;
    if (metric_available(f->now, f->ram, f->ram_at, 95))
      available[count++] = COMP_RAM;
    if (metric_available(f->now, f->storage, f->storage_at, 185))
      available[count++] = COMP_DISK;
  }
  if (mode == COMP_ROTATE_ALL || mode == COMP_ROTATE_DAY)
    for (int i = 0; i < 3; i++)
      if (f->oma[i].until > f->now && f->oma[i].value[0])
        available[count++] = COMP_OMA_CAL + i;
  for (int i = first; i < last; i++)
    if (f->catalog[i].until > f->now && f->catalog[i].value[0])
      available[count++] = i + COMP_CATALOG_FIRST;
  return count;
}

// Reserve fixed readings first. Each category has a disjoint set of readings,
// so only Rotate All needs to wait for the other rotations to be resolved.
void resolve_complications(const Face *f, uint8_t rows[COMP_SLOTS]) {
  memcpy(rows, f->complications, COMP_SLOTS);
  for (int mode = COMP_ROTATE_FOCUS; mode >= COMP_ROTATE_ALL; --mode) {
    if (!memchr(rows, mode, COMP_SLOTS)) continue;
    uint8_t available[CATALOG_COUNT + 7];
    unsigned count = catalog_available(f, mode, available);
    if (!count) continue; // Keep the mode ID to display its empty state.
    unsigned free_count = 0;
    for (unsigned i = 0; i < count; ++i)
      if (!memchr(rows, available[i], COMP_SLOTS))
        available[free_count++] = available[i];

    // If all candidates are taken, the original list is still intact. Prefer
    // repeating a live reading to implying there is no data for this group.
    unsigned choices = free_count ? free_count : count;
    unsigned step = f->rotation_step;
    for (int row = 0; row < COMP_SLOTS; ++row)
      if (rows[row] == mode)
        rows[row] = available[step++ % choices];
  }
}

#pragma once
#include <stdint.h>
#include <stdbool.h>

// Persisted IDs. Never reorder.
enum {
  THEME_SAULE = 6,
  THEME_EVERFOREST,
  THEME_DOT_MATRIX,
  THEME_IBM_ANSI,
  THEME_NORD,
  THEME_KANAGAWA,
  THEME_ROSE,
  THEME_RISTRETTO,
  THEME_JADE,
  THEME_MIASMA,
  THEME_COUNT
};
enum { RIDGE, SHELL, TOPO, SCOUT, SYSTEM, HEALTH, COMPLICATIONS, PAGES };
typedef struct {
  // The first seven bytes match 0.1.0.
  uint8_t theme, home, colon, shake, delay, metric, live;
  uint8_t animate, local, follow;
  uint32_t order; // decimal digits 1..7 in the chosen order
  char note[33];
} Settings;
#define DEFAULT_PREFS                                                                              \
  {.colon = 1, .shake = 1, .delay = 15, .animate = 1, .local = 1, .order = 12345}
typedef struct {
  int32_t at, rise, set, tomorrow, celsius, code;
} Weather;
typedef struct {
  int32_t at;
  int16_t m[91];
} Terrain;
typedef struct {
  int32_t at;
  uint8_t y[66];
} Horizon;
typedef struct {
  int32_t at;
  uint8_t y[99]; // far, middle and near tracks, 33 each
} LayeredHorizon;
enum { RIDGE_LAYERED, RIDGE_CLASSIC };
enum { HEALTH_DAYS = 7, PULSE_INTERVALS = 4, PULSE_MINUTES = 120 };
typedef struct {
  uint8_t n, low, q1, median, q3, high;
} PulseBox;
typedef struct {
  PulseBox pulse[PULSE_INTERVALS];
  uint32_t steps[HEALTH_DAYS], sleep[HEALTH_DAYS]; // sleep in seconds
  uint8_t steps_mask, sleep_mask, bpm;
  bool no_permission;
} HealthStats;
// Complication IDs are persisted independently; append new IDs only.
enum {
  COMP_TEMP, COMP_PULSE, COMP_SUN, COMP_STEPS, COMP_POWER, COMP_LINK,
  COMP_SLEEP, COMP_WEATHER, COMP_RAIN, COMP_ELEV, COMP_MOON, COMP_UTC,
  COMP_PHONE, COMP_CPU, COMP_RAM, COMP_DISK,
  COMP_NATIVE_1, COMP_NATIVE_2, COMP_NATIVE_3, COMP_NATIVE_4, COMP_NATIVE_5,
  COMP_OMA_CAL, COMP_OMA_MEDIA, COMP_OMA_ALARM, COMP_OMA_STATUS,
  COMP_CATALOG_FIRST,
  COMP_ROTATE_ALL = 68, COMP_ROTATE_POWER, COMP_ROTATE_SYSTEM, COMP_ROTATE_SENSORS,
  COMP_ROTATE_DAY, COMP_ROTATE_FOCUS, COMP_COUNT
};
enum { COMP_SLOTS = 3, COMP_H_STEPS = 1, COMP_H_PULSE = 2, COMP_H_SLEEP = 4 };
#define DEFAULT_COMPLICATIONS {COMP_TEMP, COMP_PULSE, COMP_SUN}
typedef struct {
  int steps, bpm, sleep; // -1 = unavailable, sleep in seconds
} ComplicationHealth;
#define EMPTY_COMP_HEALTH {-1, -1, -1}
enum { NATIVE_COUNT = 5, OMA_COUNT = 4, PALETTE_BYTES = 10, NATIVE_LABEL = 9, NATIVE_VALUE = 23 };
// Persisted format. Built-in themes use their index plus one.
enum { SYNC_THEME_NONE = 0, SYNC_THEME_CUSTOM = THEME_COUNT + 1 };
typedef struct {
  uint8_t kind;
  uint8_t colors[PALETTE_BYTES];
} SyncedTheme;
typedef struct {
  int32_t until;
  char label[NATIVE_LABEL], value[NATIVE_VALUE];
} NativeReading;
enum {
  FAV_WAIT, FAV_READY, FAV_ALLOW, FAV_EMPTY, FAV_STALE, FAV_UNAVAILABLE, FAV_NOT_SET,
  FAV_STATE_COUNT
};
enum { CATALOG_COUNT = COMP_ROTATE_ALL - COMP_CATALOG_FIRST,
       CATALOG_RECORD_BYTES = 35, CATALOG_PACKET_RECORDS = 16 };
typedef struct {
  Settings prefs;
  uint8_t complications[COMP_SLOTS];
  ComplicationHealth comp_health;
  NativeReading native[NATIVE_COUNT];
  NativeReading oma[OMA_COUNT], catalog[CATALOG_COUNT];
  uint8_t native_state[NATIVE_COUNT];
  uint16_t rotation_step;
  HealthStats health;
  Weather wx;
  Terrain topo;
  Horizon ridge;
  LayeredHorizon layers;
  uint8_t ridge_style;
  SyncedTheme synced_theme;
  bool phone_charging;
  char sync_note[33];
  int page, weekday, day, hour, minute, battery, steps, status;
  bool connected, charging, format24, ridge_notice;
  int32_t now;
  int event_hour, event_min;
  int frame, rain, phone, storage, ram, cpu, heap;
  int32_t sync_at, cpu_at, ram_at, storage_at, phone_at;
} Face;

int positions(uint32_t order, uint8_t *pages);
bool complications_valid(const uint8_t *slots);
uint8_t complication_health_mask(const uint8_t *slots);
int phase_degrees(int32_t utc);
bool horizon_valid(const uint8_t *track);
bool layered_horizon_valid(const uint8_t *track);
bool palette_valid(const uint8_t *pal);
bool synced_theme_valid(const SyncedTheme *theme);
bool synced_theme_from_packet(SyncedTheme *out, int index, const uint8_t *colors);
bool settings_valid(const Settings *s);
bool settings_import_legacy(Settings *dst, const uint8_t *data, int length);
void pulse_summarize(const uint8_t *minute_bpm, PulseBox *out);
uint32_t history_median(const uint32_t *values, uint8_t mask, unsigned count);
void draw_face(uint8_t *pixels, int stride, const Face *face);
void catalog_receive(Face *f, const uint8_t *data, unsigned size);
void resolve_complications(const Face *f, uint8_t rows[COMP_SLOTS]);
bool metric_available(int32_t now, int value, int32_t at, int ttl);

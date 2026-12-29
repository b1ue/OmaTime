#ifdef HOST
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#else
#include <pebble.h>
#endif
#include "render.h"

// Each channel is one of four intensities on Emery.
#define RGB(v) (0xc0 | (((v) >> 8) & 3) * 16 | (((v) >> 4) & 3) * 4 | ((v) & 3))
typedef struct {
  uint8_t bg, fg, accent, alt, sun, sea, ridge, shade, ink, ok;
} Palette;
#define PAL(a, b, c, d, e, f, g, h, i, j)                                                          \
  {RGB(a), RGB(b), RGB(c), RGB(d), RGB(e), RGB(f), RGB(g), RGB(h), RGB(i), RGB(j)}
static const Palette themes[] = {
    PAL(0x000, 0x223, 0x123, 0x213, 0x321, 0x122, 0x112, 0x001, 0x333, 0x231),
    PAL(0x000, 0x332, 0x222, 0x311, 0x321, 0x221, 0x211, 0x110, 0x332, 0x231),
    PAL(0x000, 0x333, 0x131, 0x123, 0x233, 0x022, 0x011, 0x001, 0x333, 0x132),
    PAL(0x001, 0x332, 0x321, 0x311, 0x331, 0x122, 0x011, 0x000, 0x333, 0x132),
    PAL(0x000, 0x223, 0x223, 0x323, 0x332, 0x232, 0x112, 0x101, 0x333, 0x232),
    PAL(0x000, 0x333, 0x222, 0x222, 0x333, 0x222, 0x111, 0x000, 0x333, 0x333),
    // Forest palettes share a moss green. Keep ochre and teal distinct on the LCD.
    [THEME_SAULE] = PAL(0x000, 0x222, 0x321, 0x221, 0x331, 0x121, 0x111, 0x010, 0x332, 0x221),
    [THEME_EVERFOREST] = PAL(0x000, 0x222, 0x132, 0x322, 0x331, 0x121, 0x122, 0x011, 0x332, 0x221),
    [THEME_DOT_MATRIX] = PAL(0x000, 0x222, 0x333, 0x222, 0x333, 0x222, 0x111, 0x000, 0x333, 0x333),
    [THEME_IBM_ANSI] = PAL(0x000, 0x222, 0x020, 0x313, 0x331, 0x022, 0x113, 0x002, 0x333, 0x131),
    [THEME_NORD] = PAL(0x001, 0x223, 0x233, 0x213, 0x332, 0x122, 0x112, 0x000, 0x333, 0x232),
    [THEME_KANAGAWA] = PAL(0x000, 0x222, 0x332, 0x311, 0x321, 0x122, 0x112, 0x001, 0x332, 0x221),
    [THEME_ROSE] = PAL(0x333, 0x111, 0x012, 0x201, 0x210, 0x212, 0x222, 0x112, 0x101, 0x011),
    [THEME_RISTRETTO] = PAL(0x000, 0x322, 0x321, 0x312, 0x331, 0x132, 0x211, 0x100, 0x333, 0x231),
    [THEME_JADE] = PAL(0x010, 0x232, 0x133, 0x322, 0x332, 0x122, 0x021, 0x011, 0x333, 0x132),
    [THEME_MIASMA] = PAL(0x000, 0x222, 0x221, 0x321, 0x331, 0x121, 0x110, 0x100, 0x332, 0x231)};
_Static_assert(sizeof themes / sizeof themes[0] == THEME_COUNT, "Missing theme");

static uint8_t *buf;
static int pitch;
static Palette p;
static uint32_t seed;
static int rng(int n) {
  seed = seed * 1664525u + 1013904223u;
  return (seed >> 10) % n;
}
static int limit(int a, int lo, int hi) { return a < lo ? lo : a > hi ? hi : a; }
static void box(int x, int y, int w, int h, uint8_t color) {
  int l = limit(x, 0, 200), r = limit(x + w, 0, 200), b = limit(y + h, 0, 228);
  if (l >= r)
    return;
  for (int i = y < 0 ? 0 : y; i < b; i++)
    memset(buf + i * pitch + l, color, r - l);
}
static void disk(int x, int y, int r, uint8_t c) {
  for (int i = -r; i <= r; i++) {
    int a = r;
    while (a * a + i * i > r * r)
      a--;
    box(x - a, y + i, 2 * a + 1, 1, c);
  }
}
// Original five-column uppercase glyphs.
static const uint8_t letters[][7] = {
    {14, 17, 19, 21, 25, 17, 14}, {4, 12, 4, 4, 4, 4, 14},      {14, 17, 1, 2, 4, 8, 31},
    {30, 1, 1, 14, 1, 1, 30},     {2, 6, 10, 18, 31, 2, 2},     {31, 16, 16, 30, 1, 1, 30},
    {14, 16, 16, 30, 17, 17, 14}, {31, 1, 2, 4, 8, 8, 8},       {14, 17, 17, 14, 17, 17, 14},
    {14, 17, 17, 15, 1, 1, 14},   {14, 17, 17, 31, 17, 17, 17}, {30, 17, 17, 30, 17, 17, 30},
    {15, 16, 16, 16, 16, 16, 15}, {30, 17, 17, 17, 17, 17, 30}, {31, 16, 16, 30, 16, 16, 31},
    {31, 16, 16, 30, 16, 16, 16}, {15, 16, 16, 23, 17, 17, 14}, {17, 17, 17, 31, 17, 17, 17},
    {14, 4, 4, 4, 4, 4, 14},      {7, 2, 2, 2, 2, 18, 12},      {17, 18, 20, 24, 20, 18, 17},
    {16, 16, 16, 16, 16, 16, 31}, {17, 27, 21, 21, 17, 17, 17}, {17, 25, 21, 19, 17, 17, 17},
    {14, 17, 17, 17, 17, 17, 14}, {30, 17, 17, 30, 16, 16, 16}, {14, 17, 17, 17, 21, 18, 13},
    {30, 17, 17, 30, 20, 18, 17}, {15, 16, 16, 14, 1, 1, 30},   {31, 4, 4, 4, 4, 4, 4},
    {17, 17, 17, 17, 17, 17, 14}, {17, 17, 17, 17, 17, 10, 4},  {17, 17, 17, 21, 21, 21, 10},
    {17, 17, 10, 4, 10, 17, 17},  {17, 17, 10, 4, 4, 4, 4},     {31, 1, 2, 4, 8, 16, 31},
    {0, 4, 4, 0, 4, 4, 0},        {0, 0, 0, 31, 0, 0, 0},       {24, 25, 2, 4, 8, 19, 3},
    {14, 17, 23, 21, 23, 16, 15}, {0, 8, 4, 2, 4, 8, 0},        {6, 9, 9, 6, 0, 0, 0},
    {0, 0, 0, 0, 0, 6, 6},        {1, 2, 2, 4, 8, 8, 16},       {0, 0, 0, 0, 0, 0, 0},
    {0, 4, 4, 31, 4, 4, 0},       {4, 15, 20, 14, 5, 30, 4},
    {14, 17, 2, 4, 4, 0, 4},      {4, 4, 4, 4, 4, 0, 4},
    {0, 4, 10, 17, 0, 0, 0}}; // + $ ? ! ^ (native favourite text)
static int glyph(char ch) {
  int k = ch >= '0' && ch <= '9' ? ch-'0' : ch >= 'A' && ch <= 'Z' ? 10+ch-'A' : 44;
  const char signs[] = ":-%@>*./";
  for (int i=0;i<8;i++) if (ch == signs[i]) return 36+i;
  const char extra[] = "+$?!^";
  for (int i=0;i<5;i++) if (ch == extra[i]) return 45+i;
  return k;
}
static void label(int x, int y, const char *s, uint8_t color, int align) {
  int w = (int)strlen(s) * 12 - 2;
  x -= align == 2 ? w : align ? w / 2 : 0;
  for (; *s; s++, x += 12) {
    int k = glyph(*s);
    for (int j = 0; j < 7; j++)
      for (int i = 0; i < 5; i++)
        if (letters[k][j] & (16 >> i))
          box(x + i * 2, y + j * 2, 2, 2, color);
  }
}
// Compact labels use the same original pixel alphabet at native resolution.
static void tiny(int x, int y, const char *s, uint8_t color, int align) {
  int w = (int)strlen(s) * 6 - 1;
  x -= align == 2 ? w : align ? w / 2 : 0;
  for (; *s; s++, x += 6) {
    int k = glyph(*s);
    for (int j = 0; j < 7; j++)
      for (int i = 0; i < 5; i++)
        if (letters[k][j] & (16 >> i))
          box(x + i, y + j, 1, 1, color);
  }
}
static const uint8_t digits[10][9] = {
    {30, 51, 51, 51, 51, 51, 51, 51, 30}, {12, 28, 60, 12, 12, 12, 12, 12, 63},
    {30, 51, 3, 6, 12, 24, 48, 48, 63},   {62, 3, 3, 3, 30, 3, 3, 3, 62},
    {6, 14, 30, 54, 54, 63, 6, 6, 6},     {63, 48, 48, 62, 3, 3, 3, 51, 30},
    {30, 48, 48, 62, 51, 51, 51, 51, 30}, {63, 3, 6, 6, 12, 12, 24, 24, 24},
    {30, 51, 51, 51, 30, 51, 51, 51, 30}, {30, 51, 51, 51, 31, 3, 3, 3, 30}};
static int hour_of(int h, bool h24) { return h24 ? h : (h + 11) % 12 + 1; }
// Rounded five-pixel lamps on a six-pixel grid. Unlit cells retain a single gray dot.
static void dot_clock(const int d[4], int y, bool colon) {
  for (int row = 0; row < 9; ++row) {
    for (int col = 0; col < 33; ++col) {
      int x = 4 + col * 6, cy = y + 3 + row * 6;
      int k = col < 16 ? (col < 9 ? 0 : 1) : (col < 24 ? 2 : 3);
      const int starts[] = {1, 8, 19, 26};
      int bit = col - starts[k] + (colon ? 0 : k < 2 ? -1 : 1);
      bool lit = bit >= 0 && bit < 6 && (digits[d[k]][row] & (32 >> bit));
      if (lit || (colon && col == 16 && (row == 2 || row == 6))) {
        box(x - 1, cy - 2, 3, 5, p.ink);
        box(x - 2, cy - 1, 5, 3, p.ink);
      } else
        box(x, cy, 1, 1, p.ridge);
    }
  }
}
static void clock_digits(const Face *f, int y) {
  int h = hour_of(f->hour, f->format24);
  int d[] = {h / 10, h % 10, f->minute / 10, f->minute % 10};
  if (f->prefs.theme == THEME_DOT_MATRIX) {
    dot_clock(d, y, f->prefs.colon);
    return;
  }
  int sep = f->prefs.colon ? 20 : 10;
  int x = (200 - 4 * 36 - 2 * 5 - sep) / 2;
  for (int i = 0; i < 4; i++) {
    for (int a = 0; a < 9; a++)
      for (int b = 0; b < 6; b++)
        if (digits[d[i]][a] & (32 >> b))
          box(x + b * 6, y + a * 6, 6, 6, p.ink);
    x += 36 + (i == 1 ? sep : 5);
  }
  if (f->prefs.colon) {
    box(96, y + 12, 8, 8, p.accent);
    box(96, y + 34, 8, 8, p.accent);
  }
}
static void bar(const Face *f) {
  const char *days[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
  char s[14];
  uint8_t pages[PAGES];
  int count = positions(f->prefs.order, pages), slot = 0;
  for (int i = 0; i < count; i++)
    if (pages[i] == f->page)
      slot = i;
  // Keep the left column within x=5..56 even when all pages are active.
  if (count > 3) {
    box(5, 4, 17, 18, p.accent);
    s[0] = '1' + slot;
    s[1] = 0;
    label(9, 6, s, p.bg, 0);
    s[0] = '/';
    s[1] = '0' + count;
    s[2] = 0;
    label(26, 6, s, p.fg, 0);
  } else
    for (int i = 0; i < count; i++) {
      int x = 5 + i * 18;
      if (i == slot)
        box(x, 4, 16, 18, p.accent);
      s[0] = '1' + i;
      s[1] = 0;
      label(x + 3, 6, s, i == slot ? p.bg : p.fg, 0);
    }
  snprintf(s, sizeof s, "%s %02d", days[f->weekday], f->day);
  label(97, 6, s, p.fg, 1);
  int c = f->charging ? p.sun : (f->battery < 20 ? p.alt : p.ok);
  snprintf(s, sizeof s, "%d", f->battery);
  label(172, 6, f->format24 ? s : (f->hour >= 12 ? "PM" : "AM"), c, 2);
  box(176, 8, 17, 10, c);
  box(193, 11, 2, 4, c);
  box(178, 10, 13, 6, p.bg);
  box(178, 10, 13 * f->battery / 100, 6, c);
  box(0, 26, 200, 1, p.ridge);
}
static void pine(int x, int y, int h) {
  box(x, y - h, 1, h, p.bg);
  for (int i = 3; i < h - 1; i++) {
    int w = (i * (3 + i % 5)) / 36 + rng(2);
    box(x - w, y - h + i, 1 + w * 2, 1, p.bg);
  }
}
static void hills(const uint8_t pts[][2], int color, int light, int snow) {
  int j = 1;
  for (int x = 0; x < 200; x++) {
    if (x > pts[j][0])
      j++;
    int x1 = pts[j - 1][0], x2 = pts[j][0], y1 = pts[j - 1][1], y2 = pts[j][1];
    int y = y1 + (x - x1) * (y2 - y1) / (x2 - x1) + rng(3);
    box(x, y, 1, 174 - y, color);
    if (y2 > y1)
      box(x, y, 1, (x2 - x) / 2 + 2 + rng(5), light);
    if (snow && y < 135)
      box(x, y, 1, 1 + rng(3), snow);
  }
}
static const char *condition(int c) {
  if (c == 0)
    return "CLEAR";
  if (c < 3)
    return "FAIR";
  if (c == 3)
    return "CLOUD";
  if (c < 50)
    return "FOG";
  if (c >= 95)
    return "STORM";
  if ((c >= 71 && c <= 77) || c == 85 || c == 86)
    return "SNOW";
  return "RAIN";
}
static bool fresh_wx(const Face *f) {
  return f->wx.at && f->now >= f->wx.at && f->now - f->wx.at < 7200;
}
static bool bridge_alive(const Face *f) {
  return f->prefs.follow && f->connected && f->sync_at > 0 && f->now + 30 >= f->sync_at &&
         f->now - f->sync_at < 180;
}
static int bridge_value(const Face *f, int value, int32_t at, int ttl) {
  return bridge_alive(f) && metric_available(f->now, value, at, ttl) ? value : -1;
}
static void moon(int x, int y, int r, int degrees) {
#ifdef HOST
  int c = (int)(1000 * cos(degrees * 3.141592653589793 / 180.0));
#else
  int c = cos_lookup(degrees * 65536 / 360) * 1000 / TRIG_MAX_RATIO;
#endif
  disk(x, y, r, p.ridge);
  disk(x, y, r - 1, p.bg);
  for (int a = 1 - r; a < r; a++) {
    int w = r - 1;
    while (w * w + a * a > (r - 1) * (r - 1))
      w--;
    int m = c * w / 1000;
    int len = w - m;
    if (len > 0)
      box(x + (degrees < 180 ? m + 1 : -w), y + a, len, 1, p.ink);
  }
}
// Linear interpolation between actual DEM samples, without a synthetic crest.
static int track_y(const uint8_t *track, int x) {
  int i = x * 32 / 199, t = x * 32 % 199;
  if (i == 32)
    return limit(track[32], 110, 201);
  return limit((track[i] * (199 - t) + track[i + 1] * t + 99) / 199, 110, 201);
}
// Shade actual terrain from its profile to the lower edge of the scene.
// Contour-like texture is decorative, based on the same silhouette.
static void real_hills(const uint8_t *track, uint8_t fill, uint8_t edge, uint8_t shade, bool near) {
  for (int x = 0; x < 200; x++) {
    int y = track_y(track, x);
    int dy = track_y(track, limit(x + 4, 0, 199)) - track_y(track, limit(x - 4, 0, 199));
    box(x, y, 1, 202 - y, fill);
    // Follow the terrain with subtle bands, getting flatter towards the base.
    int depth = 202 - y;
    for (int k = 1; k <= 3; k++) {
      int row = y + depth * k / 4;
      if (row > y + 2 && row < 201 && (near || (x % 5) < 3))
        box(x, row, 1, 1, shade);
    }
    if (dy > 1) {
      for (int j = 3; j < depth; j += 3)
        if ((x + j) % 5 == 0)
          box(x, y + j, 1, 1, shade);
    }
  }
  // The vertical part of each pixel step stays connected for a readable outline.
  int prev = track_y(track, 0);
  for (int x = 0; x < 200; x++) {
    int y = track_y(track, x);
    box(x, y < prev ? y : prev, 1, abs(y - prev) + 1, edge);
    prev = y;
  }
}
static const char *phase_name(int d) {
  const char *names[] = {"NEW",  "WAX CRES", "FIRST Q", "WAX GIB",
                         "FULL", "WAN GIB",  "LAST Q",  "WAN CRES"};
  return names[((d + 22) / 45) % 8];
}
static void scout(const Face *f) {
  int d = phase_degrees(f->now);
  label(8, 36, "SCOUT", p.ok, 0);
  label(192, 36, f->connected ? "ONLINE" : "OFFLINE", f->connected ? p.accent : p.sun, 2);
  clock_digits(f, 60);
  box(7, 123, 186, 1, p.ridge);
  // Original tiny robot. The eyes blink during the short entry animation.
  box(11, 139, 39, 26, p.accent);
  box(8, 145, 45, 13, p.accent);
  box(14, 143, 33, 18, p.bg);
  box(29, 133, 3, 7, p.accent);
  box(27, 130, 7, 5, p.sun);
  int h = (f->frame == 5 || f->frame == 6) ? 2 : 7;
  for (int i = 0; i < 2; i++)
    box(20 + 16 * i, 152 - h / 2, 5, h, p.ink);
  char s[24];
  if (fresh_wx(f) && f->rain >= 0 && f->rain <= 100) {
    snprintf(s, sizeof s, "3H POP %d%%", f->rain);
    label(63, 132, s, f->rain >= 50 ? p.sun : p.fg, 0);
  } else
    label(63, 132,
          f->battery <= 20 ? "LOW POWER"
          : f->hour < 12   ? "MORNING"
          : f->hour < 18   ? "AFTERNOON"
                           : "EVENING",
          p.fg, 0);
  if (fresh_wx(f) && f->event_hour >= 0) {
    snprintf(s, sizeof s, "%s %02d:%02d",
             f->now >= f->wx.rise && f->now < f->wx.set ? "SET" : "RISE",
             hour_of(f->event_hour, f->format24), f->event_min);
    label(63, 153, s, p.sun, 0);
  } else
    label(63, 153, !f->prefs.live ? "WX OFF" : fresh_wx(f) ? "NO SUN DATA" : "WX WAIT", p.sun, 0);
  box(7, 176, 186, 1, p.ridge);
  const char *note = (bridge_alive(f) && f->sync_note[0]) ? f->sync_note : f->prefs.note;
  if (note[0]) {
    char line[17] = {0};
    memcpy(line, note, 16);
    label(6, 184, line, p.ink, 0);
    label(6, 205, note + 16, p.ink, 0);
  } else {
    moon(28, 201, 18, d);
    label(57, 184, phase_name(d), p.fg, 0);
    label(57, 206,
          f->battery <= 20               ? "CHARGE SOON"
          : f->rain >= 50 && fresh_wx(f) ? "UMBRELLA"
          : !f->connected                ? "CHECK LINK"
          : fresh_wx(f)                  ? condition(f->wx.code)
                                         : "ON WATCH",
          p.accent, 0);
  }
}
static void metric_row(int y, const char *name, int percent, uint8_t c) {
  label(6, y, name, p.fg, 0);
  char s[12];
  bool ok = percent >= 0 && percent <= 100;
  if (ok)
    snprintf(s, sizeof s, "%d%%", percent);
  else
    strcpy(s, "--");
  if (ok)
    for (int i = 0; i < 10; i++)
      box(72 + i * 7, y + 2, 5, 10, percent > 10 * i ? c : p.ridge);
  label(195, y, s, ok ? c : p.fg, 2);
}
static bool ridge_usable(const Face *f, int32_t at) {
  return f->prefs.local && f->prefs.live && at > 0 && f->now + 30 >= at && f->topo.at <= at + 60 &&
         f->now - at < 86400;
}
static bool layered_selected(const Face *f) {
  return f->ridge_style == RIDGE_LAYERED && ridge_usable(f, f->layers.at);
}
static void system_page(const Face *f) {
  bool link = bridge_alive(f);
  label(6, 34, "SYSTEM", p.ok, 0);
  label(194, 34,
        link              ? "LINKED"
        : f->prefs.follow ? "NO SYNC"
                          : "WATCH",
        link ? p.accent : p.fg, 2);
  clock_digits(f, 56);
  box(7, 119, 186, 1, p.ridge);
  if (link) {
    metric_row(128, "PHONE", bridge_value(f,f->phone,f->phone_at,155),
               f->phone_charging ? p.sun : p.ok);
    metric_row(151, "CPU", bridge_value(f,f->cpu,f->cpu_at,35), p.accent);
    metric_row(174, "RAM", bridge_value(f,f->ram,f->ram_at,95), p.alt);
    metric_row(197, "DISK", bridge_value(f,f->storage,f->storage_at,185), p.sun);
  } else {
    metric_row(128, "WATCH", f->battery, p.ok);
    char s[16];
    snprintf(s, sizeof s, "%d KB", f->heap);
    label(6, 151, "FREE HEAP", p.fg, 0);
    label(195, 151, s, p.accent, 2);
    bool ridge = f->prefs.live && f->prefs.local;
    int32_t at[] = {f->wx.at,
                    ridge ? (layered_selected(f) ? f->layers.at : f->ridge.at) : f->topo.at};
    for (int i = 0; i < 2; i++) {
      int y = 174 + 23 * i;
      label(6, y, i ? (ridge ? "RIDGE" : "TERRAIN") : "WEATHER", p.fg, 0);
      if (!at[i] || at[i] > f->now)
        strcpy(s, f->prefs.live ? "WAIT" : "OFF");
      else {
        int age = (f->now - at[i]) / 60;
        if (age >= 1440)
          snprintf(s, sizeof s, "%dD", age / 1440);
        else
          snprintf(s, sizeof s, "%d MIN", age);
      }
      label(195, y, s, p.sun, 2);
    }
  }
}

// Health workspace. All values come from Pebble Health. No numeric sample
// is synthesized on the device when the service has no data.
static void daily_text(char *s, unsigned size, uint32_t v, bool sleep) {
  if (sleep)
    snprintf(s, size, "%luH%02lu", (unsigned long)(v / 3600), (unsigned long)(v / 60 % 60));
  else if (v < 100000)
    snprintf(s, size, "%lu", (unsigned long)v);
  else if (v < 100000000)
    snprintf(s, size, "%luK", (unsigned long)(v / 1000));
  else
    snprintf(s, size, "%luM", (unsigned long)(v / 1000000));
}
static int bpm_y(int value, int lo, int hi, int top, int bottom) {
  return bottom - (value - lo) * (bottom - top) / (hi - lo);
}
static void pulse_plot(const HealthStats *h, int y) {
  char s[20];
  label(6, y, "PULSE", p.fg, 0);
  if (h->bpm) {
    snprintf(s, sizeof s, "%u", h->bpm);
    label(6, y + 18, s, p.ink, 0);
    tiny(42, y + 23, "BPM", p.fg, 0);
  } else
    label(6, y + 18, "--", p.ink, 0);
  int lo = 255, hi = 0;
  for (int i = 0; i < PULSE_INTERVALS; i++)
    if (h->pulse[i].n) {
      if (h->pulse[i].low < lo)
        lo = h->pulse[i].low;
      if (h->pulse[i].high > hi)
        hi = h->pulse[i].high;
    }
  tiny(85, y, "2H", p.fg, 0);
  tiny(195, y, "NOW", p.fg, 2);
  if (!hi) {
    tiny(140, y + 20, "NO HISTORY", p.fg, 1);
    return;
  }
  // Round the display scale and give a constant-valued group room to breathe.
  lo = limit((lo / 10) * 10, 0, 250);
  hi = ((hi + 9) / 10) * 10;
  if (hi - lo < 20) {
    lo = limit(lo - 10, 0, 250);
    hi += 10;
  }
  snprintf(s, sizeof s, "%d-%d", lo, hi);
  tiny(140, y, s, p.alt, 1);
  int top = y + 11, bottom = y + 36;
  box(85, bottom + 1, 110, 1, p.ridge);
  for (int i = 0; i < PULSE_INTERVALS; i++) {
    const PulseBox *b = &h->pulse[i];
    int x = 98 + 28 * i;
    if (!b->n) {
      box(x - 3, y + 23, 7, 1, p.fg);
      continue;
    }
    int high = bpm_y(b->high, lo, hi, top, bottom);
    int low = bpm_y(b->low, lo, hi, top, bottom);
    int med = bpm_y(b->median, lo, hi, top, bottom);
    uint8_t c = i == PULSE_INTERVALS - 1 ? p.accent : p.alt;
    box(x, high, 1, low - high + 1, p.fg);
    box(x - 4, high, 9, 1, p.fg);
    box(x - 4, low, 9, 1, p.fg);
    if (b->n >= 3) {
      int q3 = bpm_y(b->q3, lo, hi, top, bottom);
      int q1 = bpm_y(b->q1, lo, hi, top, bottom);
      box(x - 8, q3, 17, q1 - q3 + 1, c);
      if (q1 - q3 > 1)
        box(x - 7, q3 + 1, 15, q1 - q3 - 1, p.ridge);
      box(x - 7, med, 15, 1, p.ink);
    } else {
      // Fewer than three samples: a narrow range marker and median tick.
      box(x - 5, med, 11, 2, c);
    }
  }
}
static void daily_plot(const uint32_t *v, uint8_t mask, int y, bool sleep, int weekday) {
  char s[24], value[12];
  uint8_t color = sleep ? p.alt : p.ok;
  label(6, y, sleep ? "SLEEP" : "STEPS", p.fg, 0);
  if (mask & (1u << (HEALTH_DAYS - 1)))
    daily_text(value, sizeof value, v[HEALTH_DAYS - 1], sleep);
  else
    strcpy(value, "--");
  label(6, y + 18, value, p.ink, 0);
  tiny(85, y, "7D", p.fg, 0);
  tiny(195, y, "TOD", p.ink, 2);
  if (!mask) {
    tiny(140, y + 20, "NO HISTORY", p.fg, 1);
    return;
  }
  uint32_t max = 0;
  for (int i = 0; i < HEALTH_DAYS; i++)
    if ((mask & (1u << i)) && v[i] > max)
      max = v[i];
  daily_text(value, sizeof value, max, sleep);
  snprintf(s, sizeof s, "MAX %s", value);
  tiny(140, y, s, color, 1);
  const int base = y + 28, height = 17;
  // Use 1 as a denominator for an all-zero week; a measured zero is a
  // baseline dot, a missing day is a centered dash.
  uint32_t scale = max ? max : 1;
  box(85, base + 1, 110, 1, p.ridge);
  for (int i = 0; i < HEALTH_DAYS; i++) {
    int x = 85 + 16 * i;
    char day[] = {"SMTWTFS"[(weekday + i + 1) % 7], 0};
    tiny(x + 6, y + 31, day, i == HEALTH_DAYS - 1 ? p.ink : p.fg, 1);
    if (!(mask & (1u << i))) {
      box(x + 4, y + 20, 5, 1, p.fg);
      continue;
    }
    int h = (int)((uint64_t)v[i] * height / scale);
    if (!h)
      h = 1;
    if (i == HEALTH_DAYS - 1) {
      box(x, base - h + 1, 13, h, p.ink);
      if (h > 2)
        box(x + 2, base - h + 2, 9, h - 2, color);
    } else
      box(x, base - h + 1, 13, h, color);
  }
  // Reference: median of available previous days, excluding partial today.
  if (mask & 0x3f) {
    uint32_t med = history_median(v, mask, HEALTH_DAYS - 1);
    int ref = base - (int)((uint64_t)med * height / scale);
    for (int x = 85; x < 195; x += 5)
      box(x, ref, 3, 1, p.sun);
  }
}
static void health_page(const Face *f) {
  const HealthStats *h = &f->health;
  tiny(100, 29,
       h->no_permission && !h->steps_mask && !h->sleep_mask && !h->bpm ? "ALLOW HEALTH" : "HEALTH",
       p.fg, 1);
  clock_digits(f, 38);
  box(6, 94, 188, 1, p.ridge);
  pulse_plot(h, 97);
  box(6, 138, 188, 1, p.ridge);
  daily_plot(h->steps, h->steps_mask, 141, false, f->weekday);
  box(6, 182, 188, 1, p.ridge);
  daily_plot(h->sleep, h->sleep_mask, 185, true, f->weekday);
}
static void landscape(const Face *f) {
  const Weather *w = &f->wx;
  bool fresh = fresh_wx(f);
  int frame = f->prefs.animate ? f->frame : 0;
  bool solar = fresh && w->rise > 0 && w->set > w->rise;
  int minute = f->hour * 60 + f->minute;
  int span = solar ? w->set - w->rise : 720;
  int pos = solar ? f->now - w->rise : minute - 360;
  bool night = pos < 0 || pos >= span;
  if (night) {
    int day = solar ? 86400 : 1440;
    pos = pos < 0 ? pos + day - span : pos - span;
    span = day - span;
  }
  int phase = limit(pos * 100 / (span > 0 ? span : 1), 0, 100);
  int sx = 27 + 146 * phase / 100, sy = 117 + (phase - 50) * (phase - 50) / 80;
  for (int i = 0; i < (night ? 85 : 19); i++)
    box(rng(200), 96 + rng(54), 1, 1, night ? p.fg : p.ridge);
  for (int y = 111; y < 172; y++)
    for (int x = 0; x < 200; x++)
      if ((x + y * 3) % 4 < (y - 109) / 19)
        buf[y * pitch + x] = p.ridge;
  if (night) {
    moon(sx, sy, 16, phase_degrees(f->now));
  } else {
    disk(sx, sy, 18, p.sun);
    for (int i = 0; i < 3; i++)
      box(sx - 18, sy + 3 + i * 5, 37, 1 + i % 2, p.bg);
  }
  for (int i = 0; i < (fresh && w->code >= 2 ? 33 : 9); i++) {
    int x = (rng(200) + frame * (i % 3 + 1) / 3) % 200, y = 101 + rng(38);
    box(x, y, 4 + rng(28), fresh && w->code >= 2 ? 2 : 1, i % 3 ? p.ridge : p.alt);
  }
  static const uint8_t back[][2] = {{0, 147},   {19, 133},  {29, 136},  {51, 112},
                                    {60, 123},  {66, 120},  {91, 145},  {108, 135},
                                    {125, 151}, {143, 147}, {178, 125}, {200, 138}};
  static const uint8_t front[][2] = {{0, 138},   {17, 148},  {43, 143},  {82, 165}, {97, 155},
                                     {124, 168}, {154, 151}, {167, 149}, {200, 130}};
  bool layered = layered_selected(f);
  bool classic = ridge_usable(f, f->ridge.at);
  bool local = layered || classic;
  int32_t ridge_at = layered ? f->layers.at : f->ridge.at;
  if (layered) {
    // The same projection generated all tracks. Render in distance order so
    // a nearer mountain can actually obscure the more distant terrain.
    real_hills(f->layers.y, p.ridge, night ? p.sea : p.fg, p.sea, false);
    real_hills(f->layers.y + 33, p.sea, night ? p.ridge : p.alt, p.ridge, false);
    real_hills(f->layers.y + 66, p.shade, p.accent, p.ridge, true);
  } else if (classic) {
    // Preserve the 0.3.0 scene exactly in Classic mode.
    real_hills(f->ridge.y, p.ridge, night ? p.sea : p.alt, p.sea, false);
    real_hills(f->ridge.y + 33, p.shade, p.accent, p.ridge, true);
  } else {
    hills(back, p.ridge, night ? p.sea : p.alt, p.fg);
    hills(front, p.shade, p.sea, 0);
    box(0, 172, 200, 30, p.ridge);
    for (int i = 0; i < 125; i++)
      box(rng(200), 172 + rng(30), 2 + rng(14), 1, i % 3 ? p.shade : p.sea);
    for (int i = 0; i < 24; i++)
      box(sx - 14 + rng(20) + ((frame + i) % 5) / 2, 173 + rng(26), 2 + rng(12), 1,
          night ? p.fg : p.sun);
    for (int x = 0; x < 200; x++) {
      int y = x < 112 ? 169 + x / 4 : 197 - (x - 112) / 4;
      box(x, y, 1, 203 - y, p.bg);
      if (!(x % 3))
        pine(x, y + 2, 4 + rng(x < 44 || x > 165 ? 26 : 9));
    }
    pine(8, 187, 55);
    pine(24, 187, 42);
    pine(181, 190, 44);
    pine(194, 188, 58);
  }
  if (fresh && w->code >= 51) {
    bool snow = (w->code >= 71 && w->code <= 77) || w->code == 85 || w->code == 86;
    for (int i = 0; i < 42; i++)
      box((rng(200) + frame / 2) % 200, 100 + (rng(85) + frame * (snow ? 1 : 4)) % 85, snow ? 2 : 1,
          snow ? 2 : 4, p.fg);
  }
  if (f->prefs.local && f->prefs.live) {
    const char *title =
        !local                                                                          ? "ART"
        : f->ridge_style == RIDGE_LAYERED && !layered                                   ? "BASE"
        : f->now - ridge_at > 5400 || !f->connected || f->status == 2 || f->status >= 4 ? "CACHE"
        : f->ridge_notice                                                               ? "DEM"
                                                                                        : NULL;
    if (title) {
      box(3, 96, strlen(title) * 12 + 5, 18, p.bg);
      label(6, 98, title, p.fg, 0);
    }
  }
  box(0, 202, 200, 26, p.bg);
  char t[16];
  if (fresh) {
    int temp = f->prefs.metric ? w->celsius : (w->celsius * 9 / 5 + 320);
    temp = (temp + (temp < 0 ? -5 : 5)) / 10;
    snprintf(t, sizeof t, "%d*%c", temp, f->prefs.metric ? 'C' : 'F');
    if (strlen(t) > 5)
      snprintf(t, sizeof t, "%d%c", temp, f->prefs.metric ? 'C' : 'F');
    label(3, 208, t, p.sun, 0);
    label(98, 208, condition(w->code), p.fg, 1);
    if (f->event_hour >= 0)
      snprintf(t, sizeof t, "%02d:%02d", hour_of(f->event_hour, f->format24), f->event_min);
    else
      strcpy(t, "--:--");
    label(197, 208, t, p.accent, 2);
  } else {
    const char *state = !f->prefs.live   ? "RIDGELINE"
                        : !f->connected  ? "OFFLINE"
                        : f->status == 2 ? "NO LOCATION"
                        : f->status == 3 ? "RETRY LATER"
                        : w->at          ? "STALE WX"
                                         : "UPDATING";
    label(7, 208, state, p.fg, 0);
    label(193, 208, f->format24 ? "24H" : f->hour >= 12 ? "PM" : "AM", p.accent, 2);
  }
}

static void terminal_top(const Face *f, const char *command) {
  label(7, 34, "B1UE@PT2", p.ok, 0);
  label(193, 34, command, p.accent, 2);
  clock_digits(f, 58);
  box(8, 121, 184, 1, p.ridge);
}
static void terminal_bottom(const Face *f) {
  label(7, 205, ">", p.ok, 0);
  box(22, 205, 9, 14, p.accent);
  label(43, 205, f->format24 ? "24H" : f->hour >= 12 ? "PM" : "AM", p.fg, 0);
  uint8_t colors[] = {p.accent, p.sea, p.ok, p.sun, p.alt, p.ink};
  for (int i = 0; i < 6; i++)
    box(94 + i * 17, 205, 14, 14, colors[i]);
}
static void shell(const Face *f) {
  terminal_top(f, "> DATE");
  label(7, 130, "LINK", p.fg, 0);
  label(193, 130, f->connected ? "ONLINE" : "OFFLINE", f->connected ? p.ok : p.sun, 2);
  label(7, 153, "STEPS", p.fg, 0);
  char s[16];
  if (f->steps >= 0)
    snprintf(s, sizeof s, "%d", f->steps);
  else
    strcpy(s, "--");
  label(193, 153, s, p.alt, 2);
  label(7, 176, "POWER", p.fg, 0);
  for (int i = 0; i < 10; i++)
    box(73 + i * 7, 177, 5, 12, f->battery > i * 10 ? p.accent : p.ridge);
  snprintf(s, sizeof s, "%d%%", f->battery);
  label(196, 176, s, p.ok, 2);
  terminal_bottom(f);
}

// Preserve 14px height for long provider data; compress width, not height.
static void native_text(int x, int y, const char *s, uint8_t color, bool right, bool narrow) {
  if (!narrow) {
    label(x, y, s, color, right ? 2 : 0);
    return;
  }
  if (right) x -= (int)strlen(s)*6-1;
  for (; *s; s++, x+=6) {
    int k = glyph(*s);
    for (int j=0;j<7;j++)
      for (int i=0;i<5;i++)
        if (letters[k][j] & (16>>i)) box(x+i,y+j*2,1,2,color);
  }
}
static void slot_row(const Face *f, const NativeReading *r, const char *fallback, bool alive, const char *missing, int y) {
  const char *name = r->label[0] ? r->label : fallback;
  bool valid = alive && r->until > f->now && r->value[0];
  const char *value = valid ? r->value : missing;
  // Allow at least 6px between the two fields. At maximum both fit narrowly.
  int l = strlen(name), v = strlen(value);
  bool nl = false, nv = false;
  if (l*12+v*12 > 180) {
    if (l*6+v*12 <= 180) nl = true;
    else if (l*12+v*6 <= 180) nv = true;
    else nl = nv = true;
  }
  native_text(7,y,name,p.fg,false,nl);
  native_text(193,y,value,valid ? p.accent : p.fg,true,nv);
}
static void native_row(const Face *f, int index, int y) {
  char fallback[9];
  snprintf(fallback, sizeof fallback, "FAV %d", index+1);
  static const char *states[FAV_STATE_COUNT] = {
    "WAIT", "STALE", "ALLOW", "NO DATA", "STALE", "NO SOURCE", "NOT SET"
  };
  const char *missing = f->connected ? states[f->native_state[index]] : "OFFLINE";
  slot_row(f, &f->native[index], fallback, f->connected, missing, y);
}
static void oma_row(const Face *f, int index, int y) {
  static const char *fallbacks[OMA_COUNT] = {"NEXT", "MEDIA", "ALARM", "OMA"};
  slot_row(f, &f->oma[index], fallbacks[index], bridge_alive(f), "--", y);
}
static void complication_row(const Face *f, int id, unsigned row, int y) {
  bool alive = bridge_alive(f);
  if (id >= COMP_ROTATE_ALL && id < COMP_COUNT) {
    static const char *const groups[] = {"OMA", "POWER", "SYSTEM", "SENSORS", "DAY", "FOCUS"};
    int selected = alive ? catalog_pick(f, id, row) : -1;
    if (selected < 0) {
      const NativeReading blank = {0};
      slot_row(f, &blank, groups[id - COMP_ROTATE_ALL], false, "--", y);
      return;
    }
    id = selected;
  }
  if (id >= COMP_CATALOG_FIRST && id < COMP_ROTATE_ALL) {
    slot_row(f, &f->catalog[id - COMP_CATALOG_FIRST], "OMA", alive, "--", y);
    return;
  }
  if (id >= COMP_NATIVE_1 && id <= COMP_NATIVE_5) {
    native_row(f,id-COMP_NATIVE_1,y);
    return;
  }
  if (id >= COMP_OMA_CAL && id <= COMP_OMA_STATUS) {
    oma_row(f,id-COMP_OMA_CAL,y);
    return;
  }
  const char *name = "DATA";
  char val[20] = "--";
  uint8_t c = p.alt;
  bool wx = f->prefs.live && fresh_wx(f);
  switch (id) {
  case COMP_TEMP:
    name = "TEMP";
    c = p.sun;
    if (wx) {
      int t = f->prefs.metric ? f->wx.celsius : (f->wx.celsius * 9 / 5 + 320);
      t = (t + (t < 0 ? -5 : 5)) / 10;
      snprintf(val, sizeof val, "%d*%c", t, f->prefs.metric ? 'C' : 'F');
    }
    break;
  case COMP_PULSE:
    name = "PULSE";
    c = p.alt;
    if (f->comp_health.bpm > 0 && f->comp_health.bpm <= 255)
      snprintf(val, sizeof val, "%d BPM", f->comp_health.bpm);
    break;
  case COMP_SUN:
    name = "NEXT SUN";
    c = p.sun;
    if (wx && f->event_hour >= 0 && f->event_hour < 24 && f->event_min >= 0 && f->event_min < 60) {
      name = f->now >= f->wx.rise && f->now < f->wx.set ? "SUNSET" : "SUNRISE";
      if (f->format24)
        snprintf(val, sizeof val, "%02d:%02d", f->event_hour, f->event_min);
      else
        snprintf(val, sizeof val, "%d:%02d %s", hour_of(f->event_hour, false),
                 f->event_min, f->event_hour >= 12 ? "PM" : "AM");
    }
    break;
  case COMP_STEPS:
    name = "STEPS";
    if (f->comp_health.steps >= 0)
      daily_text(val, sizeof val, f->comp_health.steps, false);
    break;
  case COMP_POWER:
    metric_row(y, "POWER", f->battery, f->charging ? p.sun : p.ok);
    return;
  case COMP_LINK:
    name = "LINK";
    c = f->connected ? p.ok : p.sun;
    strcpy(val, f->connected ? "ONLINE" : "OFFLINE");
    break;
  case COMP_SLEEP:
    name = "SLEEP";
    c = p.accent;
    if (f->comp_health.sleep >= 0 && f->comp_health.sleep <= 27 * 3600)
      daily_text(val, sizeof val, f->comp_health.sleep, true);
    break;
  case COMP_WEATHER:
    name = "WEATHER";
    c = p.sun;
    if (wx) snprintf(val, sizeof val, "%s", condition(f->wx.code));
    break;
  case COMP_RAIN:
    name = "3H POP";
    c = p.accent;
    if (wx && f->rain >= 0 && f->rain <= 100)
      snprintf(val, sizeof val, "%d%%", f->rain);
    break;
  case COMP_ELEV:
    name = "ELEV";
    c = p.sun;
    if (f->prefs.live && f->topo.at > 0 && f->now >= f->topo.at && f->now - f->topo.at < 5400) {
      int n = f->topo.m[45];
      if (!f->prefs.metric) n = (n * 32808 + (n < 0 ? -5000 : 5000)) / 10000;
      snprintf(val, sizeof val, "%d %s", n, f->prefs.metric ? "M" : "FT");
    }
    break;
  case COMP_MOON:
    name = "MOON";
    c = p.accent;
    snprintf(val, sizeof val, "%s", phase_name(phase_degrees(f->now)));
    break;
  case COMP_UTC: {
    name = "UTC";
    c = p.accent;
    int minute = (f->now / 60) % 1440;
    if (minute >= 0)
      snprintf(val, sizeof val, "%02d:%02d", minute / 60, minute % 60);
    break;
  }
  case COMP_PHONE:
    metric_row(y, "PHONE", bridge_value(f,f->phone,f->phone_at,155),
               f->phone_charging ? p.sun : p.ok);
    return;
  case COMP_CPU:
    metric_row(y, "CPU", bridge_value(f,f->cpu,f->cpu_at,35), p.accent);
    return;
  case COMP_RAM:
    metric_row(y, "RAM", bridge_value(f,f->ram,f->ram_at,95), p.alt);
    return;
  case COMP_DISK:
    metric_row(y, "DISK", bridge_value(f,f->storage,f->storage_at,185), p.sun);
    return;
  default:
    break;
  }
  label(7, y, name, p.fg, 0);
  // Worst case label plus value must fit inside the 186px row.
  // Compact the label only for unusual long values (e.g. extreme elevation).
  if (strlen(name) + strlen(val) > 15) {
    box(6, y, 187, 14, p.bg);
    tiny(7, y + 3, name, p.fg, 0);
  }
  label(193, y, val, strcmp(val, "--") ? c : p.fg, 2);
}

static void complications_page(const Face *f) {
  terminal_top(f, "> DATA");
  for (int i = 0; i < COMP_SLOTS; ++i)
    complication_row(f, f->complications[i], i, 130 + i * 23);
  terminal_bottom(f);
}
// Decorative offline relief. No elevation label until a real grid arrives.
static const int16_t demo[91] = {
    17, 22, 26, 24, 18, 10, 5,  5,  10, 12, 13, 14, 14, 12, 19, 24, 21, 12, 4,  2,  6,  16, 22,
    19, 11, 8,  5,  9,  15, 14, 9,  8,  10, 14, 21, 29, 23, 9,  4,  1,  4,  10, 16, 19, 20, 18,
    12, 13, 18, 14, 6,  2,  0,  7,  14, 19, 27, 31, 19, 9,  5,  6,  4,  4,  7,  4,  12, 15, 20,
    25, 24, 16, 9,  4,  3,  6,  11, 15, 9,  19, 18, 14, 14, 14, 13, 10, 9,  11, 14, 17, 19};
static void topo(const Face *f) {
  const int16_t *a = f->topo.at ? f->topo.m : demo;
  int low = a[0], high = a[0], above[200];
  for (int i = 1; i < 91; i++) {
    if (a[i] < low)
      low = a[i];
    if (a[i] > high)
      high = a[i];
  }
  // Square 16.67 px cells, center at (100,77). Keep fixed-point interpolation.
  int step = (high - low + 12) / 13;
  if (step < 1)
    step = 1;
  for (int y = 0; y < 100; y++) {
    int v = y * 6 / 100, dy = y * 6 % 100, prev = 0;
    for (int x = 0; x < 200; x++) {
      int u = x * 6 / 100, dx = x * 6 % 100, i = v * 13 + u;
      int z = (a[i] * (100 - dx) + a[i + 1] * dx) * (100 - dy) +
              (a[i + 13] * (100 - dx) + a[i + 14] * dx) * dy;
      int level = (z - low * 10000) / (step * 10000);
      if ((x && prev != level) || (y && above[x] != level))
        buf[(y + 27) * pitch + x] = level % 3 ? p.ridge : p.accent;
      above[x] = prev = level;
    }
  }
  box(6, 33, 20, 22, p.bg);
  label(11, 37, "N", p.ink, 0);
  if (f->topo.at && (f->now - f->topo.at > 5400 || !f->connected || f->status == 4 ||
                     f->status == 2 || f->now < f->topo.at)) {
    box(126, 33, 69, 22, p.bg);
    label(160, 37, "CACHE", p.sun, 1);
  }
  disk(100, 77, 8, p.bg);
  disk(100, 77, 6, p.sun);
  disk(100, 77, 3, p.bg);
  box(88, 77, 25, 1, p.sun);
  box(100, 65, 1, 25, p.sun);
  box(5, 126, 190, 2, p.accent);
  clock_digits(f, 136);
  box(0, 200, 200, 1, p.accent);
  if (f->topo.at) {
    int n = a[45];
    char h[16];
    if (!f->prefs.metric)
      n = (n * 32808 + (n < 0 ? -5000 : 5000)) / 10000;
    snprintf(h, sizeof h, "%d %s", n, f->prefs.metric ? "M" : "FT");
    label(5, 209, h, p.fg, 0);
    label(195, 209, f->prefs.metric ? "2.4 KM" : "1.5 MI", p.sun, 2);
  } else
    label(100, 209, "DEMO CONTOURS", p.fg, 1);
}
void draw_face(uint8_t *pixels, int stride, const Face *f) {
  pitch = stride;
  buf = pixels;
  seed = 830;
  bool custom_palette = false;
  Face selected;
  if (bridge_alive(f)) {
    if (f->synced >= 0 && f->synced < THEME_COUNT) {
      selected = *f;
      selected.prefs.theme = selected.synced;
      f = &selected;
    } else if (f->has_sync_palette && palette_valid(f->sync_palette)) {
      selected = *f;
      selected.prefs.theme = 0;
      f = &selected;
      custom_palette = true;
    }
  }
  if (custom_palette) {
    p = (Palette){f->sync_palette[0], f->sync_palette[1], f->sync_palette[2],
                  f->sync_palette[3], f->sync_palette[4], f->sync_palette[5],
                  f->sync_palette[6], f->sync_palette[7], f->sync_palette[8],
                  f->sync_palette[9]};
  } else {
    p = themes[f->prefs.theme < THEME_COUNT ? f->prefs.theme : 0];
  }
  box(0, 0, 200, 228, p.bg);
  bar(f);
  if (f->page == 0) {
    clock_digits(f, 36);
    landscape(f);
  } else if (f->page == 1)
    shell(f);
  else if (f->page == SCOUT)
    scout(f);
  else if (f->page == SYSTEM)
    system_page(f);
  else if (f->page == HEALTH)
    health_page(f);
  else if (f->page == COMPLICATIONS)
    complications_page(f);
  else
    topo(f);
  // Interleave sparse dark tones to suggest colors between LCD levels.
  if (f->prefs.theme == THEME_SAULE || f->prefs.theme == THEME_EVERFOREST) {
    bool warm = f->prefs.theme == THEME_SAULE;
    for (int y = 0; y < 228; ++y) {
      uint8_t *row = buf + y * pitch;
      for (int x = y & 1; x < 200; x += 2) {
        if (row[x] == p.bg) {
          if (!warm || !(y & 1))
            row[x] = warm || (y & 1) ? RGB(0x011) : RGB(0x111);
        } else if (row[x] == p.ink)
          row[x] = RGB(0x222);
        else if (row[x] == p.sun)
          row[x] = RGB(0x321);
        else if (row[x] == p.alt)
          row[x] = warm ? RGB(0x121) : RGB(0x311);
        else if (row[x] == p.ok)
          row[x] = RGB(0x121);
        else if (row[x] == p.accent)
          row[x] = warm ? RGB(0x221) : RGB(0x122);
      }
    }
  }
}

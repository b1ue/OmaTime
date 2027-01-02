#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../src/c/render.h"
static uint8_t pixels[228][208];
static uint8_t comparison[228][208];
static int differences(int start, int end) {
  int count = 0;
  for (int y = start; y < end; y++)
    for (int x = 0; x < 200; x++)
      count += pixels[y][x] != comparison[y][x];
  return count;
}
static void ridge_checks(void) {
  Face f = {.prefs = DEFAULT_PREFS,
            .weekday = 1,
            .day = 21,
            .hour = 12,
            .minute = 40,
            .format24 = true,
            .connected = true,
            .battery = 100,
            .now = 1800000000,
            .event_hour = -1,
            .status = 1};
  f.prefs.live = 1;
  f.prefs.animate = 0;
  f.ridge_style = RIDGE_CLASSIC;
  f.topo.at = f.ridge.at = f.now;
  for (int i = 0; i < 33; i++) {
    f.ridge.y[i] = 140;
    f.ridge.y[33 + i] = 171;
  }
  assert(horizon_valid(f.ridge.y));
  draw_face(&pixels[0][0], 208, &f);
  memcpy(comparison, pixels, sizeof comparison);

  // The receipt badge must affect only its own rectangle.
  f.ridge_notice = true;
  draw_face(&pixels[0][0], 208, &f);
  assert(differences(96, 114) > 50);
  assert(!differences(0, 96) && !differences(114, 228));
  f.ridge_notice = false;
  draw_face(&pixels[0][0], 208, &f);
  assert(!differences(0, 228));

  // A disconnected cache stays visible after the successful-update badge clears.
  f.connected = false;
  draw_face(&pixels[0][0], 208, &f);
  assert(differences(96, 114) > 50);
  assert(!differences(114, 202));
  f.connected = true;

  // Changing the profiles must change the actual lower landscape, not a badge.
  for (int i = 0; i < 33; i++) {
    f.ridge.y[i] = 110 + i % 7 * 5;
    f.ridge.y[i + 33] = 147 + i % 11 * 4;
  }
  draw_face(&pixels[0][0], 208, &f);
  assert(differences(115, 202) > 2000);
  assert(differences(172, 202) > 500);

  // Original artwork remains a selectable fallback. Expired data uses it,
  // with an ART label rather than claiming a fresh DEM.
  f.prefs.local = 0;
  draw_face(&pixels[0][0], 208, &f);
  assert(differences(172, 202) > 1000);
  memcpy(comparison, pixels, sizeof comparison);
  f.prefs.local = 1;
  f.ridge.at = f.now - 86400;
  draw_face(&pixels[0][0], 208, &f);
  assert(differences(96, 114) > 50);
  assert(!differences(114, 202));

  f.ridge.y[0] = 0;
  assert(!horizon_valid(f.ridge.y));
  f.ridge.y[0] = 108;
  f.ridge.y[65] = 201;
  assert(!horizon_valid(f.ridge.y));

  // Layered and Classic share timestamps and source, but draw different terrain.
  f.ridge.at = f.now;
  f.ridge.y[65] = 171;
  f.ridge.y[0] = 140;
  f.layers.at = f.now;
  for (int i = 0; i < 99; i++) f.layers.y[i] = 130 + (i / 33) * 12 + (i % 7) * 3;
  assert(layered_horizon_valid(f.layers.y));
  draw_face(&pixels[0][0], 208, &f);
  memcpy(comparison, pixels, sizeof comparison);
  f.ridge_style = RIDGE_LAYERED;
  draw_face(&pixels[0][0], 208, &f);
  assert(differences(114, 202) > 1500);
  memcpy(comparison, pixels, sizeof comparison);
  f.ridge_notice = true;
  draw_face(&pixels[0][0], 208, &f);
  assert(differences(96, 114) > 50 && !differences(114, 228));
  f.ridge_notice = false;
  f.connected = false;
  draw_face(&pixels[0][0], 208, &f);
  assert(differences(96, 114) > 50 && !differences(114, 202));
  f.connected = true;
  f.layers.at = 0;
  f.ridge_style = RIDGE_CLASSIC;
  draw_face(&pixels[0][0], 208, &f);
  memcpy(comparison, pixels, sizeof comparison);
  f.ridge_style = RIDGE_LAYERED;
  draw_face(&pixels[0][0], 208, &f);
  assert(differences(96, 114) > 50 && !differences(114, 202));
  f.layers.y[98] = 201;
  assert(!layered_horizon_valid(f.layers.y));
  puts("Ridgeline badge, live terrain change, cache, fallback and packet checks passed.");
}
static void model_checks(void) {
  Settings s = DEFAULT_PREFS;
  uint8_t old[46] = {9, 2, 0, 1, 15, 1, 1, 1, 1, 0, 0, 0};
  uint16_t order = 3521;
  old[10] = order & 255;
  old[11] = order >> 8;
  memcpy(old + 12, "OLD NOTE", 9);
  assert(settings_import_legacy(&s, old, 46));
  assert(s.order == 3521 && s.home == 2 && s.theme == 9 && s.metric == 1 &&
         !strcmp(s.note, "OLD NOTE"));
  assert(settings_import_legacy(&s, old, 7) && s.order == 12345 && !s.note[0]);
  assert(!settings_import_legacy(&s, old, 10));
  s.order = 654321;
  s.home = 5;
  assert(settings_valid(&s));
  s.order = 12345;
  assert(!settings_valid(&s));
  uint8_t bpm[PULSE_MINUTES] = {0};
  bpm[0] = 100;
  bpm[2] = 60;
  bpm[4] = 120;
  bpm[7] = 80;
  bpm[36] = 91;
  PulseBox b[PULSE_INTERVALS];
  pulse_summarize(bpm, b);
  assert(b[0].n == 4 && b[0].low == 60 && b[0].q1 == 75 && b[0].median == 90 && b[0].q3 == 105 &&
         b[0].high == 120);
  assert(b[1].n == 1 && b[1].low == 91 && b[1].q1 == 91 && b[1].high == 91);
  assert(!b[2].n && !b[3].n);
  uint32_t days[7] = {0, 70, 20, 100, 12, 800, 999};
  assert(history_median(days, 0x07, 6) == 20);
  assert(history_median(days, 0x0f, 6) == 45);
  assert(history_median(days, 0x7f, 6) == 45); // excludes partial current day
  assert(history_median(days, 0x01, 6) == 0);
  assert(history_median(days, 0x00, 6) == 0);
  puts("Health model: old settings migration, seven workspaces, quantiles, gaps and median passed.");
}
static void complication_checks(void) {
  Face f = {.prefs = DEFAULT_PREFS, .complications = DEFAULT_COMPLICATIONS,
            .comp_health = {6802, 82, 27720}, .connected = true,
            .now = 1797712920, .hour = 16, .minute = 42, .format24 = true,
            .event_hour = 17, .event_min = 21, .battery = 87,
            .steps = 6802};
  f.prefs.order = 1234567;
  f.prefs.live = 1;
  f.wx = (Weather){f.now-60, f.now-32000, f.now+2340, f.now+52200, 89, 0};
  f.page = SHELL;
  draw_face(&pixels[0][0], 208, &f);
  memcpy(comparison, pixels, sizeof comparison);
  f.page = COMPLICATIONS;
  draw_face(&pixels[0][0], 208, &f);
  assert(!differences(58, 125) && !differences(205, 228));
  assert(differences(130, 199) > 100);
  memcpy(comparison, pixels, sizeof comparison);
  f.comp_health.bpm = 98;
  draw_face(&pixels[0][0], 208, &f);
  assert(differences(153, 167) > 0 && !differences(0,153) && !differences(167,228));
  f.comp_health.bpm = -1;
  draw_face(&pixels[0][0], 208, &f);
  assert(differences(153, 167) > 0 && !differences(0,153) && !differences(167,228));
  f.comp_health.bpm = 82;
  f.prefs.live = 0;
  draw_face(&pixels[0][0], 208, &f);
  assert(differences(130,153) && differences(176,199) && !differences(153,176));
  puts("Complications: shared shell clock/footer, independent metric redraws and missing data passed.");
}
static void native_checks(void) {
  Face f = {.prefs=DEFAULT_PREFS,.page=COMPLICATIONS,.hour=16,.minute=42,.battery=87,
            .format24=true,.connected=true,.now=1797712920,.complications={COMP_NATIVE_1,COMP_NATIVE_2,COMP_POWER}};
  f.prefs.order=1234567;
  f.native[0]=(NativeReading){.until=f.now+60,.label="SPY",.value="$612.34"};
  f.native[1]=(NativeReading){.until=f.now+120,.label="SPY %",.value="+0.85%"};
  draw_face(&pixels[0][0],208,&f);
  memcpy(comparison,pixels,sizeof comparison);
  strcpy(f.native[0].value,"$613.99");
  draw_face(&pixels[0][0],208,&f);
  assert(differences(130,144)>0 && !differences(0,130) && !differences(144,228));
  strcpy(f.native[0].label,"LONGNAME");
  strcpy(f.native[0].value,"VALUE THAT IS LONG ...");
  draw_face(&pixels[0][0],208,&f);
  assert(differences(130,144)>0 && !differences(144,228));
  strcpy(f.native[0].label,"SPY");
  strcpy(f.native[0].value,"$612.34");
  f.native[0].until=f.now;
  draw_face(&pixels[0][0],208,&f);
  assert(differences(130,144)>0 && !differences(144,228));
  memcpy(comparison,pixels,sizeof comparison);
  strcpy(f.native[0].value,"$999.99");
  draw_face(&pixels[0][0],208,&f);
  assert(!differences(0,228));
  f.connected=false;
  draw_face(&pixels[0][0],208,&f);
  assert(differences(153,167)>0 && differences(130,144)>0);
  puts("Native readings: stock glyphs, long-value fit, expiry and disconnect passed.");
}
static void expect_rows(const Face *f, int first, int second, int third) {
  uint8_t rows[COMP_SLOTS];
  resolve_complications(f, rows);
  assert(rows[0] == first && rows[1] == second && rows[2] == third);
}

static void catalog_checks(void) {
  Face f = {.now = 1000};
  uint8_t packet[CATALOG_RECORD_BYTES * 2] = {
    25, 0x4c, 0x04, 0, 0, 'B','A','T',' ','T','E','M','P', '3','0','*','C',
    [CATALOG_RECORD_BYTES] = 27, 0x4c, 0x04, 0, 0, 'W',0,0,0,0,0,0,0, '1',' ','W'
  };
  catalog_receive(&f, packet, sizeof packet);
  assert(!strcmp(f.catalog[0].label, "BAT TEMP"));
  assert(!strcmp(f.catalog[0].value, "30*C"));
  f.complications[0] = f.complications[1] = COMP_ROTATE_POWER;
  f.complications[2] = COMP_ROTATE_SYSTEM;
  expect_rows(&f, 25, 27, COMP_ROTATE_SYSTEM);
  f.rotation_step++;
  expect_rows(&f, 27, 25, COMP_ROTATE_SYSTEM);
  f.phone = 30;
  f.phone_at = f.now;
  f.complications[2] = COMP_ROTATE_POWER;
  expect_rows(&f, 25, 27, COMP_PHONE);

  // A fixed reading in the last row still takes precedence. Two rows with
  // the same rotation alternate even when separated by the fixed row.
  f.complications[2] = COMP_PHONE;
  expect_rows(&f, 27, 25, COMP_PHONE);
  f.complications[1] = COMP_PHONE;
  f.complications[2] = COMP_ROTATE_POWER;
  expect_rows(&f, 27, COMP_PHONE, 25);
  f.rotation_step++;
  expect_rows(&f, 25, COMP_PHONE, 27);

  // Resolve the narrower rotation first, even when Rotate All comes first.
  f.complications[0] = COMP_ROTATE_ALL;
  f.now = 1100;
  expect_rows(&f, COMP_PHONE, COMP_PHONE, COMP_PHONE);
  f.complications[1] = COMP_CPU;
  f.cpu = 0;
  f.cpu_at = f.now;
  f.oma[0] = (NativeReading){.until=1101, .value="MEETING"};
  expect_rows(&f, COMP_OMA_CAL, COMP_CPU, COMP_PHONE);
  f.now++;
  expect_rows(&f, COMP_PHONE, COMP_CPU, COMP_PHONE);
  f.now = 1155;
  expect_rows(&f, COMP_ROTATE_ALL, COMP_CPU, COMP_ROTATE_POWER);
  f.complications[0] = f.complications[2] = COMP_CPU;
  expect_rows(&f, COMP_CPU, COMP_CPU, COMP_CPU);
  packet[5] = '\n';
  catalog_receive(&f, packet, sizeof packet);
  assert(!strcmp(f.catalog[0].label, "BAT TEMP"));
  catalog_receive(&f, packet, sizeof packet - 1);
  assert(f.catalog[0].until == 1100);
  puts("Complication rotations passed fixed-row, overlap, expiry and fallback checks.");
}
static void bridge_checks(void) {
  Face f = {.prefs=DEFAULT_PREFS,.page=SYSTEM,.hour=12,.minute=30,.battery=87,
            .format24=true,.connected=true,.now=1797712920,
            .phone=82,.cpu=42,.ram=61,.storage=20};
  f.prefs.follow=1;
  f.prefs.order=1234567;
  f.sync_at=f.cpu_at=f.ram_at=f.storage_at=f.phone_at=f.now-1;
  draw_face(&pixels[0][0],208,&f);
  memcpy(comparison,pixels,sizeof comparison);
  f.cpu_at=f.now-36; // only CPU expired, no damage to other metrics
  draw_face(&pixels[0][0],208,&f);
  assert(differences(151,165)>0 && !differences(0,151) && !differences(165,228));
  memcpy(comparison,pixels,sizeof comparison);
  f.cpu=99;
  draw_face(&pixels[0][0],208,&f);
  assert(!differences(0,228));
  f.cpu_at=f.now-1;
  draw_face(&pixels[0][0],208,&f);
  assert(differences(151,165)>0 && !differences(165,228));
  f.page=COMPLICATIONS;
  f.complications[0]=COMP_CPU;
  f.complications[1]=COMP_RAM;
  f.complications[2]=COMP_PHONE;
  draw_face(&pixels[0][0],208,&f);
  memcpy(comparison,pixels,sizeof comparison);
  f.cpu_at=0;
  draw_face(&pixels[0][0],208,&f);
  assert(differences(130,144)>0 && !differences(144,228));
  // A saved palette can outlive the bridge. Rotations must still hide stale data.
  f.complications[0] = COMP_ROTATE_ALL;
  f.complications[1] = COMP_ROTATE_SYSTEM;
  f.complications[2] = COMP_ROTATE_POWER;
  f.sync_at = f.now - 180;
  draw_face(&pixels[0][0],208,&f);
  memcpy(comparison,pixels,sizeof comparison);
  f.sync_at = f.now;
  f.connected = false;
  draw_face(&pixels[0][0],208,&f);
  assert(!differences(130,190));
  f.connected = true;
  draw_face(&pixels[0][0],208,&f);
  assert(differences(130,144) && differences(153,167) && differences(176,190));
  puts("Bridge metrics: independent expiration and recovery in System and Complications passed.");
}
static void omalauncher_v4_checks(void) {
  Face f = {.prefs=DEFAULT_PREFS,.page=SCOUT,.hour=12,.minute=30,.battery=87,
            .format24=true,.connected=true,.now=1797712920,
            .phone=82,.cpu=42,.ram=61,.storage=20};
  f.prefs.follow=1;
  f.prefs.order=1234567;
  f.sync_at=f.cpu_at=f.ram_at=f.storage_at=f.phone_at=f.now-1;

  // Dynamic 10-byte palette overrides manual theme (and disables Dot Matrix clock style).
  uint8_t custom[PALETTE_BYTES]={0xc0,0xee,0xf3,0xf8,0xfc,0xcf,0xd5,0xc4,0xff,0xdc};
  assert(palette_valid(custom));
  uint8_t bad_pal[PALETTE_BYTES]={0xc0,0xc0,0xf3,0xf8,0xfc,0xcf,0xd5,0xc4,0xff,0xdc};
  assert(!palette_valid(bad_pal));
  for (int theme = 0; theme < THEME_COUNT; theme++) {
    f.prefs.theme = theme;
    draw_face(&pixels[0][0],208,&f);
    memcpy(comparison,pixels,sizeof comparison);
    f.prefs.theme = (theme + 1) % THEME_COUNT;
    assert(synced_theme_from_packet(&f.synced_theme, theme, NULL));
    draw_face(&pixels[0][0],208,&f);
    assert(!differences(0,228));
    assert(f.prefs.theme == (theme + 1) % THEME_COUNT);
    f.synced_theme.kind = SYNC_THEME_NONE;
  }
  f.prefs.theme=THEME_DOT_MATRIX;
  draw_face(&pixels[0][0],208,&f);
  memcpy(comparison,pixels,sizeof comparison);
  assert(synced_theme_from_packet(&f.synced_theme, -1, custom));
  draw_face(&pixels[0][0],208,&f);
  assert(differences(0,228)>500);

  // Dynamic Scout note overrides manual note when bridge is alive.
  memcpy(comparison,pixels,sizeof comparison);
  strcpy(f.sync_note,"CODEX BUILD OK");
  draw_face(&pixels[0][0],208,&f);
  assert(differences(177,228)>40 && !differences(0,176));

  // Phone charging changes PHONE bar color on System page.
  f.page=SYSTEM;
  draw_face(&pixels[0][0],208,&f);
  memcpy(comparison,pixels,sizeof comparison);
  f.phone_charging=true;
  draw_face(&pixels[0][0],208,&f);
  assert(differences(128,144)>20 && !differences(145,228));

  // Omalauncher complication slots render and expire independently.
  f.page=COMPLICATIONS;
  f.complications[0]=COMP_OMA_CAL;
  f.complications[1]=COMP_OMA_MEDIA;
  f.complications[2]=COMP_OMA_STATUS;
  f.oma[0]=(NativeReading){.until=f.now+120,.label="NEXT",.value="14:00 STANDUP"};
  f.oma[1]=(NativeReading){.until=f.now+120,.label="PLAY",.value="AROUND THE WORLD"};
  f.oma[3]=(NativeReading){.until=f.now+120,.label="AGENTS",.value="CODEX+AGY"};
  draw_face(&pixels[0][0],208,&f);
  memcpy(comparison,pixels,sizeof comparison);
  f.oma[1].until=f.now;
  draw_face(&pixels[0][0],208,&f);
  assert(differences(153,167)>20 && !differences(130,144) && !differences(176,190));
  puts("Omalauncher 0.4.0: dynamic palette, live Scout note, charging color and Oma slots passed.");
}
static void synced_theme_checks(void) {
  Face f = {.prefs=DEFAULT_PREFS,.page=SYSTEM,.hour=12,.minute=30,.battery=87,
            .format24=true,.connected=true,.now=1797712920,.phone=82};
  f.prefs.follow = 1;
  f.sync_at = f.phone_at = f.now - 1;
  assert(!synced_theme_valid(&f.synced_theme));
  assert(synced_theme_from_packet(&f.synced_theme, THEME_ROSE, NULL));
  draw_face(&pixels[0][0],208,&f);
  memcpy(comparison,pixels,sizeof comparison);
  f.sync_at = 0; // Initial paint after relaunch, before the helper replies.
  draw_face(&pixels[0][0],208,&f);
  assert(!differences(0,27) && differences(128,144)>20);
  f.connected = false;
  draw_face(&pixels[0][0],208,&f);
  assert(!differences(0,27));

  const uint8_t custom[PALETTE_BYTES] = {0xc3,0xee,0xf3,0xf8,0xfc,0xcf,0xd5,0xc4,0xff,0xdc};
  assert(synced_theme_from_packet(&f.synced_theme, -1, custom));
  const uint8_t invalid[PALETTE_BYTES] = {0};
  assert(!synced_theme_from_packet(&f.synced_theme, -1, invalid));
  assert(!synced_theme_from_packet(&f.synced_theme, -1, NULL));
  assert(!synced_theme_from_packet(&f.synced_theme, THEME_COUNT, custom));
  assert(synced_theme_valid(&f.synced_theme));
  draw_face(&pixels[0][0],208,&f);
  assert(pixels[0][0] == custom[0]);
  f.prefs.follow = 0;
  draw_face(&pixels[0][0],208,&f);
  assert(pixels[0][0] == 0xc0);
  f.prefs.follow = 1;
  f.synced_theme.colors[0] = 0; // Invalid custom colors in a saved record.
  assert(!synced_theme_valid(&f.synced_theme));
  draw_face(&pixels[0][0],208,&f);
  assert(pixels[0][0] == 0xc0);
  puts("Synced theme: offline rendering, invalid packets, opt-out and metric expiry passed.");
}
int main(void) {
  omalauncher_v4_checks();
  synced_theme_checks();
  bridge_checks();
  native_checks();
  catalog_checks();
  complication_checks();
  model_checks();
  ridge_checks();
  uint8_t pages[PAGES];
  assert(positions(14532, pages) == 5 && pages[1] == SCOUT && pages[4] == SHELL);
  assert(positions(54321, pages) == 5 && pages[0] == SYSTEM);
  assert(positions(123456, pages) == 6 && pages[5] == HEALTH);
  assert(positions(654321, pages) == 6 && pages[0] == HEALTH);
  assert(positions(6, pages) == 1 && pages[0] == HEALTH);
  assert(positions(7654321, pages) == 7 && pages[0] == COMPLICATIONS);
  assert(positions(7, pages) == 1 && pages[0] == COMPLICATIONS);
  assert(!positions(1234561, pages) && !positions(87654321, pages));
  uint8_t slots[COMP_SLOTS] = DEFAULT_COMPLICATIONS;
  assert(complications_valid(slots) && complication_health_mask(slots) == COMP_H_PULSE);
  slots[0] = COMP_SLEEP;
  slots[2] = COMP_STEPS;
  assert(complication_health_mask(slots) == 7);
  slots[0] = COMP_PULSE;
  assert(complication_health_mask(slots) == (COMP_H_PULSE | COMP_H_STEPS));
  slots[0] = COMP_NATIVE_5;
  assert(complications_valid(slots) && complication_health_mask(slots) == (COMP_H_PULSE|COMP_H_STEPS));
  slots[0] = 255;
  assert(!complications_valid(slots));
  assert(positions(5, pages) == 1 && pages[0] == SYSTEM);
  assert(!positions(1251, pages) && !positions(0, pages) && !positions(610, pages));
  // US Naval Observatory primary lunar phases, December 2026, UTC.
  int32_t anchors[] = {1796777520, 1797486120, 1798075680, 1798657140};
  for (int i = 0; i < 4; i++) {
    int delta = (phase_degrees(anchors[i]) - 90 * i + 360) % 360;
    assert(delta <= 2 || delta >= 358);
  }
  Face f = {.prefs = DEFAULT_PREFS,
            .weekday = 6,
            .day = 19,
            .hour = 16,
            .minute = 42,
            .battery = 87,
            .format24 = true,
            .connected = true,
            .steps = 6802,
            .event_hour = 17,
            .event_min = 21,
            .now = 100000,
            .wx = {99999, 68000, 102340, 154400, 89, 0}};
  f.battery = 100;
  uint8_t header[26][208];
  draw_face(&pixels[0][0], 208, &f);
  memcpy(header, pixels, sizeof header);
  for (int n = 1; n <= 7; n++) {
    f.prefs.order = (int[]){0, 1, 21, 321, 4321, 54321, 654321, 7654321}[n];
    draw_face(&pixels[0][0], 208, &f);
    for (int y = 0; y < 26; y++)
      assert(!memcmp(header[y] + 57, pixels[y] + 57, 143));
  }
  for (int i = 0; i < 91; i++)
    f.topo.m[i] = i * i % 521 - 40;
  for (int theme = 0; theme < THEME_COUNT; theme++)
    for (int page = 0; page < PAGES; page++)
      for (int colon = 0; colon < 2; colon++)
        for (int hour = 0; hour < 24; hour++) {
          f.prefs.theme = theme;
          f.prefs.colon = colon;
          f.page = page;
          f.hour = hour;
          f.minute = hour * 7 % 60;
          f.format24 = hour % 2;
          f.wx.code = (int[]){0, 1, 3, 45, 61, 71, 85, 95}[hour % 8];
          f.now = 1796688000 + hour * 108000;
          f.wx.at = f.now - 120;
          f.wx.rise = f.now + (6 - hour) * 3600;
          f.wx.set = f.now + (18 - hour) * 3600;
          f.ridge.at = f.now - 60;
          f.prefs.live = hour % 2;
          f.ridge_style = (hour / 2) % 2;
          f.layers.at = f.ridge.at;
          for (int i = 0; i < 99; i++) f.layers.y[i] = 118 + (i*17)%67;
          f.frame = hour % 17;
          f.rain = hour * 4;
          f.prefs.follow = hour % 2;
          f.sync_at = f.now - 1;
          f.cpu_at = f.ram_at = f.storage_at = f.phone_at = f.now - 1;
          f.phone = 87;
          f.ram = 56;
          for (int i = 0; i < 66; i++)
            f.ridge.y[i] = 118 + (i * 17) % 37;
          f.prefs.order = hour % 2 ? 7164532 : 1234567;
          f.health.steps_mask = hour % 4 == 0 ? 0 : 0x7f;
          f.health.sleep_mask = hour % 3 == 0 ? 0 : 0x55;
          f.health.bpm = hour % 3 == 0 ? 0 : 82;
          for (int i=0;i<NATIVE_COUNT;i++) {
            f.native[i]=(NativeReading){.until=f.now+60,.label="SPY CHG",.value="+$612.34"};
          }
          f.complications[0] = hour % COMP_COUNT;
          f.complications[1] = (hour + 5) % COMP_COUNT;
          f.complications[2] = (hour + 11) % COMP_COUNT;
          f.comp_health = hour % 3 == 0 ? (ComplicationHealth)EMPTY_COMP_HEALTH :
                          (ComplicationHealth){6802, 82, 27720};
          for (int i = 0; i < HEALTH_DAYS; i++) {
            f.health.steps[i] = (i + hour) * 1000;
            f.health.sleep[i] = (i + 2) * 3600;
          }
          for (int i = 0; i < PULSE_INTERVALS; i++)
            f.health.pulse[i] = (PulseBox){hour % 5 ? 6 : 0, 60, 64, 70, 75, 80};
          f.battery = hour % 4 == 0 ? 100 : hour * 4;
          f.topo.at = hour % 2 ? f.now - 60 : 0;
          f.connected = hour % 3;
          f.prefs.metric = hour % 2;
          memset(pixels, 0, sizeof pixels);
          draw_face(&pixels[0][0], 208, &f);
          for (int y = 0; y < 228; y++)
            for (int x = 0; x < 208; x++) {
              if (x < 200)
                assert(pixels[y][x] >= 192);
              else
                assert(pixels[y][x] == 0);
            }
        }
  printf("%d renders passed, including stride checks\n", THEME_COUNT * PAGES * 2 * 24);
  return 0;
}

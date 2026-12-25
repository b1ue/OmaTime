// Compile alongside render.c and model.c with -lm with -DHOST. Outputs an RGB PPM contact sheet.
// Sample metrics and clock. Example GLO-90 terrain near 35 N, 82 W via Open-Meteo.
#include <stdio.h>
#include <stdlib.h>
#include "../src/c/render.h"
static uint8_t images[PAGES][228][200];
static const int16_t terrain[91] = {
    258, 268, 265, 264, 265, 260, 266, 258, 256, 264, 264, 272, 268, 262, 272, 271, 267, 268, 266,
    267, 254, 258, 269, 271, 270, 268, 270, 276, 276, 265, 264, 266, 263, 257, 275, 285, 272, 268,
    263, 269, 276, 275, 265, 263, 259, 256, 261, 261, 267, 273, 265, 265, 274, 275, 269, 266, 262,
    259, 258, 262, 270, 272, 262, 273, 263, 286, 278, 273, 277, 275, 262, 261, 266, 275, 268, 275,
    272, 271, 281, 278, 279, 276, 272, 258, 266, 267, 276, 278, 277, 271, 270};
int main(int argc, char **argv) {
  Face f = {.prefs = DEFAULT_PREFS,
            .complications = DEFAULT_COMPLICATIONS,
            .comp_health = {6802, 82, 27720},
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
            .wx = {99999, 68000, 106500, 154400, 89, 0}};
  f.prefs.theme = argc > 1 ? atoi(argv[1]) % THEME_COUNT : 0;
  f.prefs.colon = argc < 3 || atoi(argv[2]);
  f.prefs.live = 1;
  f.prefs.order = 1234567;
  // Explicit sample favourite values, never read on the device.
  f.native[0]=(NativeReading){.until=2147483647,.label="SPY",.value="$612.34"};
  f.native[1]=(NativeReading){.until=2147483647,.label="SPY %",.value="+0.85%"};
  f.native[2]=(NativeReading){.until=2147483647,.label="SPY CHG",.value="+$5.16"};
  f.native[3]=(NativeReading){.until=2147483647,.label="EVENT",.value="12/23 15:00"};
  f.native[4]=(NativeReading){.until=2147483647,.label="HUMIDITY",.value="58%"};
  f.oma[0]=(NativeReading){.until=2147483647,.label="NEXT",.value="09:00 STANDUP"};
  f.oma[1]=(NativeReading){.until=2147483647,.label="PLAY",.value="AROUND THE WORLD"};
  f.oma[2]=(NativeReading){.until=2147483647,.label="ALARM",.value="07:30"};
  f.oma[3]=(NativeReading){.until=2147483647,.label="AGENTS",.value="AGY+CODEX"};
  if (argc > 6) {
    for (int i = 0; i < COMP_SLOTS; i++) f.complications[i] = atoi(argv[4+i]);
    if (!complications_valid(f.complications)) return 1;
  }
  f.prefs.follow = 1;
  f.synced = -1;
  f.now = 1797712920;
  f.rain = 20;
  f.topo.at = f.ridge.at = f.wx.at = f.sync_at = f.now - 60;
  f.wx.rise = f.now - 32000;
  f.wx.set = f.now + 2340;
  f.wx.tomorrow = f.now + 52200;
  f.phone_at = f.cpu_at = f.ram_at = f.storage_at = f.now - 5;
  f.phone = 76;
  f.ram = 58;
  f.storage = 42;
  f.cpu = 14;
  // Nearby rolling terrain, computed from tests/horizon_sample.json.
  uint8_t ydata[66] = {158, 162, 157, 158, 159, 159, 157, 161, 156, 155, 161, 158, 157, 157,
                       158, 157, 155, 152, 156, 156, 156, 158, 154, 156, 157, 153, 152, 151,
                       150, 151, 150, 149, 147, 185, 189, 179, 174, 168, 157, 165, 166, 156,
                       163, 164, 165, 163, 164, 163, 150, 149, 168, 156, 167, 159, 161, 154,
                       161, 163, 164, 157, 164, 162, 161, 155, 166, 166};
  for (int i = 0; i < 66; i++)
    f.ridge.y[i] = ydata[i];
  const uint8_t layered[99] = {143,144,143,145,145,144,143,144,146,147,146,144,143,143,144,144,144,144,147,147,145,143,142,141,141,139,139,139,139,141,139,140,139,150,146,150,152,155,155,151,152,152,150,154,152,152,148,149,151,150,147,151,152,151,154,150,152,149,148,148,147,146,146,145,144,143,171,167,163,160,155,151,154,154,150,157,159,157,157,159,157,144,143,160,150,160,154,155,148,154,157,156,146,147,146,152,149,152,157};
  f.layers.at = f.ridge.at;
  for (int i = 0; i < 99; i++) f.layers.y[i] = layered[i];
  // Optional comparison modes. Flat and mountain are synthetic test cases.
  int mode = argc > 3 ? atoi(argv[3]) : 0;
  if (mode == 2 || mode == 3 || mode == 5) f.ridge_style = RIDGE_CLASSIC;
  if (mode == 1)
    f.prefs.local = 0;
  if (mode == 2)
    for (int i = 0; i < 66; i++)
      f.ridge.y[i] = i < 33 ? 140 : 171;
  if (mode == 3) {
    const uint8_t far[33] = {157, 154, 149, 139, 135, 119, 110, 122, 131, 119, 128,
                             140, 146, 153, 157, 148, 138, 129, 135, 122, 114, 108,
                             119, 131, 126, 138, 147, 144, 152, 154, 158, 161, 163};
    const uint8_t near[33] = {175, 168, 157, 154, 163, 169, 170, 166, 160, 153, 155,
                              169, 178, 185, 187, 189, 187, 182, 168, 165, 160, 164,
                              177, 182, 179, 182, 179, 169, 159, 156, 165, 170, 175};
    for (int i = 0; i < 33; i++) {
      f.ridge.y[i] = far[i];
      f.ridge.y[i + 33] = near[i];
    }
  }
  for (int i = 0; i < 91; i++)
    f.topo.m[i] = terrain[i];
  // Synthetic health readings are for preview images only.
  f.health.steps_mask = f.health.sleep_mask = 0x7f;
  f.health.bpm = 82;
  const uint32_t steps[7] = {5300, 7811, 11210, 4370, 9242, 8220, 6802};
  const uint32_t sleep[7] = {414, 467, 382, 501, 433, 476, 462};
  for (int i = 0; i < 7; i++) {
    f.health.steps[i] = steps[i];
    f.health.sleep[i] = sleep[i] * 60;
  }
  uint8_t bpm[PULSE_MINUTES] = {0};
  for (int i = 0; i < PULSE_MINUTES; i++)
    if (i % 3 == 0 || i % 7 == 0)
      bpm[i] = 62 + (i * 19 % 23) + (i / 30) * 8;
  pulse_summarize(bpm, f.health.pulse);
  if (mode == 4) {
    f.health = (HealthStats){0};
    f.comp_health = (ComplicationHealth)EMPTY_COMP_HEALTH;
  }
  for (int i = 0; i < PAGES; i++) {
    f.page = i;
    draw_face(&images[i][0][0], 200, &f);
  }
  printf("P6\n%d 456\n255\n", PAGES * 424 - 24);
  for (int y = 0; y < 456; y++)
    for (int x = 0; x < PAGES * 424 - 24; x++) {
      int page = x / 424, local = x % 424;
      if (local >= 400) {
        putchar(33);
        putchar(36);
        putchar(46);
        continue;
      }
      uint8_t v = images[page][y / 2][local / 2];
      for (int shift = 4; shift >= 0; shift -= 2)
        putchar(((v >> shift) & 3) * 85);
    }
  return 0;
}

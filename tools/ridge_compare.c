// Render identical weather/time and terrain samples in the two watch styles.
// stdin: 66 classic followed by 99 layered screen-height bytes.
#include <stdio.h>
#include <stdlib.h>
#include "../src/c/render.h"
static uint8_t frames[2][228][200];
int main(int argc, char **argv) {
  Face f = {.prefs = DEFAULT_PREFS,
            .weekday = 6,
            .day = 19,
            .hour = 16,
            .minute = 42,
            .battery = 87,
            .format24 = true,
            .connected = true,
            .event_hour = 17,
            .event_min = 21,
            .now = 1797712920,
            .status = 1};
  f.prefs.theme = argc > 1 ? atoi(argv[1]) % THEME_COUNT : 0;
  f.prefs.live = 1;
  f.prefs.order = 123456;
  f.ridge.at = f.layers.at = f.topo.at = f.wx.at = f.now - 60;
  f.wx.rise = f.now - 32000;
  f.wx.set = f.now + 2340;
  f.wx.tomorrow = f.now + 52200;
  f.wx.celsius = 89;
  f.wx.code = 0;
  for (int i = 0; i < 165; i++) {
    unsigned v;
    if (scanf("%u", &v) != 1 || v < 108 || v > 200)
      return 1;
    if (i < 66)
      f.ridge.y[i] = v;
    else
      f.layers.y[i - 66] = v;
  }
  for (int i = 0; i < 2; i++) {
    f.ridge_style = i == 0 ? RIDGE_CLASSIC : RIDGE_LAYERED;
    draw_face(&frames[i][0][0], 200, &f);
  }
  printf("P6\n824 456\n255\n");
  for (int y = 0; y < 456; y++)
    for (int x = 0; x < 824; x++) {
      int page = x / 424, local = x % 424;
      if (local >= 400) {
        putchar(23);
        putchar(27);
        putchar(38);
        continue;
      }
      uint8_t v = frames[page][y / 2][local / 2];
      for (int shift = 4; shift >= 0; shift -= 2)
        putchar(((v >> shift) & 3) * 85);
    }
  return 0;
}

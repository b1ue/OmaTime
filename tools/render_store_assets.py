#!/usr/bin/env python3
"""Render authentic 200x228 Pebble Store screenshots, 720x320 banner, and 0.4.0 showcase."""
import importlib.util
from pathlib import Path
import subprocess
import tempfile
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
STORE_DIR = ROOT / "store-assets"
PREVIEWS_DIR = ROOT / "previews"

spec = importlib.util.spec_from_file_location("omatime", ROOT / "bridge" / "omatime.py")
om = importlib.util.module_from_spec(spec)
spec.loader.exec_module(om)

LCARS_TOML = """
mode = "dark"
accent = "#9988CC"
selection = "#2A2550"
muted = "#3A3550"
background = "#000000"
foreground = "#CCBBAA"
bright_foreground = "#DDCCAA"
red = "#CC3333"
yellow = "#FFBB33"
green = "#66CC99"
cyan = "#99CCFF"
magenta = "#CC8899"
"""
LCARS_PAL = om.palette_from_colors(*om.parse_colors_toml(LCARS_TOML))

RENDERER_C = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "render.h"

static uint8_t fb[228][200];
static const int16_t terrain[91] = {
    258, 268, 265, 264, 265, 260, 266, 258, 256, 264, 264, 272, 268, 262, 272, 271, 267, 268, 266,
    267, 254, 258, 269, 271, 270, 268, 270, 276, 276, 265, 264, 266, 263, 257, 275, 285, 272, 268,
    263, 269, 276, 275, 265, 263, 259, 256, 261, 261, 267, 273, 265, 265, 274, 275, 269, 266, 262,
    259, 258, 262, 270, 272, 262, 273, 263, 286, 278, 273, 277, 275, 262, 261, 266, 275, 268, 275,
    272, 271, 281, 278, 279, 276, 272, 258, 266, 267, 276, 278, 277, 271, 270};
static const uint8_t layered[99] = {
    143,144,143,145,145,144,143,144,146,147,146,144,143,143,144,144,144,144,147,147,145,143,142,
    141,141,139,139,139,139,141,139,140,139,150,146,150,152,155,155,151,152,152,150,154,152,152,
    148,149,151,150,147,151,152,151,154,150,152,149,148,148,147,146,146,145,144,143,171,167,163,
    160,155,151,154,154,150,157,159,157,157,159,157,144,143,160,150,160,154,155,148,154,157,156,
    146,147,146,152,149,152,157};

int main(int argc, char **argv) {
  if (argc < 3) return 2;
  int page = atoi(argv[1]);
  int theme = atoi(argv[2]);
  Face f = {.prefs = DEFAULT_PREFS,
            .complications = {COMP_OMA_CAL, COMP_OMA_MEDIA, COMP_OMA_STATUS},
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
            .now = 1797712920,
            .wx = {1797712860, 1797680920, 1797715260, 1797765120, 89, 0}};
  f.page = page;
  f.prefs.theme = theme >= 0 ? theme : 0;
  f.prefs.live = 1;
  f.prefs.follow = 1;
  f.prefs.order = 1234567;
  if (theme >= 0 && !synced_theme_from_packet(&f.synced_theme, theme, NULL)) return 2;
  f.rain = 20;
  f.topo.at = f.ridge.at = f.layers.at = f.sync_at = f.now - 30;
  f.phone_at = f.cpu_at = f.ram_at = f.storage_at = f.now - 5;
  f.phone = 86;
  f.phone_charging = (argc > 4 && atoi(argv[4]) == 1);
  f.cpu = 18;
  f.ram = 58;
  f.storage = 42;
  for (int i = 0; i < 91; i++) f.topo.m[i] = terrain[i];
  for (int i = 0; i < 99; i++) f.layers.y[i] = layered[i];
  f.oma[0] = (NativeReading){.until = f.now + 300, .label = "NEXT", .value = "09:00 STANDUP"};
  f.oma[1] = (NativeReading){.until = f.now + 300, .label = "PLAY", .value = "AROUND THE WORLD"};
  f.oma[2] = (NativeReading){.until = f.now + 300, .label = "ALARM", .value = "07:30"};
  f.oma[3] = (NativeReading){.until = f.now + 300, .label = "AGENTS", .value = "AGY+CODEX"};
  if (argc > 3 && argv[3][0]) {
    strncpy(f.sync_note, argv[3], 32);
    f.sync_note[32] = 0;
  }
  if (argc > 14) {
    uint8_t colors[PALETTE_BYTES];
    for (int i = 0; i < PALETTE_BYTES; i++) colors[i] = (uint8_t)atoi(argv[5 + i]);
    if (!synced_theme_from_packet(&f.synced_theme, -1, colors)) return 2;
  }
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
    if (i % 3 == 0 || i % 7 == 0) bpm[i] = 62 + (i * 19 % 23) + (i / 30) * 8;
  pulse_summarize(bpm, f.health.pulse);

  draw_face(&fb[0][0], 200, &f);
  printf("P6\n200 228\n255\n");
  for (int y = 0; y < 228; y++)
    for (int x = 0; x < 200; x++) {
      uint8_t v = fb[y][x];
      putchar(((v >> 4) & 3) * 85);
      putchar(((v >> 2) & 3) * 85);
      putchar((v & 3) * 85);
    }
  return 0;
}
"""


def render_frame(binary, page, theme, note="", charging=False, custom_pal=None):
    args = [str(binary), str(page), str(theme), note, "1" if charging else "0"]
    if custom_pal:
        args.extend(str(b) for b in custom_pal)
    raw = subprocess.check_output(args)
    header_end = raw.index(b"\n255\n") + 5
    return Image.frombytes("RGB", (200, 228), raw[header_end:])


def load_font(path, size):
    return ImageFont.truetype(path, size)


def make_banner(img_left, img_right, out_path):
    bg = (20, 22, 31)
    canvas = Image.new("RGB", (720, 320), bg)
    draw = ImageDraw.Draw(canvas)

    mono_bold = "/usr/share/fonts/TTF/JetBrainsMonoNL-Bold.ttf"
    mono_reg = "/usr/share/fonts/TTF/JetBrainsMonoNL-Regular.ttf"

    f_title = load_font(mono_bold, 42)
    f_body = load_font(mono_reg, 17)
    f_sub = load_font(mono_reg, 15)

    draw.text((28, 52), "OmaTime", fill=(132, 169, 255), font=f_title)
    draw.text((28, 118), "16+ live palettes", fill=(214, 220, 240), font=f_body)
    draw.text((28, 144), "7 workspaces", fill=(214, 220, 240), font=f_body)
    draw.text((28, 170), "Omalauncher sync", fill=(134, 226, 154), font=f_body)
    draw.text((28, 212), "PEBBLE TIME 2 • 0.4.0", fill=(138, 147, 176), font=f_sub)

    # Subtle accent bar matching original banner
    draw.rectangle((28, 246, 228, 250), fill=(52, 59, 82))
    draw.rectangle((28, 246, 112, 250), fill=(132, 169, 255))

    # Crisp 1:1 200x228 watch renders with subtle 1px dark bezel line
    y_off = 46
    for x_off, shot in ((272, img_left), (492, img_right)):
        draw.rectangle((x_off - 1, y_off - 1, x_off + 200, y_off + 228), outline=(44, 50, 70))
        canvas.paste(shot, (x_off, y_off))

    canvas.save(out_path, optimize=True)


def make_showcase(panels, out_path):
    # Matches previews/native-complications.png style: 3 panels at 2x (400x456 each)
    w, h = 1260, 613
    canvas = Image.new("RGB", (w, h), (18, 20, 28))
    draw = ImageDraw.Draw(canvas)
    f_head = load_font("/usr/share/fonts/TTF/DejaVuSans-Bold.ttf", 24)
    f_cap = load_font("/usr/share/fonts/TTF/DejaVuSans.ttf", 16)
    f_foot = load_font("/usr/share/fonts/TTF/DejaVuSans.ttf", 14)

    title = "OmaTime 0.4.0  /  Full Omalauncher Integration"
    tb = draw.textbbox((0, 0), title, font=f_head)
    draw.text(((w - (tb[2] - tb[0])) // 2, 22), title, fill=(235, 238, 248), font=f_head)

    xs = [15, 430, 845]
    for (shot, caption), x in zip(panels, xs):
        big = shot.resize((400, 456), Image.NEAREST)
        canvas.paste(big, (x, 76))
        cb = draw.textbbox((0, 0), caption, font=f_cap)
        draw.text((x + (400 - (cb[2] - cb[0])) // 2, 544), caption, fill=(212, 218, 236), font=f_cap)

    foot = "Example data • Rendered directly by OmaTime 0.4.0 watch code"
    fb = draw.textbbox((0, 0), foot, font=f_foot)
    draw.text(((w - (fb[2] - fb[0])) // 2, 580), foot, fill=(125, 134, 160), font=f_foot)
    canvas.save(out_path, optimize=True)


def main():
    STORE_DIR.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as td:
        src = Path(td) / "store_render.c"
        bin_path = Path(td) / "store_render"
        src.write_text(RENDERER_C, encoding="utf-8")
        subprocess.check_call([
            "cc", "-O2", "-DHOST", f"-I{ROOT / 'src/c'}",
            str(ROOT / "src/c/render.c"),
            str(ROOT / "src/c/model.c"),
            str(src), "-lm", "-o", str(bin_path),
        ])

        shot_ridge = render_frame(bin_path, 0, 0)
        shot_oma = render_frame(bin_path, 6, 9)
        shot_health = render_frame(bin_path, 5, 7)
        shot_lcars_topo = render_frame(bin_path, 2, -1, custom_pal=LCARS_PAL)
        shot_sys = render_frame(bin_path, 4, 11, charging=True)
        shot_scout = render_frame(bin_path, 3, 1, note="DEPLOYED V0.4.0 READY TO SYNC")

        shots = {
            "01-ridgeline-tokyo-night.png": shot_ridge,
            "02-omalauncher-complications-ibm-ansi.png": shot_oma,
            "03-health-everforest.png": shot_health,
            "04-topo-lcars-live-palette.png": shot_lcars_topo,
            "05-system-charging-kanagawa.png": shot_sys,
            "06-scout-live-note-gruvbox.png": shot_scout,
        }
        for name, img in shots.items():
            img.save(STORE_DIR / name, optimize=True)

        make_banner(shot_ridge, shot_oma, ROOT / "OmaTime-Pebble-Store-Banner.png")
        make_banner(shot_ridge, shot_oma, STORE_DIR / "banner-720x320.png")
        make_showcase(
            [
                (shot_oma, "IBM ANSI • Omalauncher slots"),
                (shot_lcars_topo, "Live LCARS palette (colors.toml)"),
                (shot_sys, "Kanagawa • Charging + live telemetry"),
            ],
            PREVIEWS_DIR / "omalauncher-0.4.0.png",
        )
        print("Generated store-assets (6 x 200x228 + 720x320 banner) and previews/omalauncher-0.4.0.png")


if __name__ == "__main__":
    main()

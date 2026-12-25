# OmaTime 0.4.0 — Pebble Store Assets

Ready-to-upload assets for the Pebble / Rebble Developer Portal (Emery / Pebble Time 2):

- **Banner (`720×320` PNG)**: `banner-720x320.png` (also at repo root as `OmaTime-Pebble-Store-Banner.png`)
- **Emery Screenshots (`200×228` native PNG, frameless — upload up to 5)**:
  1. `01-ridgeline-tokyo-night.png` — Layered 3-band local DEM ridgeline & weather (Tokyo Night)
  2. `02-omalauncher-complications-ibm-ansi.png` — Complications workspace with Omalauncher Calendar, Now Playing & Agents (IBM ANSI)
  3. `03-health-everforest.png` — Health EDA dashboard: 2h pulse boxplots, 7d steps & sleep (Everforest)
  4. `04-topo-lcars-live-palette.png` — Local elevation contours themed dynamically from Omalauncher `colors.toml` (LCARS)
  5. `05-system-charging-kanagawa.png` — System telemetry linked to Omalauncher with charging indicator (Kanagawa)
  6. `06-scout-live-note-gruvbox.png` — Optional 6th screenshot: Scout briefing with live synced 32-character note (Gruvbox)

All frames are rendered directly by OmaTime 0.4.0's C `draw_face()` renderer (`tools/render_store_assets.py`).

# OmaTime

![OmaTime — Pebble Time 2](OmaTime-Pebble-Store-Banner.png)

An independent Omarchy-inspired watch face for Pebble Time 2 (Emery), by b1ue. Customize 16 palettes and six workspaces: Ridgeline, Shell, Topo, Scout, System and Health.

## Download the optional Omalauncher helper

**[Download omatime.py](https://raw.githubusercontent.com/b1ue/OmaTime/main/omatime.py)** · [View the Python script](omatime.py)

The helper is **optional**. The watch face and manual palettes work without it.

1. Save `omatime.py` in a folder accessible from Omalauncher's Linux terminal on the same Android phone paired with your Pebble.
2. Open that terminal and run:

   ```sh
   python3 ~/Downloads/omatime.py
   ```

   Adjust the path if you saved it elsewhere.
3. Leave the session running. In OmaTime's settings, enable **Follow Omalauncher**, grant the Pebble app Local Network permission, and save.

Python 3 is required; the script uses only its standard library. It reads the current theme and available system percentages, serving a read-only loopback endpoint at `127.0.0.1:17421/omatime/v1`. It does not collect location, health data or notes. Stop with Ctrl+C. Other apps on the same phone may access this local feed.

## Installers and complete source

| Version | Installer | Source and assets |
| --- | --- | --- |
| 0.3.2 | [PBW](OmaTime-0.3.2.pbw) | [Source ZIP](OmaTime-0.3.2-source.zip) · [Store bundle](OmaTime-0.3.2-store.zip) |
| 0.3.1 | [PBW](OmaTime-0.3.1.pbw) | [Full ZIP](OmaTime-0.3.1-full.zip) |

Both versions share the same watch-face UUID. Version 0.3.2 adds data attribution, privacy information and credits in settings while preserving the watch code and phone JavaScript from 0.3.1.

The source archives contain the Pebble C app, phone JavaScript, configuration UI, complete build instructions, helper, tests and previews. Extract the source ZIP and run `pebble build` in the `OmaTime` directory with the Pebble SDK installed.

## Features

- Three-band Layered or two-band Classic terrain projection, with original artwork when live data is disabled.
- Local weather, sunrise and sunset, moon phase and north-up contours.
- A terminal-style workspace, local briefing and system metrics.
- Optional Health history plots using Pebble Health.
- Reorder enabled workspaces, choose Home and shake to switch.
- Manual palettes or optional Omalauncher theme matching.

Live weather and terrain are opt-in. Health data stays on the watch. Terrain is an illustrative sampled elevation view, not a navigation tool.

## Credits

Visual inspiration: [Omarchy](https://omarchy.org/) and [Simon Schubert's Omalauncher](https://github.com/SimonSchubert/omalauncher). Health visualization inspiration: Elcano's [Tukey EDA](https://forum.rebble.io/t/watchface-tukey-eda-by-elcano/1209).

Weather and elevation by [Open-Meteo](https://open-meteo.com/) under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/); elevation uses [Copernicus DEM GLO-90](https://doi.org/10.5270/ESA-c5d3d65). OmaTime transforms elevation samples into stylized scenes. Free API use is subject to [Open-Meteo's terms](https://open-meteo.com/en/terms). Independent project; not affiliated with the inspiration projects or data providers.

See the README inside the source archives for full documentation and development instructions.

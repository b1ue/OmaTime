# OmaTime • 0.4.4

An independent Omarchy-inspired Pebble Time 2 watch face by b1ue. Targets Emery's rectangular 200 × 228, 64-color display. Includes C watch code, PebbleKit JS, a bundled settings page, and optional Omalauncher integration with a Python helper and companion widget. No separate companion app, account or API key is needed for personal use.

![Seven workspaces with example data](previews/theme-0.png)

[Latest GitHub release and downloads](https://github.com/b1ue/OmaTime/releases/latest) · [Omalauncher setup](omalauncher/README.md) · [Pebble Store assets](store-assets/) · [0.4.0 release](https://github.com/b1ue/OmaTime/releases/tag/v0.4.0) · [Earlier archives](https://github.com/b1ue/OmaTime/tree/44a57ef0a4d58c1ae579a92c09450f4b95334ff0)

## 0.4.4 Bluetooth traffic and reconnection

The phone skips unchanged readings once the watch acknowledges them. It sends changes, clears, and shorter expiry times immediately, renews live readings as needed, and keeps a one-minute heartbeat on a quiet bridge. The helper's local polling intervals are unchanged.

While the watch is unreachable, a newer reading replaces the queued one for the same source. After three short retries the phone slows down. When the watch reconnects it requests a fresh bridge snapshot, including on the same workspace. The phone drops old retries, resends any undelivered settings, and restores selected favorites with their original expiry times. Completed weather requests keep their usual rate limit.

Complication rotations skip readings already shown in fixed rows. Category rotations choose before **Rotate all** so that a broad rotation leaves room for a narrow one. For example, with phone battery pinned and two power rotations, the other rows can show battery temperature and voltage. A rotation repeats a reading only when it runs out of distinct live choices. Fixed rows stay as configured.

In a simulation with three unchanged Omalauncher rows and fresh, constant CPU samples, six fast polls sent 6 phone-to-watch messages compared with 24 in 0.4.3. Actual traffic depends on how often readings change. Battery life has not been measured on hardware.

The 0.4.3 companion and helper 3.3 remain compatible. Install the new watch face to get the updated phone and watch code. Existing preferences and pairing carry over.

## 0.4.3 Complication rotation and theme retention

With **Follow Omalauncher** on, the watch remembers the last synced palette when you return from a watch app or lose connection to the phone. It applies new colors when the bridge sends a valid theme. Turn **Follow Omalauncher** off to go back to the theme selected in Pebble settings. Live readings still expire on their own schedules.

Enable **Complications** and **Follow Omalauncher** in OmaTime settings. Any of the three rows can show a fixed reading or rotate through all Omalauncher readings or one category. Rotation skips missing and expired values and advances on page entry and once per minute while the page stays open.

| Rotation | Readings |
| --- | --- |
| Power | Phone battery level, temperature, voltage, signed watts, time to full, cycles, health, charging source |
| Connectivity and system | Wi-Fi radio, carrier and signal, transfer rates and totals, mobile data, uptime, Android storage and memory, Linux CPU, RAM and disk |
| Activity and environment | Phone steps, light, pressure and pressure trend, barometric altitude, temperature, humidity, magnetic heading |
| Calendar and audio | Next event and alarm, countdowns, remaining timed events today, media title and artist, album, progress, volume, AirPods batteries and listening mode |
| Focus and work | Pending notification count, Do Not Disturb, ringer, battery saver, active coding agent count, custom status |

Install the matching companion and restart the bridge to try the new Android readings. Some readings depend on permissions, hardware or a visible companion page. Pressure change needs several minutes of samples. Notification data is a count only. Phone steps and Pebble Health steps are separate readings.

Native favorites keep their last usable reading through temporary provider failures until its original expiry. OmaTime requests recovery when you open Complications or reconnect, and checks again once a minute with Complications open. The watch displays `WAIT`, `ALLOW`, `STALE`, `OFFLINE`, `NOT SET`, `NO DATA` or `NO SOURCE` when it has no usable favorite. Pairing, weather and Omalauncher are optional for native favorites.

## 0.4.2

The Omalauncher bridge requires a pairing token for its data endpoints and watch reports. The companion includes the helper and starts it from **Start Bridge**. Install OmaTime 0.4.2 and helper 3.2 together, then enter the pairing token once in the Pebble app.

## 0.4.1

The companion shows when it last heard from the watch and expires older readings. Sharing steps and pulse requires a separate opt-in, and helper 3.1 keeps those readings in memory. Live weather waits briefly for a fresh Omalauncher location when Pebble geolocation fails. The companion's **Refresh metrics** button requests a short sampling window.

## 0.4.0 Full Omalauncher integration

![OmaTime 0.4.0 Omalauncher integration preview](previews/omalauncher-0.4.0.png)

- **Automatic 64-color palette sync for all Omalauncher themes**: `bridge/omatime.py` (v3.0.0) reads `~/.local/state/omarchy/current/theme/colors.toml`, quantizes semantic and ANSI colors into Emery's 10-byte 64-color `Palette` format (respecting light/dark mode and contrast), and streams `SyncPalette` to the watch. The 16 hand-tuned themes keep their custom palettes and dithering/dot-matrix rendering, while every other installed or newly downloaded Omalauncher theme now themes the watch automatically.
- **Four Omalauncher complication rows (`21`–`24`)**: Choose **Next calendar event** (`omalauncher calendar`), **Now playing media** (`android.media`), **Next alarm** (`android.alarm`), or **Omalauncher status** (priority chain: `~/.cache/omatime/custom.json` → AirPods battery/ANC → active coding agents → DND/unread inbox → environment sensors) in any Complications row.
- **Live Scout notes & phone charging state**: Write a 32-character note to `~/.cache/omatime/note.txt` (or via the companion widget) to push a live banner to the Scout workspace. `PHONE` battery bars turn gold while the phone is charging.
- **Location fallback**: If Pebble geolocation fails while live weather/terrain and Omalauncher sync are enabled, `pkjs` falls back to `omalauncher location`.
- **Two-way watch telemetry & companion widget (`omalauncher/omatime.owl`)**: The watch reports battery %, charging state, today's steps, current pulse, and active workspace back to `POST /omatime/v1/watch` (persisted to `~/.cache/omatime/watch.json`). The companion `.owl` widget displays live watch metrics and theme swatches on your home screen, bridges Android-only sources (`android.media`, `android.alarm`, `android.notifications`, `android.modes`, `android.airpods`) into `~/.cache/omatime/android.json`, pushes Scout notes/custom slots, controls the bridge daemon, and launches Android's share sheet to install `OmaTime-0.4.0.pbw`. Low watch battery (`<= 15%`, discharging) optionally triggers `omalauncher notify`.

## 0.3.5 Omalauncher telemetry

The 2.0.0 helper keeps the version-1 loopback endpoint and adds per-metric sample ages, CPU source and sample-window metadata. Replace the old running script, then restart it. It works with the previous installer, but 0.3.5 provides the adaptive display refresh and independent expiry.

- In Omalauncher, automatic mode prefers CPU time deltas of readable processes, normalized by actual clock ticks, elapsed time and available CPU cores. This follows the principle of Simon Schubert's Control face, with PID/start-time matching and protection against reset or reused counters. Android limits the CPU information an unrooted app can read; this is **visible-process utilization**, not whole-phone utilization. Short-lived processes can be missed, and the phone widget may use a differently aligned measurement window.
- On ordinary Linux, automatic mode prefers aggregate /proc/stat deltas. Stuck or inaccessible counters trigger a fallback in auto mode. Use `--cpu-source process` to force the Omalauncher-style reading or `--cpu-source stat` to compare with a widget that reads aggregate counters. Identical stat counters are not a genuine zero load. Unsupported readings remain unavailable rather than invented.
- The helper computes a rolling approximately 15-second CPU average. It samples every 5 seconds during frequent requests, every 15 seconds during ordinary theme polling, and stops scanning after 75 seconds without a request. RAM and storage are cached; battery commands run at most every 30 seconds. Requests return cached JSON immediately and do not wait on the sampler or launcher battery command. Expect approximately 5–15 seconds of warm-up on launch.
- OmaTime polls every 10 seconds with the System workspace or helper-based Complications rows visible; otherwise about every 60 seconds. A page change to System/metrics triggers an immediate request. Failed reads back off and do not wipe the last good sample. CPU expires after approximately 35 seconds at the watch, RAM after 95, phone battery after 155 and storage after 185; the link itself expires after 180 seconds. Phone disconnection hides the values immediately. All 21 complications and 16 themes remain available.

Diagnostic command (does not start the HTTP service, waits for a sample):
```sh
python3 ~/Downloads/omatime.py --diagnose
```
It prints CPU source, window, status, age, and the other percentage values. Use `--cpu-source process` or `--cpu-source stat` with either launch or diagnostics.

Upstream references: [Omalauncher ProcShim](https://github.com/SimonSchubert/omalauncher/blob/dd0305d28766b6c98f7be071ca0b20aedb66606b/app/src/main/kotlin/dev/omalauncher/linux/ProcShim.kt) and [Control face](https://github.com/SimonSchubert/omarchy-widgets/blob/7524a66996fec1b47561ba336270c8df073ca4e6/faces/simonschubert/control/face.owl). The helper is independently implemented and sends only aggregate metrics, never names, PIDs, or process arguments.

## 0.3.4 Native Pebble favorites

OmaTime now consumes the user's existing Pebble plugin complications, rather than creating a separate data service. In the Pebble phone app, configure the provider (for example in Apps → Plugins → Stocks, add SPY), then select your desired readings in **Settings → Plugins → Complications**. The five choices in OmaTime's Complications dropdown correspond to the ordered **filled** favorite entries, not to the plugin's individual stock indices. If you put SPY price first and daily percent change second, select Pebble favorite 1 and 2 in any two rows. Mix them with built-in values freely. Save with OmaTime active. On older mobile app versions the plugin preview may need to be enabled. Current supported plugin APIs require the new permission manifest; the 4.44 SDK produces it.

![Native favorite examples with synthetic data](previews/native-complications.png)

The phone-side code subscribes to `preferences/complications` and only the chosen provider category/item/property combinations when Complications is enabled. Same-source favorites share a subscription. Changes to the favorite list update the rows automatically. The selected instance position comes from the preference, and for stock quotes OmaTime retains the first resolved stable ticker ID until settings or preferences are refreshed, so a failed quote for an earlier ticker cannot silently shift later values to the wrong ticker. If you change the underlying stock list without changing the preference, reopen the face or re-save settings to re-resolve the ticker positions.

Rows accept short or long text, numeric values (with units), booleans and timestamps. Text is uppercase and limited to the terminal's available glyphs; long readings are shortened with an ellipsis and narrow glyphs used when necessary. Images and series without a text/numeric equivalent are not supported. See the 0.4.3 section for the current native favorite states. Quotes are provider readings, not guaranteed real-time market data. OmaTime does not store or forward plugin readings beyond the paired watch; they are in memory only, and its native integration makes no additional direct internet requests. The provider owns network access and update cadence. For providers requiring read permissions, the phone may ask when you use that favorite. Health is declared as an optional permission for the existing health rows. The built-in rows and seven-page layout are unchanged.

Reference: [Pebble developer plugin guide](https://developer.repebble.com/guides/plugins/preview/#user-preferences) and [official Stocks plugin](https://github.com/coredevices/pebble-apps/tree/main/stocks).

## 0.3.3 Complications workspace

A seventh, optional workspace retains Shell's terminal prompt, full-size clock, date/battery header and six palette squares. Instead of Shell's fixed rows, choose any three independent complications in settings. Enable **Complications** in the workspace list first. The old order, home page, and theme are preserved on upgrades. The new page is disabled by default; it can be moved anywhere in the workspace order or selected as Home.

![Shell and three example Complications layouts](previews/complications.png)

The default rows are temperature, pulse and next sunrise/sunset. Each of the three rows offers the following choices:

- **Watch**: steps today, pulse (current filtered or a recent recorded value), sleep today, watch battery, phone connection, UTC, estimated moon phase.
- **Weather and terrain**: temperature, current conditions, next sunrise/sunset, maximum rain probability over the next three hours, center elevation from the existing Topo grid.
- **Optional Omalauncher helper**: phone battery, Linux CPU, RAM and disk usage.

Weather and terrain require live data; helper metrics need Follow Omalauncher and a working local helper. Health values use Pebble Health and remain on the watch. Missing or expired readings show `--`. Complications query only the selected health metrics, at most once per minute while visible (or immediately on a changed selection); no new sensor sampling, network polling or permissions. These were the built-in OmaTime data rows in 0.3.3; 0.3.4 additionally supports the phone-selected plugin favorites described above.

## 0.3.2 Store candidate

The same watch behavior as 0.3.1, with linked data attribution, an accessible explanation of data use, and project credits in the settings page. No new permissions. Weather and local terrain remain opt-in. This candidate is intended for non-commercial use; Open-Meteo free API usage is subject to its request limits and terms.

## 0.3.1 Ridgeline projection

Layered is the new default when local ridgelines are enabled. Choose **Ridgeline projection → Classic** in settings to compare with 0.3.0, or Layered to restore the new view. Both use real elevation samples and the same panorama directions.

![Classic vs Layered on three sampled landscapes](previews/ridgeline-comparison-0.3.1.png)

- Classic uses the original rings at 1.5, 6 and 18 km and the previous two-layer projection.
- Layered adds rings at 3, 9 and 12 km. Three depth bands represent 1.5–3 km, 6–9 km and 12–18 km. The higher angular sample in each band is used for every bearing. Each uses one common angular compression and scale. Nearer terrain can obscure the more distant bands. The artistic vertical separation is reduced from 31 to 12 pixels.
- The projection uses a virtual overlook, 25–300 m above the sampled center elevation (adapted to nearby relief), to help reveal depth. It is still a stylized landscape, not an exact ground-level panorama or a complete terrain survey.
- Layered uses two elevation requests of 99 samples each, rather than Classic’s one request. If the additional request fails, the available Classic scene is shown with BASE. The watch keeps both valid caches independently. DEM clears after five seconds on successful delivery, CACHE indicates stale or disconnected terrain, and ART indicates the original illustration while no usable elevation profile is available.

There are no changes to the Health plots, workspace order, display clock, Omalauncher integration or sixteen palettes.

## 0.3.0 Health workspace

Health is disabled in existing and new workspace orders by default. Open OmaTime settings, check **Health**, reorder it and choose Home if desired. No phone or weather data is needed for it. Enable Pebble Health in the watch/phone settings if no readings appear.

![Example health data in three palettes](previews/health-themes.png)

The page is a compact exploratory-data dashboard inspired by Elcano's Tukey EDA. The rendering, statistics and implementation are original to OmaTime. Only existing measurements from Pebble Health are read.

- **PULSE** is a recent filtered heart-rate reading (BPM). If that reading is unavailable, a recorded minute within the preceding 14 completed minutes can be used. The plot spans the previous 120 completed minutes, subdivided into four 30-minute intervals. Each vertical range marker spans the observed minimum and maximum. A rectangle represents the first and third quartiles, with a line at the median. Groups with fewer than three valid samples use range and median marks only. The axis labels give the plot bounds in BPM. Invalid or absent records are skipped.
- **STEPS** shows today's steps and daily total bars for the last seven local dates (today at right).
- **SLEEP** shows recorded daily sleep duration (hours and minutes) and its seven-day history. These are Pebble Health's daily totals. Sleep crossing midnight is assigned according to the underlying service. Today may be incomplete in both weekly plots. The dashed horizontal reference on each plot is the median of the available previous six days, excluding today. The maximum label gives the scale of the bars. A short dash in the plot means unavailable records; a measured zero is a baseline mark.
- "NO HISTORY" and "--" indicate that the watch has no usable reading. "ALLOW HEALTH" indicates the service reported unavailable permissions. There are no fabricated metrics on the installed watch face. Some implementations may retain less HR history or report only daily totals.

The page reads on entry (if the minute changed) and at minute ticks while visible. Previous-day totals refresh at least every half hour while visible, and when the local date changes. No increased heart rate sensor sampling, transmission, or health-data persistence is performed by OmaTime. The existing five-page order is migrated intact. Enabling Health allows six digits in the workspace order and the watch stores updated preferences under a new key. The older release remains available separately.

## 0.2.1 terrain update

The earlier DEM view replaced only the ridgeline while retaining fixed foreground trees and water, which made the new profile difficult to recognize. The 0.2.1 live view changed the entire terrain scene using a 99-point elevation request and approximate equator-facing panorama. It is an artistic interpretation of a sparse sampled elevation model, without real trees, lakes, or a surveyed skyline.

If you want to compare, enable **Weather and terrain** and **Use local ridgelines**, save, and wait for the five-second DEM indicator to clear. Disable only **Use local ridgelines** and save to see the original illustration. Re-enable it to request a fresh profile. Theme IDs, workspace order, settings and existing Topo and forecast cache formats are unchanged.

## Install and choose your workspaces

1. Download the `.pbw` from the [latest GitHub release](https://github.com/b1ue/OmaTime/releases/latest) and open it with the Pebble app on your paired phone. Keep the `.pbw` extension. The same watch face ID updates the existing installation and preserves its theme and workspace preferences.
2. Select OmaTime on the watch. In the Pebble phone app, open the face settings. Check the pages you want and use the arrows to reorder them. Choose Home and save. At least one page stays enabled. Removing Home selects the first remaining page.
3. Shake your wrist or give the watch a firm physical tap to advance. Allow 1.25 seconds between gestures. The default return delay is 15 seconds. Choose Never to stay on the current page until the face restarts or settings change. With shake off, use Home to choose the page.
4. Enable **Weather and terrain** and save if you want live data. Allow location and internet access for the face. **Use local ridgelines** adds one (Classic) or two (Layered) panorama requests. Turn it off to retain the original landscape while using weather and Topo.

The header uses numbered boxes for one to three enabled pages. Four to seven pages use the current position and total, such as **2/5**. Position always follows your order. The time format follows the watch. In 12-hour mode AM or PM replaces the battery number beside the battery icon.

## Reading the face

- **Ridgeline** draws three distance bands in Layered mode, or the previous two in Classic mode. Each uses 33 directions from east to west facing the equator. The illustrated lake and trees are used only in original-art mode. See the 0.3.1 projection section for status indicators and sampling distances. Profiles expire after 24 hours; stale samples are discarded following a newer Topo sample. The 0.2.0 cache is retired, while the 0.2.1 and newer Classic cache is retained. The bottom row shows the current temperature, conditions and next sunrise or sunset. The sun uses local solar times when available, otherwise 06:00–18:00. The watch estimates the moon phase from UTC. Its arc represents progress through the night and does not predict moonrise or azimuth. Weather and Scout animations run in short bursts at entry and minute updates. You can turn them off.
- **Shell** shows the phone connection, steps when available and battery. The prompt is decorative.
- **Topo** draws north-up contours for an approximate 2.4 × 1.2 km patch centered on the last phone fix. The bottom numbers give the central elevation and full map width. The contour interval adapts to local relief. DEMO CONTOURS indicates sample artwork. CACHE means an old or disconnected grid. Use this view for illustration only.
- **Scout** provides a local briefing. 3H POP is the highest hourly precipitation probability in the next three hours. RISE and SET refer to the sun. The lower panel shows the estimated phase and a short status or suggestion. An optional note replaces the lower panel with two lines of 16 uppercase characters each. No AI service or messaging account is involved.
- **Health** shows exploratory pulse distributions and daily step and sleep histories when enabled. See the section above.
- **Complications** shows any three selected data rows in the Shell layout. See the 0.3.3 section.
- **System** shows watch battery, free app memory and data ages (RIDGE is the age of the panorama with Local ridgelines enabled; otherwise TERRAIN is the Topo age). With the optional helper linked, it shows phone battery and Linux CPU, RAM and disk usage percentages where available. An unavailable reading shows two dashes. Linux values reflect what the terminal can see.

## Optional Omalauncher sync

The watch face works independently of the helper. Download the versioned bundle for the matching `.pbw` and companion widget. The widget embeds the helper. The bundle also includes `omatime.py` for terminal-only use. [GitHub releases](https://github.com/b1ue/OmaTime/releases/latest) · [Companion setup](omalauncher/README.md)

~~~sh
python3 ~/Downloads/omatime.py
~~~

Python 3 is required. The script uses only the standard library. Leave the session running. In a second terminal, read `~/.cache/omatime/bridge.token` and enter that token in OmaTime settings. Enable **Follow Omalauncher**, allow **Local Network**, and save. The phone checks roughly once per minute on ordinary pages, and every 10 seconds on System or Complications with helper metrics.

The helper serves theme, system, complication and watch readings on `127.0.0.1:17421`. Data reads and writes require the pairing token. A public readiness endpoint returns only the helper version and whether the companion started it. When both **Follow Omalauncher** and **Weather and terrain** are enabled, the paired helper can supply a recent Omalauncher location. If you see NO SYNC, check that the bridge is running, the token is saved, and Local Network is allowed.

Watch battery, charging state and the active workspace are cached in `~/.cache/omatime/watch.json`. **Share steps and pulse with Omalauncher** is off by default. The helper serves those readings from memory and clears them when they expire or when it receives the opt-out. The companion shows when it last received telemetry.

## Palettes

Theme numbers 0–15 in order are Tokyo Night, Gruvbox, Hackerman, Retro 82, Catppuccin, Vantablack, Säule, Everforest, Dot Matrix, IBM ANSI, Nord, Kanagawa, Rosé Pine Dawn, Ristretto, Jade Horse and Miasma. See previews/theme-0.png through previews/theme-15.png for each theme in all seven layouts. Images use sample readings and sample GLO-90 terrain. Colors are adapted to the display.

- [Säule](https://github.com/ElijahL/omarchy-saule-theme) uses moss green and ochre. [Everforest](https://github.com/SimonSchubert/omalauncher/blob/main/app/src/main/assets/themes/everforest.toml) uses a cooler teal accent. The two are separate choices. Pixel patterns approximate their intermediate tones on the 64-color LCD.
- Dot Matrix draws a grayscale clock with round lamps and a field of dim dots. Its palette is based on [Dot Matrice](https://github.com/labrat-0/omarchy-dot-matrice-theme), the closest match in the Omalauncher catalog.
- [IBM ANSI](https://github.com/keylimesoda/omarchy-ibm-ansi) uses the original green accent and selected ANSI colors on black.

## Data, privacy and recovery

Live data starts **off**. With it enabled, the phone requests a location and sends coordinates to api.open-meteo.com for forecast and elevation. No location is sent to the developer. Weather queries use three decimal places, terrain uses a four-decimal grid. The watch stores preferences, weather, times and 91 elevation samples, plus the two-band Classic and three-band Layered panorama profiles when enabled. A note is stored in the phone app and on the watch. Avoid sensitive content. Turning live data off clears the watch's weather and elevation cache once settings reach the watch.

The face asks for updates about every 30 minutes while active, plus on startup, reconnection or saving. Failed requests retry after about 10 minutes. Weather older than two hours is hidden. CACHE indicates a disconnected, old or unrefreshed terrain patch. DEMO CONTOURS means there is no local grid yet. If the watch says NO LOCATION, check both phone and Pebble permissions. RETRY LATER indicates a weather request failure. Save settings again with the face active after restoring connectivity. Verify that Shell shows ONLINE.

## Building and testing

Built with Pebble Tool 5.5.1 and SDK 4.44 on Linux. The watch build uses no project npm packages. Run from the directory containing `package.json`. [Pebble SDK setup](https://developer.repebble.com/sdk/)

~~~sh
pebble build
python3 tools/package_release.py
pebble install --emulator emery
pebble emu-tap --emulator emery
pebble emu-app-config --emulator emery --uuid 4397f226-e7dc-44d9-ae38-db0c19e9eaa7
~~~

The SDK writes a `.pbw` under `build/`. The packaging script checks the version and UUID and collects the files for a GitHub release under `build/release/`. GitHub Actions runs the host tests and builds the Emery release files for each pull request. The stock ARM linker emits its LOAD segment RWX warning, as it does on the SDK starter project.

For a release, push an annotated version tag such as `v0.4.4` on the release commit in `main`. Use the tag annotation for the release notes. Once tests and the Emery build pass, GitHub Actions publishes the matching installer, bundle, widget and standalone helper to GitHub Releases. The tag must match the version in `package.json`. Ordinary pushes to `main` run CI without publishing.

After changing `bridge/omatime.py`, copy it to the standalone `omatime.py` and run `python3 tools/embed_helper.py` to update the companion's readable copy.

~~~sh
node tests/phone.js
node tests/favorites.js
node tests/helper.js
node tests/outbox.js
npm ci
node tests/settings.js
python3 tests/bridge_test.py
cc -O1 -DHOST -Wall -Wextra -Werror -fsanitize=address,undefined -no-pie src/c/render.c src/c/model.c tests/render_test.c -lm -o render-test
./render-test
cc -DHOST -D_POSIX_C_SOURCE=200809L -Itests/health_stub src/c/model.c src/c/health_watch.c tests/health_watch_test.c -lm -o health-adapter-test
./health-adapter-test
cc -DHOST src/c/render.c src/c/model.c tools/preview.c -lm -o preview
./preview 0 1 > sample.ppm
~~~

The preview takes a theme number 0–15 and a colon switch of 0 or 1. Health shown in the preview is synthetic example data. An optional third argument shows original artwork (1), a flat synthetic horizon (2), or a mountainous synthetic horizon (3) instead of the downloaded rolling-terrain fixture (0). Mode 4 demonstrates the Health page with no readings, and mode 5 restores the Classic projection. Three further integer arguments select the complication IDs. The default is 0, 1, 2. IDs 0–15 are built-in readings, 16–20 are Pebble favorites, 21–67 are Omalauncher readings, and 68–73 are rotations. See the option values in `config.html` for the full list. An optional final argument selects the rotation step, starting at zero. These examples use synthetic readings.

~~~sh
./preview 6 1 0 3 6 10 > activity.ppm
# Phone battery, Rotate power and Rotate all at two consecutive steps
./preview 0 1 0 12 69 68 0 > first.ppm
./preview 0 1 0 12 69 68 1 > second.ppm
~~~

To regenerate the ridgeline comparison, compile and run
   
~~~sh
cc -DHOST src/c/render.c src/c/model.c tools/ridge_compare.c -lm -o ridge-compare
node tools/ridge_compare.js rolling ./ridge-compare 0 > comparison.ppm
~~~

The script also accepts valley and flat fixtures. Both renderings share the stored base samples from Open-Meteo, with extra samples used by Layered. Preview clock and weather are examples.

## Credits

Exploratory health plot inspiration: [Tukey EDA by Elcano](https://forum.rebble.io/t/watchface-tukey-eda-by-elcano/1209). Pebble [HealthService API](https://developer.repebble.com/docs/c/Foundation/Event_Service/HealthService/) and [HRM guide](https://developer.repebble.com/guides/events-and-services/hrm/).


Visual inspiration from [Omarchy](https://omarchy.org/) and [Simon Schubert's Omalauncher](https://github.com/SimonSchubert/omalauncher). The landscapes, lettering, contours and runtime are original to this project. No launcher code or wallpapers are bundled. SDK build script from the Pebble C template.

Weather and elevation from [Open-Meteo](https://open-meteo.com/) under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). [Elevation API](https://open-meteo.com/en/docs/elevation-api) uses Copernicus DEM GLO-90, sampled at 200 m spacing for Topo and separate distance rings for Ridgeline, then interpolated for display. [Copernicus DEM dataset](https://doi.org/10.5270/ESA-c5d3d65). Check [service terms](https://open-meteo.com/en/terms) before public distribution or commercial use.


## License

The original OmaTime source is available under the [MIT License](LICENSE). Third-party data and the service terms noted above remain subject to their respective licenses.

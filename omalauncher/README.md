# OmaTime on Omalauncher

Download and extract the versioned bundle on the phone paired with your Pebble Time 2. [GitHub releases](https://github.com/b1ue/OmaTime/releases/latest)

For a development build, extract the bundle from the workflow's **OmaTime-release-files** artifact. [GitHub Actions](https://github.com/b1ue/OmaTime/actions)

If you already have the 0.4.3 companion and helper 3.3, you can keep them and install just the 0.4.4 watch face. It includes the updated PebbleKit JS.

1. Open the matching OmaTime Pebble installer in the Pebble app. Bridge pairing requires watchface 0.4.2 or newer.
2. From the extracted bundle in Omalauncher Linux, copy in the companion widget.

   ```sh
   mkdir -p ~/.config/omalauncher/widgets
   cp omatime.owl ~/.config/omalauncher/widgets/omatime.owl
   ```

3. Stop any earlier standalone helper. Open the companion and tap **Start Bridge**, or tap **Restart Bridge** if the companion already manages it. Tap **Show Pairing Token** if you need to pair.
4. In the Pebble app, open OmaTime settings, enable **Follow Omalauncher**, allow Local Network, and save. Enter the pairing token on first setup. The app remembers it across updates and restarts. After reboot, tap **Start Bridge** again and open Pebble if sync needs waking.

The 0.4.4 companion embeds helper 3.3 and requires a launcher with Owl 33 support. The bundled `omatime.py` can also run in a terminal. To pair a terminal-run bridge, read `~/.cache/omatime/bridge.token` while the helper is running. The companion can read the same token from Linux.

**Share steps and pulse with Omalauncher** is a separate option in OmaTime settings. The helper holds opted-in readings in memory and clears them when they expire or when it receives the opt-out. Battery, charging state and workspace can be shown from a local cache until those readings expire.

## Checking rotation and favorites

1. In Pebble, enable **Complications** and **Follow Omalauncher**. Try **Rotate power** in one row, a fixed reading such as **Phone steps today** in another, and a configured **Pebble favorite** in the third. Set a longer **Return home** delay or make Complications the home workspace to see the minute rotation.
2. Leave and revisit the workspace to advance the rotating row. Check **Rotate activity and environment** on a phone with missing sensors and confirm the rotation continues through available readings.
3. Try a reliable favorite such as Phone Battery and one that previously showed dashes. Disconnect and reconnect the watch, revisit Complications, and check whether each row comes back. Record the text shown if a favorite stays unavailable.
4. Select the custom status reading in one row. With Complications still open, disconnect the watch, change the custom reading twice in the companion, and reconnect. Check that the current value arrives without changing workspaces or cycling through intermediate values.

Android-only values can expire while the companion page is out of view. Media and notification counts need Android notification access. The compass needs a reliable magnetic heading. Phone steps need activity access and a step counter.

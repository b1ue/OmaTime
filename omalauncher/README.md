# OmaTime on Omalauncher

Download and extract the versioned bundle on the phone paired with your Pebble Time 2. [GitHub releases](https://github.com/b1ue/OmaTime/releases/latest)

For a development build, extract the bundle from the workflow's **OmaTime-release-files** artifact. [GitHub Actions](https://github.com/b1ue/OmaTime/actions)

1. Open the matching OmaTime Pebble installer in the Pebble app. Bridge pairing requires watchface 0.4.2 or newer.
2. From the extracted bundle in Omalauncher Linux, copy in the companion widget.

   ```sh
   mkdir -p ~/.config/omalauncher/widgets
   cp omatime.owl ~/.config/omalauncher/widgets/omatime.owl
   ```

3. Stop any earlier standalone helper. Open the companion, tap **Start Bridge**, then tap **Show Pairing Token**.
4. In the Pebble app, open OmaTime settings, enable **Follow Omalauncher**, allow Local Network, enter the token, and save. The token is saved for future sessions. After reboot, tap **Start Bridge** again and open Pebble if sync needs waking.

The 0.4.3 companion embeds helper 3.3 and requires a launcher with Owl 33 support. The bundled `omatime.py` can also run in a terminal. To pair a terminal-run bridge, read `~/.cache/omatime/bridge.token` while the helper is running. The companion can read the same token from Linux.

**Share steps and pulse with Omalauncher** is a separate option in OmaTime settings. The helper holds opted-in readings in memory and clears them when they expire or when it receives the opt-out. Battery, charging state and workspace can be shown from a local cache until those readings expire.

## Testing 0.4.3

1. Install the preview PBW and copy in its matching widget. If the previous companion bridge is running, tap **Restart Bridge**. A standalone bridge can be restarted with the matching `omatime.py`. The existing pairing token is reused.
2. In Pebble, enable **Complications** and **Follow Omalauncher**. Try **Rotate power** in one row, a fixed reading such as **Phone steps today** in another, and a configured **Pebble favorite** in the third. Set a longer **Return home** delay or make Complications the home workspace to see the minute rotation.
3. Leave and revisit the workspace to advance the rotating row. Check **Rotate activity and environment** on a phone with missing sensors and confirm the rotation continues through available readings.
4. Try a reliable favorite such as Phone Battery and one that previously showed dashes. Disconnect and reconnect the watch, revisit Complications, and check whether each row comes back. Record the text shown if a favorite stays unavailable.

Android-only values can expire while the companion page is out of view. Media and notification counts need Android notification access. The compass needs a reliable magnetic heading. Phone steps need activity access and a step counter.

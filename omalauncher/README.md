# OmaTime on Omalauncher

Download and extract the versioned bundle on the phone paired with your Pebble Time 2. [GitHub releases](https://github.com/b1ue/OmaTime/releases/latest)

For a development build, extract the bundle from the workflow's **OmaTime-release-files** artifact. [GitHub Actions](https://github.com/b1ue/OmaTime/actions)

1. Open `OmaTime-<version>.pbw` in the Pebble app to install or update the watch face.
2. From the extracted bundle in Omalauncher Linux, copy in the matching helper and companion widget.

   ```sh
   mkdir -p ~/.local/share/omatime ~/.config/omalauncher/widgets
   cp omatime.py ~/.local/share/omatime/omatime.py
   cp omatime.owl ~/.config/omalauncher/widgets/omatime.owl
   ```

3. Open the OmaTime companion in Omalauncher. Use **Start Bridge** or **Restart Bridge** from the bridge controls. If you run the helper in a terminal, stop the previous copy before starting the new one with `python3 ~/.local/share/omatime/omatime.py`.
4. In the Pebble app, open OmaTime settings, enable **Follow Omalauncher**, allow Local Network, and save. The companion shows the watch's last report. Use **Open Pebble** to wake sync after a reboot and **Refresh metrics** for a fresh CPU and memory sample.

**Share steps and pulse with Omalauncher** is a separate option in OmaTime settings. Helper 3.1 holds opted-in readings in memory and clears them when they expire or when a reachable helper receives the opt-out. Battery, charging state and workspace can be shown from a local cache after the bridge stops, until those readings expire. The helper removes legacy health readings from that cache when it starts.

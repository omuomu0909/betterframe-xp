#!/bin/sh
# Build and install betterframe-xp (user space only, no sudo): the dashboard panel and the sharpen helper.
# It never restarts SteamVR. If SteamVR is running, the panel and the helper are restarted so this version runs now.
set -eu

src_dir=$(cd "$(dirname "$0")/.." && pwd)
data_dir="$HOME/.local/share/betterframe-xp"
conf_dir="$HOME/.config/betterframe-xp"
bin_dir="$HOME/.local/bin"
libexec_dir="$HOME/.local/libexec"
user_units="$HOME/.config/systemd/user"
# Only used to clean up 0.1.x (see remove_old_parts)
layer_dir="$HOME/.local/share/vulkan/implicit_layer.d"
steamvr_dropins="$user_units/steamvr.service.d"

# conf_set KEY VALUE: rewrite (or add) one line of params.conf
conf_set() {
    tmp="$conf_dir/params.conf.tmp"
    grep -v "^[[:space:]]*$1[[:space:]]*=" "$conf_dir/params.conf" > "$tmp" || true
    printf '%s = %s\n' "$1" "$2" >> "$tmp"
    mv -f "$tmp" "$conf_dir/params.conf"
}

# 0.2.0 has only the panel and the sharpen helper. 0.1.x also installed a Vulkan layer (the old XP sharpen, deband,
# grain, ...), its start-failure guard, and a helper that lowered the refresh rate during passthrough. The panel has no
# switches for them any more, so take them out instead of leaving them running. Only files this tool installed.
remove_old_parts() {
    removed=''
    if [ -f "$user_units/betterframe-xp-camera-refresh.service" ] || [ -f "$libexec_dir/betterframe-xp-camera-refresh.py" ]; then
        # The helper puts the refresh rate it changed back when it stops (SIGTERM)
        systemctl --user disable --now betterframe-xp-camera-refresh.service >/dev/null 2>&1 || true
        rm -f "$user_units/betterframe-xp-camera-refresh.service" "$libexec_dir/betterframe-xp-camera-refresh.py"
        removed="$removed camera-refresh-helper"
    fi
    if [ -f "$steamvr_dropins/91-betterframe-xp.conf" ] || [ -f "$layer_dir/betterframe-xp.json" ] || [ -d "$data_dir/lib" ]; then
        # A running SteamVR keeps the old layer loaded until it restarts. Switch its effects off now (pass-through),
        # so nothing stays applied that the panel can no longer change.
        if [ -f "$conf_dir/params.conf" ]; then conf_set enabled 0; fi
        rm -f "$steamvr_dropins/91-betterframe-xp.conf" "$conf_dir/vulkan.env" "$conf_dir/vulkan.env.disabled" \
              "$conf_dir/guard-disabled" "$layer_dir/betterframe-xp.json" "$layer_dir/betterframe-xp-vrlink.json" \
              "$libexec_dir/betterframe-xp-guard"
        rm -rf "$data_dir/lib"
        removed="$removed vulkan-layer"
    fi
    if [ -n "$removed" ]; then
        systemctl --user daemon-reload
        echo "removed what 0.2.0 no longer has:$removed"
        echo '(a running SteamVR keeps the old layer loaded, with its effects off, until SteamVR restarts)'
    fi
}

# Build first: if the build fails, nothing that is installed now is replaced.
cmake -S "$src_dir/panel" -B "$src_dir/panel/build" -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build "$src_dir/panel/build" -j"$(nproc)"

install -d "$data_dir" "$conf_dir" "$bin_dir" "$libexec_dir" "$user_units"
remove_old_parts

install -m755 "$src_dir/contrib/betterframectl" "$bin_dir/betterframectl"
# Updater the panel's Update tab calls, and the version it compares against the newest release.
install -m755 "$src_dir/contrib/betterframe-xp-update" "$libexec_dir/betterframe-xp-update.new"
mv -f "$libexec_dir/betterframe-xp-update.new" "$libexec_dir/betterframe-xp-update"
if [ -f "$src_dir/VERSION" ]; then install -m644 "$src_dir/VERSION" "$data_dir/VERSION"; else echo 0.0.0 > "$data_dir/VERSION"; fi
# Sharpen helper: holds Frame's hardware sharpen above 100% (hwSharpenPercent in params.conf). It writes nothing
# while hwSharpenPercent is 100, and puts 100 back whenever it stops.
install -m755 "$src_dir/contrib/hw_sharpen.py" "$libexec_dir/betterframe-xp-sharpen.py.new"
mv -f "$libexec_dir/betterframe-xp-sharpen.py.new" "$libexec_dir/betterframe-xp-sharpen.py"
install -m644 "$src_dir/contrib/betterframe-xp-sharpen.service" "$user_units/betterframe-xp-sharpen.service"

[ -f "$conf_dir/params.conf" ] || install -m644 "$src_dir/contrib/params.conf" "$conf_dir/params.conf"

# Dashboard panel: installed AND enabled, so it shows up in the SteamVR dashboard (from the next SteamVR start, or now
# if SteamVR is running). `betterframectl panel-off` turns it off; re-running this script enables it again.
install -m755 "$src_dir/panel/build/betterframe-xp-panel" "$bin_dir/betterframe-xp-panel.new"
mv -f "$bin_dir/betterframe-xp-panel.new" "$bin_dir/betterframe-xp-panel"
# Entry for the dashboard's "+" list: a .desktop file plus hicolor icons (Steam looks the icon up in
# <size>/apps; 256 alone was not found, so 48/128/256 are all written). The panel draws its own icon.
# Exec is an absolute path because Steam may start it without ~/.local/bin in PATH.
data_home="${XDG_DATA_HOME:-$HOME/.local/share}"
for size in 48 128 256; do
    install -d "$data_home/icons/hicolor/${size}x${size}/apps"
    "$bin_dir/betterframe-xp-panel" --write-icon "$data_home/icons/hicolor/${size}x${size}/apps/betterframe-xp-panel.png" "$size" || true
done
install -d "$data_home/applications"
sed "s|@BINARY@|$bin_dir/betterframe-xp-panel|" "$src_dir/contrib/betterframe-xp-panel.desktop" > "$data_home/applications/betterframe-xp-panel.desktop.tmp"
chmod 644 "$data_home/applications/betterframe-xp-panel.desktop.tmp"
mv -f "$data_home/applications/betterframe-xp-panel.desktop.tmp" "$data_home/applications/betterframe-xp-panel.desktop"
if command -v update-desktop-database >/dev/null 2>&1; then update-desktop-database "$data_home/applications" || true; fi
if command -v gtk-update-icon-cache >/dev/null 2>&1 && [ -f "$data_home/icons/hicolor/index.theme" ]; then
    gtk-update-icon-cache -q "$data_home/icons/hicolor" || true
fi
install -m644 "$src_dir/contrib/betterframe-xp-panel.service" "$user_units/betterframe-xp-panel.service"

systemctl --user daemon-reload
systemctl --user enable betterframe-xp-sharpen.service >/dev/null 2>&1 || true
systemctl --user enable betterframe-xp-panel.service >/dev/null
# SteamVR already runs: (re)start the helper and the panel so they run this version. SteamVR itself is never restarted.
if systemctl --user is-active --quiet steamvr.service; then
    systemctl --user restart betterframe-xp-sharpen.service || true
    systemctl --user restart betterframe-xp-panel.service || true
fi
printf 'Installed betterframe-xp %s.\n' "$(cat "$data_dir/VERSION")"

#!/bin/sh
# betterframe-xp: one-command setup for Steam Frame (SteamOS, aarch64). User space only, no sudo.
#
#   sh contrib/setup.sh              check -> build -> install (the dashboard panel and the sharpen helper)
#   sh contrib/setup.sh --check      only check this machine (changes nothing, builds nothing)
#
# Safe to run again (it updates). It NEVER restarts SteamVR. If SteamVR is running, the panel and the
# sharpen helper start right away; otherwise they start with SteamVR.
set -u

src_dir=$(cd "$(dirname "$0")/.." && pwd)
check_only=0
for a in "$@"; do
    case "$a" in
        --check) check_only=1 ;;
        -h|--help) sed -n '2,8p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "unknown option: $a (see --help)" >&2; exit 2 ;;
    esac
done

say()  { printf '%s\n' "$*"; }
ok()   { printf '  [ok]   %s\n' "$*"; }
warn() { printf '  [warn] %s\n' "$*"; warnings=$((warnings + 1)); }
bad()  { printf '  [NG]   %s\n' "$*"; problems=$((problems + 1)); }
warnings=0; problems=0

say '== betterframe-xp setup =='
say 'Checking this machine...'

# --- who / where -------------------------------------------------------------
if [ "$(id -u)" = 0 ]; then
    bad 'running as root. Run as the normal user (steamos): files go to ~/.local and ~/.config'
else
    ok "user: $(id -un) (no root needed)"
fi

arch=$(uname -m)
if [ "$arch" = aarch64 ]; then ok "CPU: $arch"
else bad "CPU is $arch. This is made for Steam Frame (aarch64)"; fi

if [ -r /etc/os-release ] && grep -q '^ID=steamos' /etc/os-release; then
    ok "OS: SteamOS $(sed -n 's/^VERSION_ID=//p' /etc/os-release)"
else
    warn 'this does not look like SteamOS. Nothing is known to work elsewhere'
fi

# --- build tools and what the panel / helper need ------------------------------
missing=''
for c in cmake gcc g++ pkg-config install python3; do
    command -v "$c" >/dev/null 2>&1 || missing="$missing $c"
done
if [ -n "$missing" ]; then
    bad "missing tools:$missing"
else
    ok 'tools: cmake gcc g++ pkg-config python3'
fi

openvr_lib=/opt/steamvr/bin/linuxarm64
for m in cairo freetype2 vulkan; do
    if ! pkg-config --exists "$m" 2>/dev/null; then
        bad "panel: development files for '$m' not found"
    fi
done
if [ ! -f "$openvr_lib/libopenvr_api.so" ]; then
    bad "panel: $openvr_lib/libopenvr_api.so not found (is SteamVR installed?)"
fi
if [ ! -d /usr/share/fonts/noto-cjk ]; then
    bad 'panel: /usr/share/fonts/noto-cjk not found. The panel text is Japanese/English in this font and will not show'
fi
# The sharpen helper writes Frame's display driver files in debugfs (user steamos can, through the perf group)
dpu_ok=0
for d in /sys/kernel/debug/dri/*/debug; do
    if [ -w "$d/cac_sharpness_r" ] && [ -w "$d/cac_sharpness_g" ]; then dpu_ok=1; break; fi
done
if [ "$dpu_ok" = 1 ]; then ok 'display driver files for the sharpen are writable'
else warn 'the display driver files (cac_sharpness_r / _g) are not writable here: the sharpen above 100% will not work (the eye-tracking switches still do)'; fi

# --- state / disk ------------------------------------------------------------
free_kb=$(df -Pk "$HOME" 2>/dev/null | awk 'NR==2{print $4}')
if [ -n "${free_kb:-}" ] && [ "$free_kb" -lt 262144 ]; then bad "less than 256 MB free in \$HOME"
else ok 'disk space in $HOME'; fi

if pgrep -x vrserver >/dev/null 2>&1; then
    ok 'SteamVR is running now (it will not be restarted; the panel and the helper start now)'
fi
if [ -f "$HOME/.local/bin/betterframectl" ]; then
    say "  [info] already installed here: this run updates it ($("$HOME/.local/bin/betterframectl" status 2>/dev/null | head -1))"
fi

if [ "$problems" -gt 0 ]; then
    say ''
    say "Cannot continue: $problems problem(s) above (marked [NG]). Nothing was changed."
    say 'See "Requirements" in the README. SteamOS 0.5.6 had all of these preinstalled.'
    exit 1
fi
if [ "$check_only" = 1 ]; then
    say ''
    say "Check passed ($warnings warning(s)). Nothing was changed. Run without --check to install."
    exit 0
fi

# --- build + install ---------------------------------------------------------
say ''
say 'Building and installing (about 1 minute)...'
log=$(mktemp "${TMPDIR:-/tmp}/betterframe-xp-setup.XXXXXX")
if sh "$src_dir/contrib/install.sh" >"$log" 2>&1; then
    ok 'built and installed under ~/.local and ~/.config'
    grep -e '^removed' -e '^(a running' "$log" | sed 's/^/  [info] /' || true
else
    say ''
    say 'The build or install failed. Last lines of the log:'
    tail -n 25 "$log"
    say ''
    say "Full log: $log"
    exit 1
fi
rm -f "$log"

if [ "$(systemctl --user is-enabled betterframe-xp-panel.service 2>/dev/null)" = enabled ]; then
    ok 'panel enabled: it shows in the SteamVR dashboard'
else
    warn 'panel is NOT enabled, so it will not show in the dashboard. Run: betterframectl panel-on'
fi

# --- what happens next -------------------------------------------------------
say ''
say 'Done. Next:'
say '  1. Open the SteamVR dashboard and choose "BetterFrame XP" (if SteamVR was not running, it shows from the next start).'
say '  2. Sharpen tab: Frame standard sharpen 100..200%.  SteamVR tab: the two eye-tracking corrections.'
say '     Or from a shell:  ~/.local/bin/betterframectl sharpen set 150   /   betterframectl gaze reproj off'
say '  Undo everything: ~/.local/bin/betterframectl uninstall'
exit 0

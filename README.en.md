# BetterFrame XP

日本語: [README.md](README.md)

A small tool for Steam Frame that does two things, from a panel in the SteamVR dashboard:

1. **Push Frame's standard sharpen above 100%** (up to 200%). The "Display sharpness" setting in SteamVR stops at 100%. The slider in the panel changes it live. It is done by the display hardware, so it uses no GPU.
2. **Switch the two eye-tracking corrections on or off** (depth correction / eye position correction). These are hidden SteamVR settings that Valve took out of the settings screen.

> **Status: prototype.** Tested on the author's single Frame only. **How it looks above 100% has not been checked by eye yet.** It is built so you can undo it, but there is no guarantee.

> **0.2.0 is a big simplification.** The Vulkan layer of 0.1.x (the old XP sharpen = CAS, deband, grain, ...) is gone. Updating from 0.1.x, `install.sh` cleans up the old parts (see [Updating from 0.1.x](#updating-from-01x)).

## The panel

| Sharpen | SteamVR | Update |
|---|---|---|
| ![Sharpen tab](docs/images/panel-sharpen-en.png) | ![SteamVR tab](docs/images/panel-steamvr-en.png) | ![Update tab](docs/images/panel-update-en.png) |

The pictures are drawn by the panel program itself without SteamVR (`betterframe-xp-panel --render-png`). The Sharpen tab shows a sample at 150% (applied); the switch states on the SteamVR tab are a sample too.

## Install (one command, on the Frame)

```sh
git clone https://github.com/omuomu0909/betterframe-xp.git && cd betterframe-xp
sh contrib/setup.sh
```

It checks, builds (about a minute) and installs. If something is missing, it stops with the reason and changes nothing. To only check: `sh contrib/setup.sh --check`.

**It never restarts SteamVR.** If SteamVR is running, the panel and the sharpen helper start right away; otherwise they show up at the next SteamVR start. Open "BetterFrame XP" in the dashboard.

Requirements: Steam Frame (SteamOS, aarch64). No root. The build tools (`cmake`, `g++`, ...) and `python3` came preinstalled on SteamOS 0.5.6. The panel text uses the `noto-cjk` font. The panel is Japanese by default; switch with "日本語 / English" at the top right.

## Usage

### Frame's standard sharpen above 100% (Sharpen tab)

- The slider goes from 100 to 200% (steps of 5%). The panel saves the value (every 0.15 s while dragging) and the helper applies it within 0.25 s. "Back to 100%" resets it.
- The line below shows the state ("Applied: read back 150% from the driver", or that it could not write, or that SteamVR rewrote it).
- To go below 100%, use SteamVR's own "Display sharpness" (leave this slider at 100%). While it is at 100%, this tool writes nothing.

How it works: SteamVR's Frame driver writes the setting × 100 into two display-controller files (debugfs `cac_sharpness_r` and `cac_sharpness_g`) and never goes above 100. The helper (`betterframe-xp-sharpen`) writes 101..200 into the same two files and always reads them back. It never writes more than 200.

**It goes back to 100% by itself** when the panel is closed or stops (no "alive" mark for more than 10 s), when the helper stops, or when a new display error (`dpu error` in `dmesg`) appears. SteamVR's driver rewrites the value when SteamVR starts or when you move SteamVR's slider; the helper reads it back and fixes it within a second (if it keeps getting rewritten, it backs off for 30 s).

The same from a shell:

```sh
betterframectl sharpen set 150   # 150% (only 100..200 is accepted)
betterframectl sharpen reset     # back to 100%
betterframectl sharpen           # the value, the helper's state, and what the driver holds now
```

Details: [docs/SETTINGS.md](docs/SETTINGS.md) (Japanese).

### Eye-tracking corrections (SteamVR tab)

| Switch | SteamVR setting | The author's experience (one person, one device) |
|---|---|---|
| Depth correction (gaze-aware reprojection) | `steamvr.gazeDepReprojectEnable2` | OFF reduced judder when moving the head while looking at the edge of the view. The change that helped most |
| Eye position correction (probably pupil position correction) | `steamvr.gazeDepEyeToHeadEnable2` | Stable with OFF together with depth correction (effect alone not verified). OFF matches Valve's default |

- Only the switches on this tab write SteamVR's own settings, and only when you press them.
- The value before the first change is kept once in `~/.config/betterframe-xp/gaze-before.conf`; `betterframectl uninstall` puts it back.
- If a change has no effect, restart SteamVR (this tool never does).
- Commands: `betterframectl gaze` (current values), `betterframectl gaze reproj off`, `betterframectl gaze eye off` (`on` to turn on).

### Closing the panel / showing it again

- Hover the BetterFrame XP icon in the dashboard's icon bar and press "close": the panel exits and **Frame's standard sharpen goes back to 100%** (so it does not stay raised with no screen to change it). The eye-tracking corrections stay as they are.
- To show it again, pick "BetterFrame XP" from the dashboard's "+" list. It also comes back at the next SteamVR start. To keep it away: `betterframectl panel-off`.

### Updating

The "Update" tab asks GitHub for the newest release; if there is one, "Update to this version" installs it. The download is checked against SHA-256 before it is installed. The update runs in its own process and keeps going if you close the panel. When it is done, only the panel and the helper restart (SteamVR is not restarted). The hourly check can be switched off on the same tab. By hand: `git pull`, then `sh contrib/setup.sh`.

## Recommended SteamVR settings

What worked on the author's single Frame (one person's view; your mileage may vary).

| Setting | Recommended | Where | Why |
|---|---|---|---|
| Advanced supersampling | Off | SteamVR on the PC | Clearer and lighter with it off (the author's view) |
| Resolution | 200-300% (author: 250%) | SteamVR on the PC | With GPU headroom, higher means less of the compression blur (the author's view) |
| Depth correction (gaze-aware reprojection) | OFF | The panel's "SteamVR" tab on the Frame | Helped most against judder on the author's setup |
| Eye position correction | OFF | Same | Stable with OFF together with depth correction (effect alone not verified) |

## Undo

```sh
betterframectl sharpen reset   # Frame's standard sharpen back to 100% (at once)
betterframectl panel-off       # stop the panel and keep it away from the next SteamVR start too
betterframectl uninstall       # remove everything (also restores the eye-tracking corrections; run it with SteamVR running)
```

## Updating from 0.1.x

The 0.2.0 `install.sh` (also used by the panel's Update tab and `setup.sh`) removes what 0.1.x installed and 0.2.0 no longer has. It only removes files this tool installed.

- The Vulkan layer (`~/.local/share/betterframe-xp/lib/`, `~/.local/share/vulkan/implicit_layer.d/betterframe-xp.json`), the SteamVR start drop-in (`steamvr.service.d/91-betterframe-xp.conf`), `vulkan.env`, and the start-failure guard.
- The helper that lowered the refresh rate during passthrough (an unreleased prototype; it puts the old rate back when it stops).

A running SteamVR keeps the old layer loaded until it restarts. So that no effect stays on in the meantime, `enabled = 0` (pass-through) is written to `params.conf`. From the next SteamVR start, the layer is not loaded. To go back to the old version, install release `v0.1.2` again.

## Good to know

- **How it looks above 100% has not been checked by eye yet.** If you see black-and-white fringes, grain or flicker, press "Back to 100%". On the author's Frame, 120 / 150 / 200% were written and read back, and display errors (`dpu error`) did not increase.
- The helper can write the display files because on Frame's SteamOS the user `steamos` is in the files' group (`perf`). An OS update may change that (`setup.sh --check` tests whether they are writable).
- Whether actions on the PC side (while Steam Link is connected) rewrite the value has not been tested. If they do, the helper reads it back and fixes it.
- The effect of the eye-tracking corrections is one person's experience on one device.
- An OS or SteamVR update may break it.

## Documents

| Document | Contents |
|---|---|
| [docs/GUIDE.md](docs/GUIDE.md) | Full guide: where everything is, undoing, known issues (Japanese) |
| [docs/SETTINGS.md](docs/SETTINGS.md) | Every setting, and what is and is not verified (Japanese) |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | How it is built: panel, helper, updater (Japanese) |
| [CHANGELOG.md](CHANGELOG.md) | Changes per version (Japanese) |
| [THIRD_PARTY.md](THIRD_PARTY.md) | Code taken from other projects, and licenses |

## License

MIT License ([LICENSE](LICENSE)). Copyright (c) 2026 omuomu0909.

Code taken from other projects keeps its own license; see [THIRD_PARTY.md](THIRD_PARTY.md) and each directory's `LICENSE` (part of the panel is MIT, the OpenVR header is BSD-3-Clause).

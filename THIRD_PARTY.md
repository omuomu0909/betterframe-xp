# Third-party code

The original code in this repository is under the MIT License (`LICENSE`).
Code taken from other projects keeps its own license, as listed below.

## panel/ (betterframe-xp-panel)
- `panel/src/{draw,vk_texture,vr_overlay}.*` : FrameColor (MIT, `panel/LICENSE.framecolor`). Dashboard key/name changed to `local.betterframe-xp` / `BetterFrame XP`.
- `panel/third_party/openvr/openvr.h` : Valve OpenVR SDK (BSD-3-Clause, `panel/third_party/openvr/LICENSE`).
- Eye-tracking correction switches (`VrOverlay::readGazeSettings` / `setSteamVrBool` in `panel/src/vr_overlay.*`, `Gaze` in `panel_main.cpp`): taken from the author's own `frame-diag-overlay` tool (not part of this repository). `betterframectl gaze` / `uninstall` do the same through SteamVR's `vrcmd`. They only call OpenVR's `IVRSettings::GetBool` / `SetBool` on `steamvr.gazeDepReprojectEnable2` / `steamvr.gazeDepEyeToHeadEnable2`.

- The update tab (`panel/src/update_check.*`, `contrib/betterframe-xp-update`) follows the idea of
  frameeyeosc's updater (https://github.com/sasaken1102r/frameeyeosc, MIT): ask GitHub for the latest
  release and install it from the panel. It was written from scratch for this project; no code was copied.

## contrib/
- `contrib/hw_sharpen.py` (the sharpen helper) is original code. It writes the same two debugfs files
  (`cac_sharpness_r` / `cac_sharpness_g`) that SteamVR's Frame driver writes for its "display sharpness" setting.

## Removed in 0.2.0
Up to 0.1.2 this repository also had `layer/`, a Vulkan layer derived from FrameColor's modified vkBasalt
(zlib), with AMD FidelityFX CAS (MIT) and haasn's deband (MIT) in its shader. That code is no longer part of
the source; its license texts are in the history (tag `v0.1.2`, `THIRD_PARTY.md` and `layer/LICENSE`).

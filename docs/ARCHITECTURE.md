# 技術説明: どう動いているか

## 全体像

```
[SteamVR のダッシュボード]
     │ OpenVR オーバーレイ
     ▼
betterframe-xp-panel（C++）──── params.conf ────▶ betterframe-xp-sharpen（Python、常駐）
     │  hwSharpenPercent を書く      ▲ 0.25 秒ごとに読む       │ 101〜200 を書いて読み戻す
     │  panel-alive を 1 秒ごと      │                          ▼
     │                               │            debugfs: cac_sharpness_r / _g（ディスプレイコントローラー）
     │                       hw-sharpen（状態）◀──────────┘     ▲ SteamVR のドライバーも書く（0〜100）
     │
     └─ IVRSettings ──▶ steamvr.gazeDepReprojectEnable2 / gazeDepEyeToHeadEnable2（SteamVR の設定）
```

部品は 3 つ。すべて Frame の上で、ユーザー `steamos` の権限で動く。

| 部品 | 言語 | 起動 | 役目 |
|---|---|---|---|
| パネル `betterframe-xp-panel` | C++（cairo で描き、Vulkan のテクスチャで OpenVR に渡す） | systemd ユーザーユニット（SteamVR と一緒） | シャープの値を `params.conf` に書く。視線の補正を SteamVR の設定に書く。更新タブ |
| ヘルパー `betterframe-xp-sharpen` | Python 3（標準ライブラリだけ） | systemd ユーザーユニット（SteamVR と一緒） | `hwSharpenPercent` をディスプレイのファイルに書いて保つ。安全のために 100 に戻す |
| `betterframectl` / `betterframe-xp-update` | sh | 手で / パネルから | 操作と状態の表示 / GitHub のリリースの確認と入れ替え |

## 1. Frame 標準シャープ（`contrib/hw_sharpen.py`）

- SteamVR の Frame 用ドライバー（`driver_cv.so`）は、設定 `steamvr.hwSharpening`（0〜1）× 100 の整数を、DPU の debugfs `cac_sharpness_r` と `cac_sharpness_g` に書く。100 を超えない。値は 8 ビット（256 以上は折り返す）。
- ヘルパーは、`params.conf` の `hwSharpenPercent` を 0.25 秒ごとに読み、100〜200 の整数に丸める（壊れた値は 100）。101 以上なら 2 つのファイルに書いて、すぐ読み戻す。100 なら何も書かない（100 に戻すときだけ 100 を書く）。
- 1 秒ごとに読み戻し、ドライバーに書き換えられていたら書き直す。60 秒の窓で 5 回に達したら、30 秒だけ書かない（SteamVR のスライダーと取り合わない）。
- 2 秒ごとに `dmesg` の `dpu error` を数え、起動後に増えたら 100 に戻して止まる（`hwSharpenPercent` が変わるまで）。
- パネルの「動いている印」（`$XDG_RUNTIME_DIR/betterframe-xp/panel-alive`、中身は時刻）が 10 秒より古い・無いときは 100 に戻す。パネルは 1 秒ごとに書き、終わるときに消す。
- SIGTERM / SIGINT で 100 に戻してから終わる。systemd の `ExecStopPost` でも `--restore` を呼ぶ。100 を超えた値を書いている間は `~/.config/betterframe-xp/hw-sharpen/state.json` に残し、落ちたあとの次の起動で戻す。
- 状態は 1 秒ごとに `$XDG_RUNTIME_DIR/betterframe-xp/hw-sharpen`（`key = value`）に書く（`target` `wanted` `applied` `r` `g` `state` `reapplied` `dpuErrors` `pauseLeft`）。止まるときは `time = 0` を書く。
- 単体テスト（範囲外を書かない、読み戻しの不一致、書けない、取り合いと手を引く、dpu error、止まるときの 100 戻し、落ちたあとの戻し）は作者の手元にあり、このリポジトリには含めていない。

## 2. パネル（`panel/`）

- FrameColor のパネル（OpenVR の接続、cairo の描画、Vulkan のテクスチャ）を元にしている。画像は 1200×720 px、ダッシュボードで幅 2.0 m。
- 起動時に `VRApplication_Background` で SteamVR が動いているかを確かめてから、オーバーレイとしてつなぐ（SteamVR を勝手に起動しない）。
- 見えている間だけ 33 ms ごとに回り、描き直しが要るときだけ描く。隠れている間は 250 ms ごと。
- スライダーの値は、ドラッグ中は 150 ms ごと、離したらすぐ `params.conf` に書く（一時ファイル → rename。コメントと知らないキーは残す）。見えている間は 1 秒ごとに `params.conf` を読み直し、外から変えられた `hwSharpenPercent` に追いつく。
- ヘルパーの状態ファイルは、見えている間 1 秒ごとに読む（3 秒より古ければ「ヘルパーが動いていない」）。
- 視線の補正: スイッチを押したときだけ、`IVRSettings::GetBool` で今の値を読み、最初の値を `gaze-before.conf` に残してから（残せなければ書かない）、反転した値を `SetBool` で書いて、読み直して表示する。見えている間は 3 秒ごとに読み直す。
- ダッシュボードの「閉じる」（`VREvent_OverlayClosed`）: `hwSharpenPercent = 100` を書いて、終了コード 0 で終わる（systemd は再起動しない）。
- `--render-png <out.png> [sharpen|steamvr|update] [ja|en]`: SteamVR なしで画面を PNG に描く（見た目の確認用。`BFXP_PREVIEW_HW`、`BFXP_PREVIEW_HW_PERCENT` でヘルパーの状態の見本を出せる）。`--write-icon` はダッシュボードの「＋」の一覧のアイコン。
- 単体テスト（`params.conf` の読み書き、スライダーの範囲、最初の値の記録、状態ファイル、動いている印）も、作者の手元にある。

## 3. 更新（`contrib/betterframe-xp-update`、`panel/src/update_check.*`）

- パネルは別スレッドで `betterframe-xp-update check | start | status` を呼び、1 行の JSON を読む。
- `start` は、自分のコピーを `systemd-run --user`（`Nice=19`）の一時ユニットで動かす（パネルが閉じても、`install.sh` がパネルを起動し直しても続く）。
- ダウンロードは `github.com` だけ。`SHA256SUMS` と合わなければ何も入れない。展開した中の `contrib/install.sh` を実行する。
- `install.sh` は SteamVR が動いていればヘルパーとパネルを起動し直す。新しいパネルは、更新の状態（`done`）の版が自分の版と同じなら、何も知らせない。

## 4. 0.1.x からの変化

0.1.x は、Frame の `vrcompositor` に読み込ませる Vulkan レイヤー（FrameColor の改造 vkBasalt が元）で、表示の直前に CAS シャープ・デバンド・グレインを掛けていた。0.2.0 では、シャープを Frame 標準のハードウェアのシャープ（GPU を使わない）に任せ、レイヤーを外した。そのため、SteamVR の再起動が要る操作も無くなった。0.1.x のコードは、リポジトリの履歴（タグ `v0.1.2`）にある。

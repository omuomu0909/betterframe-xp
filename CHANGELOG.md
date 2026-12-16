# 変更履歴

形式は [Keep a Changelog](https://keepachangelog.com/ja/1.1.0/) に近い。版番号は `VERSION` と同じ。

## 0.2.0 (2026-12-16)

**大きく簡素化した。** できることを 2 つに絞った: Frame 標準シャープを 100% より強くする（200% まで）、視線の補正 2 つをオン/オフする。それ以外（Vulkan レイヤーとその機能）は外した。

### 追加

- **Frame 標準シャープを 100〜200% に**（パネルの「シャープ」タブのスライダー、`betterframectl sharpen [status|set 100..200|reset]`、`params.conf` の `hwSharpenPercent`、既定 100）。SteamVR の「ディスプレイのシャープネス」は 100% が上限。常駐のヘルパー `betterframe-xp-sharpen`（`contrib/hw_sharpen.py`、SteamVR と一緒に起動）が、ドライバーと同じディスプレイの 2 つのファイル（debugfs の `cac_sharpness_r` / `_g`）に 101〜200 を書き、必ず読み戻す。201 以上は書かない。ドライバーに書き換えられたら 1 秒以内に直す（取り合いが続けば 30 秒手を引く）。パネルを閉じた・止まった、ヘルパーが止まった、新しい `dpu error` が出た、のときは 100 に戻す。GPU は使わない。**作者の Frame で 120 / 150 / 200% の書き込みと読み戻し、安全の戻しを確かめた。見た目はまだ確かめていない。**
- `contrib/test_install.sh`: 使い捨ての HOME と偽の `systemctl` で、0.1.x からの更新・再実行・`betterframectl`・`uninstall` を確かめる試験（配布物には入れない）。

### 変更

- パネルのタブを「シャープ / SteamVR 設定 / 更新」の 3 つにした。画像を 1200×888 → 1200×720 px にした（ダッシュボードでの高さは約 1.5 m → 1.2 m）。
- 「閉じる」（ダッシュボードのアイコン）で、`enabled = 0` の代わりに `hwSharpenPercent = 100` を書く。
- `install.sh` はレイヤーをビルドしない。SteamVR が動いていれば、ヘルパーとパネルを起動し直す（SteamVR は再起動しない）。更新タブで入れ替えても、SteamVR の再起動は要らない。
- **0.1.x から更新すると**、`install.sh` が古い部品を片付ける: レイヤー（lib、Vulkan のマニフェスト）、SteamVR の起動の drop-in と `vulkan.env`、起動失敗のガード。動いている SteamVR が古いレイヤーを読んだままの間は、`params.conf` に `enabled = 0` を書いて素通しにする（次の SteamVR 起動で外れる）。
- `setup.sh`: `meson` `ninja` `glslangValidator` と Vulkan ヘッダーの確認をやめ、`python3` とディスプレイのファイルに書けるかを確かめる。`--no-panel` と `--no-enable` は外した（パネルとヘルパーが本体になったため）。
- `betterframectl status` は、版・パネル・ヘルパーの状態を出す。
- 既定の `params.conf` は `hwSharpenPercent` `uiLanguage` `updateAutoCheck` だけ。

### 修正

- SteamVR の更新（Frame のビルド 1793747761 で確認）で、視線の補正の設定キーが `gazeDepReprojectEnable` → `gazeDepReprojectEnable2`、`gazeDepEyeToHeadEnable` → `gazeDepEyeToHeadEnable2` に変わり、旧名は SteamVR が読まなくなった。新名に追従した（パネル・`betterframectl gaze`・`uninstall`）。
- 奥行き側の新キーは一度も書かれていないと値も初期値も無く、読むとエラーになるため、パネルが「読めない」扱いにしていた。「未設定は OFF」として読む（通信の失敗は従来どおり「読めない」）。
- 旧名で `gaze-before.conf` に残してあった記録は、`uninstall` で無視する（SteamVR が読まないキーなので）。

### 削除

- Vulkan レイヤー（`layer/`）: 旧 XP シャープ（AMD CAS）、`sharpness`、中心の重み（`centerRadius` `edgeAmount`）、軽量化（`casCross` `casLuma` `cornerSkip`）、`streamOnly`、`showSplit`、`enabled`、デバンド、ディテール重視、グレイン、プリセット、負荷の計測（`stats`）。起動失敗のガード（`betterframe-xp-guard`）、旧名（frame-post-fx）からの移行。
- パネル: 画質・実験的タブ、右上の「有効」「左右比較」「PC の映像だけ」、負荷の欄、「SteamVR の再起動が必要」の帯、「参考: 作者の PC 側の SteamVR 設定」。
- `betterframectl`: `enable` `disable` `stats` `on` `off`（打つと、外したことを出す）。
- 0.1.2 のあと作業場で試していて、リリースしなかった機能も、入れずに外した: フレーム補間、ダッシュボードが開いている間のシャープの扱い（`dashboardMode`）、低いリフレッシュレートでの一時停止（`lowHzPause`）、旧 XP シャープのレガシー化（`legacySharpen`）、パススルーの間だけリフレッシュレートを下げる常駐（`cameraRefresh`）、床の自動確定（`floorConfirm`）、右手の HUD。
- 文書: `docs/STUTTER.md`（レイヤーのシャープと引っかかりの関係の説明）、効果の写真（`docs/images/fx-*.jpg`）、古いパネルの画像。

## 0.1.2 (2026-10-20)

実行するもの（レイヤー・パネル・インストーラ）は 0.1.1 と同じ。文書と見本だけの版。

### 文書

- 読者が辿れない「作者の作業記録」への参照と、その言い回しを消した。作者の Frame で測ったことは、そう書いて残した。
- 更新タブの見本を「いまの版 0.1.1 / 最新です」に直した。見本の版番号を `VERSION` から取るようにした（`panel/tools/panel_preview.py`）。画像 `panel-update-ja.png` を撮り直した。

## 0.1.1 (2026-10-20)

### 変更

- 画面を 144 Hz と 120 Hz 以外にしたときの注意を、「144 Hz と 120 Hz 以外」の文言にそろえた（確認したのは 72 Hz と 80 Hz）。
- パネル: 「144 Hz 推奨」の一文を、下の注意欄の 3 行目へ移した。上のスイッチの間隔を直し、「PC の映像だけ」の右端を右の注記の右端にそろえた。「SteamVR 設定」タブの文言を整理した。
- `contrib/install.sh`: レイヤーの `.so` は、中身が変わったときだけ入れ替える。パネルだけの入れ直しで、「SteamVR の再起動が必要」の帯が出てしまうのを防ぐ。

### 文書

- README: 効果の写真を冒頭に移した。「使い方」を小節に分けた。「おすすめの SteamVR 設定」と「用語」を足した。パネルの表示言語（日本語 / English）の説明を、実装に合わせた。
- 変更履歴（このファイル）を足した。英語版 README の言語の記述を直した。

## 0.1.0 (2026-10-20)

最初のリリース（試作）。作者の Frame 1 台でしか確認していない。ヘッドセット内での表示は未確認。

- Frame 側で掛けるシャープ（AMD CAS）の Vulkan レイヤー。
- ダッシュボードのパネル（画質 / 実験的 / SteamVR 設定 / 更新）。
- SteamVR の再起動が必要なときの表示。
- パネルからの更新（SHA-256 を確かめてから入れる）。

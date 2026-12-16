# 設定リファレンス: 変えるとどうなる「はず」か / 作者が確かめたこと

設定は `~/.config/betterframe-xp/params.conf`（`key = value`）。シャープのヘルパーが 0.25 秒ごとに読み直すので、SteamVR の再起動は要らない。パネル・`betterframectl` が書き換える。知らないキー（0.1.x の古いキーなど）は残っていても無視される。

視線の補正は `params.conf` ではなく、SteamVR 自体の設定（下の節）。

## この文書の読み方

| 書き方 | 中身 | 信用できる度合い |
|---|---|---|
| 「はず」 | コードの作りから言えること | **予想**。ヘッドセット内では確かめていない |
| 作者が確かめたこと | 作者（1 人、Frame 1 台）が実際に動かして、または測って確かめたこと | その環境でだけの話 |

## 設定の一覧（`params.conf`）

| キー | 範囲 / 既定 | 内容 |
|---|---|---|
| `hwSharpenPercent` | 100〜200 / 100 | Frame 標準シャープの強さ（%）。100 = Frame の最大で、このツールは何も書かない。パネルの「シャープ」タブ、`betterframectl sharpen set N` |
| `uiLanguage` | 0 / 1、既定 0 | パネルの表示言語。0 = 日本語、1 = English（パネル右上のボタン） |
| `updateAutoCheck` | 0 / 1、既定 1 | 1 = 更新タブが 1 時間に 1 回、GitHub の新しいリリースを確認する。0 = 「今すぐ確認」を押したときだけ |

## Frame 標準シャープを 100% より強くする

Frame 標準シャープは、SteamVR の設定画面の「ディスプレイのシャープネス」（設定キー `steamvr.hwSharpening`、0〜1）。SteamVR の Frame 用ドライバーが、値 × 100 の整数を、ディスプレイコントローラー（DPU）の debugfs の 2 つのファイルに書いて決まる。

```
/sys/kernel/debug/dri/<DPU>/debug/cac_sharpness_r
/sys/kernel/debug/dri/<DPU>/debug/cac_sharpness_g      （どちらも 8 ビットの数。同じ値を書く）
```

ドライバーは 100 を超えない（設定キーに 1.5 や 2.0 を書いても、100 に切り詰める）。そこで、常駐のヘルパー `betterframe-xp-sharpen`（`contrib/hw_sharpen.py`）が、同じ 2 つのファイルに 101〜200 を直接書く。

| 項目 | 内容 |
|---|---|
| 書く値 | 100〜200 の整数だけ。**201 以上は書かない**（8 ビットなので 256 以上は折り返す。ヘルパーと `betterframectl` の両方で止める） |
| 確かめ方 | 書いたら必ず読み戻す。違えば書き直し、状態に出す |
| 100 のとき | 何も書かない（SteamVR 側のスライダーがそのまま効く）。100 に戻すときは 100 を書いて、あとは SteamVR に任せる |
| ドライバーが書き直したとき | SteamVR の起動時と、SteamVR のスライダーを動かしたときに、ドライバーが書き直す。1 秒ごとの読み戻しで見つけて書き直す。60 秒に 5 回に達したら、30 秒だけ手を引く（取り合いにしない） |
| 自動で 100 に戻すとき | ヘルパーが止まる（SIGTERM、systemd の `ExecStopPost`）/ パネルが 10 秒より長く「動いている印」（`$XDG_RUNTIME_DIR/betterframe-xp/panel-alive`）を書かない / `dmesg` に起動後の新しい `dpu error` が出た（値を変えるまで 100 のまま止まる）/ パネルを閉じた（ダッシュボードの「閉じる」） |
| 落ちたとき | 100 を超えたまま残ったら、次の起動で `~/.config/betterframe-xp/hw-sharpen/state.json` を見て戻す |
| 状態 | `$XDG_RUNTIME_DIR/betterframe-xp/hw-sharpen`（1 秒ごと。パネルと `betterframectl sharpen` が読む）。記録は `~/.config/betterframe-xp/hw-sharpen/log.txt` |
| 起動 | systemd のユーザーユニット `betterframe-xp-sharpen.service`。SteamVR と一緒に起動・停止する（`PartOf` / `WantedBy` = `steamvr.service`） |
| 負荷 | GPU は使わない（ディスプレイのハードウェアの処理）。ヘルパーは小さなファイルを 0.25〜2 秒おきに読むだけ |

パネルに出る状態の 1 行:

| 表示 | 意味 |
|---|---|
| 100%（Frame の最大）。何も書いていない | `hwSharpenPercent = 100` |
| 反映済み: ドライバーの値を読み戻して N% を確認 | 書いて、読み戻した値が合っている |
| 反映待ち… | 値を変えた直後 |
| 書けなかった | ファイルに書けない（権限か、ドライバーの異常）。ログを見る |
| 読み戻しが違う | 書いた値と読んだ値が違う。書き直している |
| SteamVR（ドライバー）が値を何度も書き換えるので、あと N 秒は手を引く | 取り合いを避けている |
| ディスプレイの新しい異常（dpu error）を見つけたので、100% に戻して止めた | 値を変えると、もう一度試す |
| パネルが動いていない扱いで、100% に戻している | パネルの印が古い |
| ディスプレイドライバーのファイルが見つからない・読めない | Frame 以外か、権限 |
| ヘルパーが動いていません | SteamVR が動いていない、またはユニットが止まっている |

**作者が確かめたこと**（作者の Frame、SteamVR 起動中）:

- `betterframectl sharpen set` で 120 → 150 → 200 → `reset`。各段で、ドライバーの値を読み戻して一致（120 / 150 / 200 / 100）。`dmesg` の `dpu error` は増えなかった。
- 150 のときに別のプロセスから 40 を書いたら、1 秒以内に 150 に戻った。
- ヘルパーを止めた → 100 に戻った。パネルを止めた → 数秒で 100 に戻り、パネルを起動し直すと元の値に戻った。
- ヘッドセットを着けての短い試験（100 → 120 → 150 → 200 → 100）では、ドライバーの書き直しは 0 回、`dpu error` は増えなかった。

**確かめていないこと**:

- **見た目**（100% を超えて画質が良くなるか、白黒の縁取り・ざらつき・ちらつきが出ないか）。
- PC につながっている間（Steam Link）に、PC 側の操作で値が書き換えられるか。
- `dpu error` で止まる経路の実機での動作（単体テストだけ）。
- パネルの「閉じる」からの 100 戻し（実機の VR 操作が要る。コードのみ）。

## 視線の補正（SteamVR の設定。`params.conf` には書かない）

パネルの「SteamVR 設定」タブで、Frame のアイトラッキングの補正 2 つをオン/オフする。SteamVR 自体の設定を書き換えるのはこのタブだけ。

| スイッチ | SteamVR の設定 | 内容 | OFF にするとどうなるか（パネルの Tips） |
|---|---|---|---|
| 奥行きの補正 | `steamvr.gazeDepReprojectEnable2` | 「視線認識型の再投影」。フルレートが出ていないときのカクつきを減らす（Valve の説明） | 視界の端を見ながら頭を動かしたときのガクつきが減る。作者の環境で一番効いた変更で、デメリットは作者は感じていない |
| 目の位置の補正 | `steamvr.gazeDepEyeToHeadEnable2` | 「瞳孔位置補正」に当たると思われる（確定ではない）。眼球の回転に合わせて、映像を作るときの目の位置をずらす | 頭を動かしたときのガクつきが減る。奥行きと一緒に OFF にして安定した（単独の効果は切り分けていない）。OFF は Valve の既定値と同じ |

- どちらも Valve が SteamVR の設定画面から外した項目。裏の設定として今も効く。
- SteamVR のビルド 1793747761 以降、キー名は末尾に `2` が付いた形（旧名 `gazeDepReprojectEnable` / `gazeDepEyeToHeadEnable` は SteamVR が読まなくなった）。このツールは新名だけを読み書きする。
- 作者の環境では、**オンのままだと視界の端を見ながら頭を動かしたときに揺れ、オフにしたら体感が良くなった**。ただし 1 人・1 台の体感で、他の環境で同じとは限らない。揺れを感じたときに比べるための切り替え。
- 保存先: Frame の `~/.config/openvr/config/steamvr.vrsettings`（`steamvr` セクション）。パネルは、スイッチを押したときだけ `IVRSettings::SetBool` で書く（`vrcmd --set-settings-bool` と同じ）。押さなければ何も書かない。
- 奥行き側のキーは初期値が無く、一度も書かれていないと読むとエラーになる。それは「未設定 = OFF」として扱う（通信の失敗は「読めない」のまま）。
- 初期値と同じ値になると、SteamVR がユーザー設定ファイルからキーを消すことがある。ファイルに無いのは異常ではない。パネルは SteamVR に聞いた値を出す。
- すぐ効くかは未確定。効かなければ SteamVR を再起動する。パネルは再起動しない。
- **最初の値の記録**: 最初に切り替える直前の値を、`~/.config/betterframe-xp/gaze-before.conf`（`key = 1/0`）に一度だけ残す（パネルも `betterframectl gaze` も同じファイル）。2 回目以降は上書きしない。残せなかったときは SteamVR の設定を書かない。
- 戻し方: `betterframectl uninstall`（記録した値に戻してから削除）。個別には、パネルで押し直す、`betterframectl gaze reproj on`、または `vrcmd --set-settings-bool steamvr.gazeDepReprojectEnable2 1`（値は 1 / 0。`true` は 0 と読まれる）。
- SteamVR につながっていないときは「読めません」と出てスイッチは効かない。値は 3 秒おきと、パネルが見え始めたときに読み直す（外から変えられても追いつく）。

## パネルのタブ

| タブ | 中身 |
|---|---|
| シャープ | Frame 標準シャープのスライダー（100〜200%）、「100% に戻す」、ヘルパーの状態、自動で 100% に戻る条件 |
| SteamVR 設定 | 視線の補正 2 つのスイッチと、それぞれの Tips。**SteamVR 自体の設定を書き換えるのはこのタブだけ** |
| 更新 | いまの版 / 最新の版、「今すぐ確認」「この版に更新する」、1 時間ごとの自動確認のスイッチ（`updateAutoCheck`）。仕組みは [GUIDE の更新の節](GUIDE.md#更新パネルから) |

- パネルの大きさ: 画像 1200×720 px を、ダッシュボードで幅 2.0 m に出す。

## 0.2.0 で外した設定

0.1.x の `params.conf` にあった次のキーは、0.2.0 では何も読まない（ファイルに残っていてもよい）: `enabled`、`sharpenAmount`、`sharpness`、`legacySharpen`、`legacySharpenAmount`、`centerRadius`、`edgeAmount`、`casCross`、`casLuma`、`cornerSkip`、`streamOnly`、`showSplit`、`deband*`、`detailBoost`、`grain*`。作業場だけにあった未リリースのキー（`dashboardMode`、`lowHzPause`、`framegen*`、`cameraRefresh*`、`floorConfirm` など）も同じ。0.1.x から更新したときだけ、動いている古いレイヤーを素通しにするため、`install.sh` が `enabled = 0` を書く。

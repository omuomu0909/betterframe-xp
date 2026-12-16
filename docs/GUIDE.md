# betterframe-xp 詳しいガイド

> 短い説明は [../README.md](../README.md)。このファイルは、置き場所・元に戻し方・既知の問題までを全部書いた版。

Steam Frame（SteamOS / aarch64）の SteamVR ダッシュボードに出るパネルと、小さな常駐のヘルパー。できることは 2 つ。

1. Frame 標準シャープ（ディスプレイのハードウェアのシャープ）を 100% より強くする（200% まで）。
2. SteamVR の視線の補正 2 つ（奥行き / 目の位置）をオン/オフする。

> 状態: 試作。作者の Frame 1 台で動作確認。100% を超えたときの見た目は未確認。他の環境での動作は未確認。

## できること / できないこと

| できる | できない |
|---|---|
| Frame 標準シャープを 101〜200% にする（パネルのスライダー、`betterframectl sharpen set`） | 200% を超える値（書かない） |
| 値をドライバーから読み戻して、合っているかを表示する。SteamVR に書き換えられたら直す | 見た目が良くなることを保証する（未確認） |
| パネルを閉じた・止まった、ヘルパーが止まった、ディスプレイの異常、のときに 100% に戻す | 100% より下の調整（SteamVR の設定画面でやる） |
| Frame のアイトラッキングの補正（奥行き / 目の位置）をオン/オフする（SteamVR の設定） | 補正の効果を保証する（作者の環境ではオフのほうが揺れが減った。1 人・1 台の体感） |
| パネルから GitHub の新しいリリースに入れ替える | PC 側の設定を変える（PC には何も入れない） |

## 必要なもの

- Steam Frame（SteamOS、aarch64）。ルートファイルシステムは変更しない（`~/.local` と `~/.config` だけ）。root 不要。
- Frame 上でビルドする: `cmake` `gcc` `g++` `pkg-config` と、`cairo` `freetype2` `vulkan` の開発用ファイル。SteamVR 同梱の OpenVR（`/opt/steamvr/bin/linuxarm64/libopenvr_api.so`）。ヘルパーに `python3`（標準ライブラリだけ）。作者の Frame（SteamOS 0.5.6 と 0.5.12）では、これらは最初から入っていた。
- パネルの文字に CJK フォント（`/usr/share/fonts/noto-cjk/`）。
- ヘルパーがディスプレイのファイル（`/sys/kernel/debug/dri/*/debug/cac_sharpness_r` / `_g`）を書けること。Frame の SteamOS では、ユーザー `steamos` がファイルのグループ `perf` に入っているので書ける。`setup.sh --check` が確かめる（書けなくても入れられるが、100% 超は効かない。視線の補正は使える）。
- ビルド済みバイナリの配布はまだ無い（ビルドは Frame 上で 1 分ほど）。

## インストール

```sh
git clone https://github.com/omuomu0909/betterframe-xp.git && cd betterframe-xp
sh contrib/setup.sh                  # 確認 → ビルド → 導入
~/.local/bin/betterframectl status   # 版、パネル、ヘルパーの状態
```

`setup.sh` がやること:

1. **確認**: ユーザー（root でない）、CPU（aarch64）、SteamOS、ビルド道具と `python3`、パネルに要るもの（cairo / freetype2 / vulkan / OpenVR / CJK フォント）、ディスプレイのファイルに書けるか、空き容量。足りないものは読める文で出し、**何も変えずに止まる**。
2. **ビルドと導入**: `contrib/install.sh` を呼ぶ。パネルのビルドが終わってから `~/.local` に置くので、ビルドが失敗しても、入っている版は置き換わらない。0.1.x が入っていれば、古い部品を片付ける（[README の「0.1.x から更新したとき」](../README.md#01x-から更新したとき)）。
3. **有効化**: パネルとヘルパーの systemd ユーザーユニットを有効にする（SteamVR と一緒に起動）。SteamVR が動いていれば、パネルとヘルパーをすぐ起動し直す。
4. **やらないこと**: SteamVR の再起動、`sudo`、ルート FS への書き込み、PC 側の設定変更、SteamVR の設定の書き換え（視線の補正は、パネルのスイッチを押したときだけ）。

| オプション | 内容 |
|---|---|
| `--check` | 確認だけ。何も変えない・ビルドしない |

何度実行してもよい（更新になる）。`setup.sh` を使わずに `sh contrib/install.sh` でも同じ。

## 使い方

- パネル: ダッシュボードの「BetterFrame XP」。タブは「シャープ / SteamVR 設定 / 更新」。右上で表示言語（日本語 / English）。
- コマンド:

```sh
betterframectl status                # 版、パネル、ヘルパーの状態
betterframectl sharpen               # Frame 標準シャープ: 希望の値、ヘルパーの状態、ドライバーの値
betterframectl sharpen set 150       # 150%（100〜200）。反映を最大 3 秒待って、読み戻した値を出す
betterframectl sharpen reset         # 100% に戻す
betterframectl gaze                  # 視線の補正の今の値（SteamVR が動いているとき）
betterframectl gaze reproj off       # 奥行きの補正をオフ（on でオン）
betterframectl gaze eye off          # 目の位置の補正をオフ（on でオン）
betterframectl panel-off / panel-on  # パネルを出さない / 出す
betterframectl set KEY VALUE         # params.conf の 1 行を書く（uiLanguage など）
```

各設定の意味と、確かめたこと / 確かめていないことは [SETTINGS.md](SETTINGS.md)。

0.1.x にあったコマンド（`enable` `disable` `stats` `on` `off` `legacy` `camera-refresh`）は 0.2.0 で外した。打つと、外したことを出して終わる。

## 更新（パネルから）

「更新」タブは、いま入っている版（`~/.local/share/betterframe-xp/VERSION`）と、GitHub の最新リリースを比べる。

1. 「今すぐ確認」（または 1 時間ごとの自動確認）で `https://api.github.com/repos/<owner>/<repo>/releases/latest` を 1 回読む。タグは `v0.2.0` か `0.2.0` の形だけ受け付ける。
2. 新しい版があれば、「この版に更新する」を押す。`contrib/betterframe-xp-update start` が、systemd のユーザー用の一時ユニット `betterframe-xp-update.service`（`Nice=19`）で動き出す。パネルを閉じても続く。
3. リリースの `betterframe-xp-<版>.tar.gz` と `SHA256SUMS` を `github.com` からダウンロードし、**ハッシュが合うときだけ**展開する（絶対パスや `..` を含むアーカイブは断る）。展開した中の `contrib/install.sh` を実行する（手でやる更新と同じ手順）。
4. `install.sh` は、SteamVR が動いていれば、ヘルパーとパネルを起動し直す。パネルは一度消えて、新しい版で出直す。**SteamVR は再起動しない。**

リリースを作る側は `sh scripts/package.sh <版>` で、この 2 ファイルを `dist/` に作る（`git archive` なのでコミット済みの内容が入る）。

- 経過と失敗の理由は `~/.cache/betterframe-xp/update.log` と `update-state.json`。
- 確認できなかったとき（ネットワーク / 見つからない / 回数制限）や、失敗したときは、理由をタブに出す。入れ替えに失敗しても、すでに入っている版は置き換わらない。
- 確認できるのは**公開リポジトリのリリースだけ**（トークンは扱わない）。
- 確認先のリポジトリ（`omuomu0909/betterframe-xp`）は、`BETTERFRAME_XP_REPO` で変えられる（フォークや試験用）。
- 仕組みを参考にしたのは frameeyeosc の更新機能。コードは使っていない。

## どこに何があるか

### Frame 側（SteamOS、root なし）

| 置き場所 | 中身 | 誰が使う |
|---|---|---|
| `~/.local/bin/betterframe-xp-panel` と `~/.config/systemd/user/betterframe-xp-panel.service` | ダッシュボードのパネル（既定で有効。外すのは `panel-off`） | SteamVR（OpenVR オーバーレイ） |
| `~/.local/libexec/betterframe-xp-sharpen.py` と `~/.config/systemd/user/betterframe-xp-sharpen.service` | Frame 標準シャープを 100% より上に保つヘルパー | systemd（SteamVR と一緒に起動） |
| `~/.local/libexec/betterframe-xp-update` | パネルの「更新」タブが呼ぶ更新コマンド（確認 / 入れ替え） | パネル、systemd（一時ユニット） |
| `~/.local/bin/betterframectl` | 操作用コマンド | 手で実行 |
| `~/.config/betterframe-xp/params.conf` | 設定値 | パネル、ヘルパー、`betterframectl` |
| `~/.config/betterframe-xp/gaze-before.conf` | 視線の補正を最初に切り替える前の値（`uninstall` で戻す） | パネル、`betterframectl` |
| `~/.config/betterframe-xp/hw-sharpen/` | ヘルパーの `state.json`（落ちたとき 100 に戻すため）と記録 `log.txt` | ヘルパー |
| `~/.local/share/betterframe-xp/VERSION` | 入っている版 | 更新コマンド、パネル |
| `~/.cache/betterframe-xp/` | 更新の状態（`update-state.json`）、ログ（`update.log`）、作業用の展開先 | 更新コマンド |
| `~/.local/share/applications/betterframe-xp-panel.desktop` とアイコン | ダッシュボードの「＋」の一覧の項目 | Steam |
| `~/.config/openvr/config/steamvr.vrsettings` | SteamVR の設定。視線の補正の 2 キーだけを書く（押したときのみ） | SteamVR |
| `/sys/kernel/debug/dri/*/debug/cac_sharpness_r` / `_g` | ディスプレイのシャープの値。ヘルパーが 101〜200 を書く（100 のときは書かない） | ディスプレイドライバー |
| `$XDG_RUNTIME_DIR/betterframe-xp/`（tmpfs） | `hw-sharpen`（ヘルパーの状態）、`panel-alive`（パネルが動いている印） | パネル、ヘルパー、`betterframectl` |
| `$XDG_RUNTIME_DIR/betterframe-xp-panel.lock` | パネルの二重起動を防ぐロック | パネル |

- ルートのファイルシステムには何も入れない。`sudo` は使わない。

### PC 側

PC 側には、このツールの何も入れない。PC 側の設定も書き換えない。

## 元に戻す

```sh
betterframectl sharpen reset   # Frame 標準シャープを 100% に（すぐ）
betterframectl panel-off       # パネルをすぐ止め、次の SteamVR 起動からも出さない
                               # （今だけ消すなら、ダッシュボードのアイコンの「閉じる」。シャープは 100% に戻る）
betterframectl uninstall       # 完全削除（視線の補正も元の値に戻す。SteamVR が動いているときに実行）
```

`uninstall` は、**視線の補正を最初に切り替える前の値**（`gaze-before.conf`）に SteamVR の設定を戻してから、ヘルパーを止め（止まるときに 100% に戻す）、このツールが入れたものを全部消す。視線の補正を一度も切り替えていなければ、SteamVR の設定には触らない。SteamVR が動いていないと戻せないので、そのときは止まって知らせる（戻さずに消すなら `betterframectl uninstall --skip-gaze`）。0.1.x の古い部品が残っていれば、それも消す。

ヘルパーだけを止めるなら `systemctl --user disable --now betterframe-xp-sharpen`（止まるときに 100% に戻す）。

### 視線の補正を `betterframectl` を使わずに切り替える

SteamVR 付属の `vrcmd` で同じことができる（値は `true` / `false` ではなく `1` / `0`）:

```sh
/opt/steamvr/bin/linuxarm64/vrcmd --settings-bool steamvr.gazeDepReprojectEnable2          # 読む
/opt/steamvr/bin/linuxarm64/vrcmd --set-settings-bool steamvr.gazeDepReprojectEnable2 0    # 書く（0 = オフ、1 = オン）
/opt/steamvr/bin/linuxarm64/vrcmd --set-settings-bool steamvr.gazeDepEyeToHeadEnable2 0
```

この方法では `gaze-before.conf` に最初の値が残らないので、`uninstall` は戻さない。効かないときは SteamVR を再起動する（このツールはしない）。

## 既知の問題と注意

- **100% を超えたときの見た目は未確認。** 白黒の縁取り・ざらつき・ちらつきが出たら「100% に戻す」。
- **ディスプレイのファイルの権限は OS 次第。** OS の更新で `steamos` が書けなくなると、パネルに「書けなかった」と出る（視線の補正は使える）。
- **PC につながっている間**に、PC 側の操作で Frame のディスプレイの値が書き換えられるかは未確認。書き換えられても、ヘルパーが 1 秒以内に読み戻して直す（取り合いが続けば 30 秒手を引く）。
- 視線の補正がすぐ効くかは未確定。効かなければ SteamVR を再起動する。
- 0.1.x から更新した直後は、動いている SteamVR が古いレイヤーを読み込んだまま（効果は止めてある）。次の SteamVR 起動で外れる。
- OS / SteamVR の更新で動かなくなる可能性がある（設定キーの名前やドライバーのファイルが変わるなど）。

## 構成

| パス | 内容 |
|---|---|
| `panel/` | ダッシュボードのパネル（C++、cmake、OpenVR オーバーレイ）。`tools/panel_preview.py` はブラウザで文言と配置を見る道具 |
| `contrib/` | `setup.sh`、`install.sh`、`betterframectl`、ヘルパー `hw_sharpen.py`、更新コマンド、既定の `params.conf`、systemd ユニット |
| `docs/` | ガイド（このファイル）、設定リファレンス、技術説明 |

## ライセンス

このリポジトリ自体は MIT License（[LICENSE](../LICENSE)、Copyright (c) 2026 omuomu0909）。

パネルの一部は FrameColor（MIT）、OpenVR ヘッダは BSD-3-Clause。元のコードはそれぞれのライセンスのまま。全文と出どころは [THIRD_PARTY.md](../THIRD_PARTY.md)。

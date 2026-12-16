# BetterFrame XP

English: [README.en.md](README.en.md)

Steam Frame で、次の 2 つをするための小さな道具。SteamVR のダッシュボードにパネルが出る。

1. **Frame 標準シャープを 100% より強くする**（200% まで）。SteamVR の設定画面の「ディスプレイのシャープネス」は 100% が上限。パネルのスライダーで、その場で変わる。ディスプレイのハードウェアの処理なので、GPU は使わない。
2. **視線の補正 2 つをオン/オフする**（奥行きの補正 / 目の位置の補正）。Valve が設定画面から外した、SteamVR の裏の設定。

> **状態: 試作。** 作者の Frame 1 台でしか確認していない。**100% を超えたときの見た目は、まだ確かめていない。** 入れても戻せる作りにしてあるが、動作の保証はない。

> **0.2.0 で大きく簡素化した。** 0.1.x にあった Vulkan レイヤー（旧 XP シャープ = CAS、デバンド、グレインなど）は外した。0.1.x から更新すると、`install.sh` が古い部品を片付ける（[下の「0.1.x から更新したとき」](#01x-から更新したとき)）。

## パネル

| シャープ | SteamVR 設定 | 更新 |
|---|---|---|
| ![シャープタブ](docs/images/panel-sharpen-ja.png) | ![SteamVR 設定タブ](docs/images/panel-steamvr-ja.png) | ![更新タブ](docs/images/panel-update-ja.png) |

画像は、パネルのプログラムに SteamVR なしで描かせたもの（`betterframe-xp-panel --render-png`）。シャープタブは 150% で反映済みの見本、SteamVR 設定タブのスイッチの状態も見本。

## インストール（Frame 上で 1 コマンド）

```sh
git clone https://github.com/omuomu0909/betterframe-xp.git && cd betterframe-xp
sh contrib/setup.sh
```

確認 → ビルド（1 分ほど）→ 導入まで進む。足りないものがあれば、何も変えずに理由を出して止まる。まず確認だけなら `sh contrib/setup.sh --check`。

**SteamVR は再起動しない。** SteamVR が動いていれば、パネルとシャープのヘルパーがすぐ起動する。動いていなければ、次に SteamVR を起動したときに出る。ダッシュボードの「BetterFrame XP」を開く。

必要なもの: Steam Frame（SteamOS、aarch64）。root 不要。ビルド道具（`cmake` `g++` など）と `python3` は SteamOS 0.5.6 に最初から入っていた。パネルの文字に日本語フォント `noto-cjk` を使う。パネルは日本語が既定で、右上の「日本語 / English」で切り替えられる。

## 使い方

### Frame 標準シャープを 100% より強くする（シャープタブ）

- スライダーで 100〜200%（5% 刻み）。パネルが値を保存し（ドラッグ中も 0.15 秒おき）、ヘルパーが 0.25 秒以内に反映する。「100% に戻す」で戻る。
- 下の 1 行に、いまの状態が出る（「反映済み: ドライバーの値を読み戻して 150% を確認」など）。書けなかった・SteamVR に書き換えられた、なども出る。
- 100% より下にしたいときは、SteamVR の設定画面の「ディスプレイのシャープネス」を使う（このスライダーは 100% のまま）。100% のあいだ、このツールは何も書かない。

仕組み: SteamVR の Frame 用ドライバーは、設定の値 × 100 を、ディスプレイコントローラーのファイル（debugfs の `cac_sharpness_r` と `cac_sharpness_g`）に書く。ドライバーは 100 を超えない。常駐のヘルパー（`betterframe-xp-sharpen`）が、同じ 2 つのファイルに 101〜200 を書き、必ず読み戻して確かめる。201 以上は書かない。

**自動で 100% に戻るとき**: パネルを閉じた・止まった（10 秒より長く動いた印が無い）/ ヘルパーが止まった / ディスプレイに新しい異常（`dmesg` の `dpu error`）が出た。SteamVR の起動時や、SteamVR のスライダーを動かしたときにドライバーが値を書き直すが、ヘルパーが読み戻して 1 秒以内に直す（何度も取り合いになるときは、30 秒だけ手を引く）。

コマンドでも同じことができる。

```sh
betterframectl sharpen set 150   # 150%（100〜200 だけ受け付ける）
betterframectl sharpen reset     # 100% に戻す
betterframectl sharpen           # いまの値・ヘルパーの状態・ドライバーが持っている値
```

詳しくは [設定リファレンス](docs/SETTINGS.md#frame-標準シャープを-100-より強くする)。

### 視線の補正をオン/オフする（SteamVR 設定タブ）

| スイッチ | SteamVR の設定 | 作者の体感（1 人・1 台） |
|---|---|---|
| 奥行きの補正（視線認識型の再投影） | `steamvr.gazeDepReprojectEnable2` | OFF にすると、視界の端を見ながら頭を動かしたときのガクつきが減った。一番効いた変更 |
| 目の位置の補正（瞳孔位置補正と思われる） | `steamvr.gazeDepEyeToHeadEnable2` | 奥行きと一緒に OFF にして安定した（単独の効果は未確認）。OFF は Valve の既定値と同じ |

- このタブのスイッチだけが、SteamVR 自体の設定を書き換える。押したときだけ書く。
- 最初に切り替える前の値を `~/.config/betterframe-xp/gaze-before.conf` に一度だけ残す。`betterframectl uninstall` がその値に戻す。
- 効かなければ SteamVR を再起動する（このツールは再起動しない）。
- コマンド: `betterframectl gaze`（今の値）、`betterframectl gaze reproj off`、`betterframectl gaze eye off`（`on` でオン）。

### パネルを閉じる・もう一度出す

- ダッシュボード下のアイコンバーで BetterFrame XP のアイコンにカーソルを合わせ、「閉じる」を押すと、パネルが終わり、**Frame 標準シャープは 100% に戻る**（操作する画面が無いまま強くなりっぱなしになるのを防ぐため）。視線の補正は変わらない。
- また出すには、ダッシュボードの「＋」の一覧から「BetterFrame XP」を選ぶ。次の SteamVR 起動でも出る。ずっと出したくなければ `betterframectl panel-off`。

### 更新

「更新」タブで GitHub の最新リリースを確認し、新しければ「この版に更新する」で入れ替えられる。ダウンロードしたファイルは SHA-256 を確かめてから入れる。入れ替えは別のプロセスで動き、パネルを閉じても続く。終わると、パネルとヘルパーだけが起動し直す（SteamVR は再起動しない）。1 時間ごとの自動確認は同じタブで切れる。手動で更新するなら `git pull` して `sh contrib/setup.sh`。

## おすすめの SteamVR 設定

作者の Frame 1 台で試して、よかった設定（1 人・1 台の体感。合うかは人による）。

| 設定 | おすすめ | どこで | 理由 |
|---|---|---|---|
| 高度なスーパーサンプリング | オフ | PC の SteamVR | オフのほうがはっきりして、軽かった（作者の体感） |
| 解像度 | 200〜300%（作者は 250%） | PC の SteamVR | GPU に余裕があれば、高いほうが圧縮でぼやっとする感覚が減る（作者の体感） |
| 奥行きの補正（視線認識型の再投影） | OFF | Frame のパネルの「SteamVR 設定」タブ | 作者の環境で、揺れを減らすのに一番効いた |
| 目の位置の補正 | OFF | 同上 | 奥行きと一緒に OFF にして安定した（単独の効果は未確認） |

## 戻す

```sh
betterframectl sharpen reset   # Frame 標準シャープを 100% に戻す（すぐ）
betterframectl panel-off       # パネルを止め、次の SteamVR 起動からも出さない
betterframectl uninstall       # 全部消す（視線の補正も最初の値に戻す。SteamVR を起動した状態で）
```

## 0.1.x から更新したとき

0.2.0 の `install.sh`（パネルの更新タブ・`setup.sh` も同じ）は、0.1.x が入れた次のものを片付ける。このツールが入れたファイルだけを消す。

- Vulkan レイヤー（`~/.local/share/betterframe-xp/lib/`、`~/.local/share/vulkan/implicit_layer.d/betterframe-xp.json`）、SteamVR の起動設定の drop-in（`steamvr.service.d/91-betterframe-xp.conf`）、`vulkan.env`、起動失敗のガード。
- パススルーの間だけリフレッシュレートを下げる常駐（未リリースの試作。止めるときに元のレートに戻す）。

動いている SteamVR は、古いレイヤーを再起動まで読み込んだままにする。そのあいだ効果が掛かったままにならないよう、`params.conf` の `enabled = 0`（素通し）を書く。SteamVR を次に起動すると、レイヤーは読み込まれない。古い版に戻したいときは、リリースの `v0.1.2` を入れ直す。

## 知っておくこと

- **100% を超えたときの見た目は、まだ確かめていない。** 白黒の縁取り・ざらつき・ちらつきが出たら、「100% に戻す」を押す。作者の Frame では、120 / 150 / 200% を書いて読み戻せ、ディスプレイの異常（`dpu error`）は増えなかった。
- ヘルパーがディスプレイのファイルを書けるのは、Frame の SteamOS で、ユーザー `steamos` がそのファイルのグループ（`perf`）に入っているから。OS の更新で変わる可能性がある（`setup.sh --check` が書けるかを確かめる）。
- PC につながっている間（Steam Link）に、PC 側の操作で値が書き換えられるかは確かめていない。書き換えられても、ヘルパーが読み戻して直す。
- 視線の補正の効果は、作者 1 人・1 台の体感。合わない人もいる。
- OS / SteamVR の更新で動かなくなる可能性がある。

## 用語

| 言葉 | 意味 |
|---|---|
| Frame 標準シャープ | SteamVR の設定画面の「ディスプレイのシャープネス」（`steamvr.hwSharpening`）。ディスプレイコントローラーのハードウェアで掛かる |
| ヘルパー | 常駐のプログラム `betterframe-xp-sharpen`。SteamVR と一緒に起動し、100% を超える値を書いて保つ |
| debugfs | Linux のカーネルの調整用のファイル（`/sys/kernel/debug/`）。ここでは、ディスプレイの 2 つの値 |
| 視線の補正 | Frame のアイトラッキングを使った SteamVR の補正（奥行き / 目の位置）。SteamVR の設定 |
| `params.conf` | 設定ファイル。パネルや `betterframectl` が書き換える（`~/.config/betterframe-xp/`） |

## 読み物

| 文書 | 内容 |
|---|---|
| [docs/GUIDE.md](docs/GUIDE.md) | 詳しいガイド。置き場所の一覧、元に戻し方、既知の問題 |
| [docs/SETTINGS.md](docs/SETTINGS.md) | 設定の一覧と、確認できていること / できていないこと |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | 実装の説明（パネル、ヘルパー、更新） |
| [CHANGELOG.md](CHANGELOG.md) | 版ごとの変更 |
| [THIRD_PARTY.md](THIRD_PARTY.md) | 元にしたコードとライセンス |

## ライセンス

MIT License（[LICENSE](LICENSE)）。Copyright (c) 2026 omuomu0909。

元にしたコードは別のライセンスで、それぞれの表示は [THIRD_PARTY.md](THIRD_PARTY.md) と各ディレクトリの `LICENSE` にある（パネルの一部は MIT、OpenVR ヘッダは BSD-3-Clause）。

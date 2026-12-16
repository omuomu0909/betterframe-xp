// betterframe-xp-panel: SteamVR ダッシュボードのパネル。
// Frame 標準シャープの強さ（params.conf の hwSharpenPercent。ヘルパー betterframe-xp-sharpen が反映する）と、
// SteamVR の視線の補正 2 つ（SteamVR の設定）を切り替える。更新タブで GitHub の最新リリースに入れ替える。
#include "draw.h"
#include "params.h"
#include "update_check.h"
#include "vr_overlay.h"

#include <signal.h>
#include <sys/file.h>
#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr int kWidth = 1200;
constexpr int kHeight = 720;
constexpr int kThumb = 256;
constexpr const char* kFont = "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc";
constexpr const char* kBold = "/usr/share/fonts/noto-cjk/NotoSansCJK-Bold.ttc";

constexpr Color kBg{0.10, 0.11, 0.13};
constexpr Color kCard{0.16, 0.17, 0.20};
constexpr Color kText{0.93, 0.94, 0.96};
constexpr Color kSub{0.66, 0.69, 0.74};
constexpr Color kAccent{0.35, 0.65, 1.00};
constexpr Color kTrack{0.30, 0.32, 0.36};
constexpr Color kWarn{1.00, 0.70, 0.30};

volatile sig_atomic_t gStop = 0;
void stopHandler(int) { gStop = 1; }

/**
 * パネルのタブ（左から）。シャープ = Frame 標準シャープの強さ（100〜200%）、
 * SteamVR 設定 = 視線の補正 2 つ（Frame の SteamVR の設定を書き換えるのはこのタブだけ）、
 * 更新 = GitHub の最新リリースを確認して、ここから入れ替える。
 */
enum class Tab { Sharpen, SteamVr, Update };
constexpr const char* kTabNames[] = {"シャープ", "SteamVR 設定", "更新"};
constexpr const char* kTabNamesEn[] = {"Sharpen", "SteamVR", "Update"};
constexpr int kTabCount = 3;

enum class HitKind { Tab, Slider, GazeReproject, GazeEyeToHead, Language, UpdateCheck, UpdateInstall, UpdateAuto, HwReset };
struct Hit {
    HitKind kind;
    int arg;
    double x, y, w, h;
};

/** SteamVR の視線の補正（params.conf ではなく SteamVR の設定。IVRSettings で読み書きする）。 */
struct Gaze {
    bool known = false;      ///< SteamVR から読めた
    bool reproject = false;  ///< 奥行きの補正（steamvr.gazeDepReprojectEnable2）
    bool eyeToHead = false;  ///< 目の位置の補正（steamvr.gazeDepEyeToHeadEnable2）
    bool failed = false;     ///< 直近の書き込みに失敗した
};

struct UiState {
    std::map<std::string, double> values;  ///< uiLanguage も含む（0 = 日本語、1 = English）
    Tab tab = Tab::Sharpen;
    int activeSlider = -1;
    bool dirty = false;  ///< 未保存の変更あり
    Gaze gaze;
    HwSharpenStatus hw;  ///< Frame 標準シャープを 100% 超に保つヘルパーの状態（シャープタブに出す）
    int gazeRequest = 0;  ///< 1 = 奥行きを反転、2 = 目の位置を反転（メインループが SteamVR に書く）
    UpdateInfo update;    ///< 更新タブの内容（メインループが Updater から写す）
    int updateRequest = 0;  ///< 1 = 今すぐ確認、2 = 新しい版を入れる（メインループが Updater に渡す）
};

double value(const UiState& ui, const char* key, double def) {
    const auto it = ui.values.find(key);
    return it == ui.values.end() ? def : it->second;
}

/** Frame 標準シャープの、パネルで選んだ強さ（100〜200 の整数）。 */
int hwWanted(const UiState& ui) {
    return std::clamp(static_cast<int>(std::lround(value(ui, "hwSharpenPercent", 100))), 100, 200);
}

/** 表示言語。drawUi が uiLanguage から毎回決める。 */
bool gEnglish = false;
/** 今の表示言語の文字列を返す（日本語 = ja、English = en）。 */
const char* tr(const char* ja, const char* en) { return gEnglish ? en : ja; }

// ---- 描画 ----

constexpr double kSliderX = 330, kSliderW = 560, kRowsTop = 196;
constexpr double kTabY = 108, kTabH = 40;

void toggle(const Pen& pen, double x, double y, const char* label, bool on, std::vector<Hit>& hits, HitKind kind) {
    pen.roundedRect(x, y, 64, 34, 17);
    pen.color(on ? kAccent : kTrack);
    cairo_fill(pen.cr);
    cairo_arc(pen.cr, on ? x + 47 : x + 17, y + 17, 13, 0, 2 * M_PI);
    pen.color(kText);
    cairo_fill(pen.cr);
    pen.text(x + 78, y + 26, label, 22, kText);
    hits.push_back({kind, 0, x, y - 6, 78 + pen.measure(label, 22), 46});
}

void drawTabs(const Pen& pen, const UiState& ui, std::vector<Hit>& hits) {
    double x = 40;
    constexpr double pad = 40;
    for (int i = 0; i < kTabCount; ++i) {
        const bool on = static_cast<int>(ui.tab) == i;
        const char* name = tr(kTabNames[i], kTabNamesEn[i]);
        const double w = pen.measure(name, 22) + pad;
        pen.roundedRect(x, kTabY, w, kTabH, 12);
        pen.color(on ? kAccent : kCard);
        cairo_fill(pen.cr);
        pen.text(x + pad / 2, kTabY + 28, name, 22, on ? kBg : kText);
        hits.push_back({HitKind::Tab, i, x, kTabY, w, kTabH});
        // 新しい版があるのに、更新タブを開いていないとき: タブの角に点を出す
        if (i == static_cast<int>(Tab::Update) && !on && ui.update.available && ui.update.install != "running") {
            cairo_arc(pen.cr, x + w - 8, kTabY + 8, 7, 0, 2 * M_PI);
            pen.color(kWarn);
            cairo_fill(pen.cr);
        }
        x += w + 8;
    }
}

/** 表示言語の切り替え（右上。日本語 / English）。押すと params.conf の uiLanguage が 0 か 1 になる。 */
void drawLanguage(const Pen& pen, const UiState& ui, std::vector<Hit>& hits) {
    constexpr const char* kNames[2] = {"日本語", "English"};
    constexpr double kSize = 19, kY = 4, kH = 28;
    const int current = value(ui, "uiLanguage", 0) >= 0.5 ? 1 : 0;
    const double widths[2] = {pen.measure(kNames[0], kSize) + 36, pen.measure(kNames[1], kSize) + 36};
    double x = kWidth - 40 - widths[0] - widths[1];
    for (int i = 0; i < 2; ++i) {
        const bool on = current == i;
        pen.roundedRect(x, kY, widths[i], kH, 10);
        pen.color(on ? kAccent : kCard);
        cairo_fill(pen.cr);
        pen.text(x + 18, kY + 20, kNames[i], kSize, on ? kBg : kText);
        hits.push_back({HitKind::Language, i, x, kY, widths[i], kH});
        x += widths[i];
    }
}

/** 項目の key から paramSpecs() の添字を引く（無ければ -1）。 */
int specIndex(const char* key) {
    const auto& specs = paramSpecs();
    for (size_t i = 0; i < specs.size(); ++i)
        if (std::strcmp(specs[i].key, key) == 0) return static_cast<int>(i);
    return -1;
}

/** 段落の見出し（y は文字の基準線）と、その下の区切り線。note があれば見出しの右に小さく添える。 */
void heading(const Pen& pen, double y, const char* text, const char* note = nullptr) {
    pen.text(40, y, text, 22, kAccent, true);
    if (note) pen.text(40 + pen.measure(text, 22, true) + 24, y, note, 17, kSub);
    cairo_rectangle(pen.cr, 40, y + 10, kWidth - 80, 1);
    pen.color(kTrack);
    cairo_fill(pen.cr);
}

/** 1 本のスライダー。y はつまみの中心、indent はラベルと説明の x。 */
void drawSliderAt(const Pen& pen, const UiState& ui, size_t i, double y, double indent, std::vector<Hit>& hits) {
    const ParamSpec& s = paramSpecs()[i];
    const double v = value(ui, s.key, s.def > -1e29 ? s.def : s.min);
    const double t = std::clamp((v - s.min) / (s.max - s.min), 0.0, 1.0);
    pen.text(indent, y + 8, tr(s.label, s.labelEn), 22, kText);
    pen.text(indent, y + 36, tr(s.desc, s.descEn), 17, kSub);
    pen.roundedRect(kSliderX, y - 4, kSliderW, 8, 4);
    pen.color(kTrack);
    cairo_fill(pen.cr);
    pen.roundedRect(kSliderX, y - 4, kSliderW * t, 8, 4);
    pen.color(kAccent);
    cairo_fill(pen.cr);
    cairo_arc(pen.cr, kSliderX + kSliderW * t, y, ui.activeSlider == static_cast<int>(i) ? 15 : 12, 0, 2 * M_PI);
    pen.color(kText);
    cairo_fill(pen.cr);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.*f%s", s.decimals, v, s.unit);
    pen.text(kSliderX + kSliderW + 90, y + 8, buf, 22, kText, true, true);
    hits.push_back({HitKind::Slider, static_cast<int>(i), kSliderX - 20, y - 24, kSliderW + 40, 48});
}

/** key の項目を、ラベルの x を指定してスライダーとして描く。 */
void drawSliderByKey(const Pen& pen, const UiState& ui, const char* key, double y, double indent, std::vector<Hit>& hits) {
    const int i = specIndex(key);
    if (i >= 0) drawSliderAt(pen, ui, static_cast<size_t>(i), y, indent, hits);
}

/** 押せるボタン。primary は目立たせる色、enabled が false なら暗くして押せない（当たり判定を作らない）。幅を返す。 */
double button(const Pen& pen, double x, double y, const char* label, bool primary, bool enabled, HitKind kind,
              std::vector<Hit>& hits) {
    const double w = pen.measure(label, 22) + 48;
    pen.roundedRect(x, y, w, 44, 10);
    pen.color(primary && enabled ? kAccent : kCard);
    cairo_fill(pen.cr);
    pen.text(x + 24, y + 30, label, 22, primary && enabled ? kBg : (enabled ? kText : kTrack));
    if (enabled) hits.push_back({kind, 0, x, y, w, 44});
    return w;
}

/** Frame 標準シャープのヘルパーの状態を 1 行で出す（読み戻した値を、そのまま見せる）。y は文字の基準線。 */
void drawHwStatus(const Pen& pen, const UiState& ui, double x, double y) {
    const HwSharpenStatus& h = ui.hw;
    const int want = hwWanted(ui);
    char buf[256];
    std::string text;
    Color color = kSub;
    if (!h.valid) {
        text = tr("ヘルパーが動いていません（SteamVR の起動で動く）。いまは何も書いていない",
                  "Helper not running (it starts with SteamVR). Nothing is written now");
        color = kWarn;
    } else {
        switch (h.state) {
            case 0:
                if (want > 100) {
                    text = tr("反映待ち…", "Waiting to apply...");
                } else {
                    text = tr("100%（Frame の最大）。何も書いていない。SteamVR 側のスライダーがそのまま効く",
                              "100% (Frame's maximum). Nothing is written; SteamVR's own slider applies");
                }
                break;
            case 1:
                if (h.applied == want && h.r == want && h.g == want) {
                    std::snprintf(buf, sizeof(buf), tr("反映済み: ドライバーの値を読み戻して %d%% を確認（r=%d g=%d）",
                                                       "Applied: read back %d%% from the driver (r=%d g=%d)"), want, h.r, h.g);
                    color = kAccent;
                } else {
                    std::snprintf(buf, sizeof(buf), tr("反映待ち…（いまの値 r=%d g=%d）", "Waiting to apply... (now r=%d g=%d)"), h.r, h.g);
                }
                text = buf;
                break;
            case 2:
                std::snprintf(buf, sizeof(buf), tr("書けなかった: %d%% を書き込めない（権限か、ディスプレイドライバーの異常）。ログ: ~/.config/betterframe-xp/hw-sharpen/log.txt",
                                                   "Could not write %d%% (permission or display driver problem). Log: ~/.config/betterframe-xp/hw-sharpen/log.txt"), want);
                text = buf;
                color = kWarn;
                break;
            case 3:
                std::snprintf(buf, sizeof(buf), tr("読み戻しが違う: 書いたのは %d%%、ドライバーの値は r=%d g=%d。やり直している",
                                                   "Read back differs: wrote %d%%, driver holds r=%d g=%d. Retrying"), want, h.r, h.g);
                text = buf;
                color = kWarn;
                break;
            case 4:
                std::snprintf(buf, sizeof(buf), tr("SteamVR（ドライバー）が値を何度も書き換えるので、あと %d 秒は手を引く。いまの値 r=%d g=%d",
                                                   "SteamVR (the driver) keeps rewriting the value, so backing off for %d s. Now r=%d g=%d"),
                              h.pauseLeft, h.r, h.g);
                text = buf;
                color = kWarn;
                break;
            case 5:
                text = tr("ディスプレイの新しい異常（dpu error）を見つけたので、100% に戻して止めた。値を変えると、もう一度試す",
                          "Found a new display error (dpu error), so it went back to 100% and stopped. Change the value to try again");
                color = kWarn;
                break;
            case 6:
                text = tr("パネルが動いていない扱いで、100% に戻している", "Treated as panel not running, so held at 100%");
                color = kWarn;
                break;
            case 7:
                text = tr("ディスプレイドライバーのファイルが見つからない・読めない（Frame 以外か、権限）",
                          "Display driver files not found or not readable (not a Frame, or permission)");
                color = kWarn;
                break;
            default:
                text = tr("状態が分からない", "Unknown state");
                color = kWarn;
                break;
        }
    }
    pen.text(x, y, text, 19, color);
    if (h.valid && h.reapplied > 0) {
        std::snprintf(buf, sizeof(buf), tr("SteamVR に書き換えられて、読み戻して %d 回書き直した", "Rewritten by SteamVR and re-applied %d time(s) after reading back"),
                      h.reapplied);
        pen.text(x, y + 26, buf, 17, kSub);
    }
}

/**
 * 「シャープ」タブ。Frame 標準シャープを 100〜200% にするスライダー（hwSharpenPercent）。
 * 値は params.conf に書く。実際にドライバーへ書いて読み戻すのは、別プロセスのヘルパー（betterframe-xp-sharpen）。
 */
void drawSharpen(const Pen& pen, const UiState& ui, std::vector<Hit>& hits) {
    heading(pen, 176, tr("Frame 標準シャープ（ディスプレイのハード）", "Frame's standard sharpen (display hardware)"),
            tr("GPU を使わない。Frame の設定は 100% が上限で、それより上はここだけ", "Uses no GPU. Frame's own setting stops at 100%; above that is only here"));
    pen.text(40, 212, tr("100% 超は試験的。まだ見た目の確認が済んでいない。乱れたら「100% に戻す」",
                         "Above 100% is experimental and not yet checked by eye. If it looks wrong, press \"Back to 100%\""), 19, kWarn);
    drawSliderByKey(pen, ui, "hwSharpenPercent", 276, 40, hits);
    const int want = hwWanted(ui);
    button(pen, kSliderX, 332, tr("100% に戻す", "Back to 100%"), false, want > 100, HitKind::HwReset, hits);
    drawHwStatus(pen, ui, 40, 414);
    pen.text(40, 470, tr("次のときは、自動で 100% に戻る: パネルを閉じた・止まった / 常駐のヘルパーが止まった / ディスプレイに新しい異常（dpu error）",
                         "It goes back to 100% by itself when: the panel is closed or stops / the helper stops / a new display error (dpu error) appears"), 17, kSub);
    pen.text(40, 494, tr("SteamVR の設定画面のスライダーを動かしたり SteamVR を起動したりすると、ドライバーが値を書き直す。ここで読み戻して、選んだ値に直す",
                         "Moving SteamVR's own slider or starting SteamVR makes the driver rewrite the value. It is read back here and put back to your choice"),
             17, kSub);
    pen.text(40, 518, tr("100% より下にしたいときは、SteamVR の設定画面の「ディスプレイのシャープネス」を使う（このスライダーは 100% のまま）",
                         "To go below 100%, use \"Display sharpness\" in SteamVR's settings (leave this slider at 100%)"), 17, kSub);
}

/** 1 項目分: スイッチと、切り替えたときどうなるかの Tips（3 行まで）。 */
void gazeItem(const Pen& pen, double y, const char* label, bool on, HitKind kind, const char* const (&tips)[3],
              std::vector<Hit>& hits) {
    toggle(pen, 40, y, label, on, hits, kind);
    for (int i = 0; i < 3; ++i) pen.text(40, y + 56 + i * 21, tips[i], 18, i == 0 ? kText : kSub);
}

void drawSteamVr(const Pen& pen, const UiState& ui, std::vector<Hit>& hits) {
    // このタブのスイッチだけが、このツールの外（Frame の SteamVR の設定）を書き換える
    heading(pen, 176, tr("視線の補正（Frame の SteamVR の設定）", "Eye-tracking corrections (Frame's SteamVR settings)"),
            tr("BetterFrame XP ではなく、SteamVR 本体の設定", "Not BetterFrame XP itself, but SteamVR's own settings"));
    pen.text(40, 206, tr("このタブのスイッチは、Frame の SteamVR の設定を書き換える",
                         "The switches on this tab rewrite Frame's SteamVR settings"), 20, kWarn);
    pen.text(40, 230, tr("最初の値は記録してあり、アンインストールで元に戻る。Valve が設定画面から外した項目",
                         "The first values are saved, and uninstalling restores them. Items Valve removed from the settings screen."), 17, kSub);

    static const char* const kReprojJa[3] = {
        "OFF にすると、視界の端を見ながら頭（HMD）を動かしたときのガクつきが減る",
        "作者の環境で一番効いた変更。デメリットは作者は感じていない（1 人・1 台の体感）",
        "ON（Valve の機能）: フルレートが出ないときのカクつきを減らす狙い"};
    static const char* const kReprojEn[3] = {
        "OFF reduces judder when you move your head (HMD) while looking at the edge of the view",
        "The change that helped most on the author's setup. No downside noticed (one person, one device).",
        "ON (Valve's feature): aims to reduce stutter when the full rate can't be held"};
    static const char* const kEyeJa[3] = {
        "OFF にすると、頭を動かしたときのガクつきが減る",
        "奥行きと一緒に OFF にして安定した（単独の効果は未確認）。OFF は Valve の既定値と同じ",
        "ON: 眼球の回転に合わせて、映像を作るときの目の位置をずらす"};
    static const char* const kEyeEn[3] = {
        "OFF reduces judder when you move your head",
        "Stable with OFF together with depth correction (effect alone not verified). OFF matches Valve's default.",
        "ON: shifts the eye position used for rendering to follow eye rotation"};
    gazeItem(pen, kRowsTop + 50, tr("奥行きの補正（視線認識型の再投影）", "Depth correction (gaze-aware reprojection)"),
             ui.gaze.reproject, HitKind::GazeReproject, gEnglish ? kReprojEn : kReprojJa, hits);
    gazeItem(pen, kRowsTop + 156, tr("目の位置の補正（瞳孔位置補正と思われる）", "Eye position correction (probably pupil position correction)"),
             ui.gaze.eyeToHead, HitKind::GazeEyeToHead, gEnglish ? kEyeEn : kEyeJa, hits);

    const double sy = kRowsTop + 278;
    if (!ui.gaze.known) {
        pen.text(40, sy, tr("SteamVR から読めません（SteamVR につながっていない）", "Can't read from SteamVR (not connected to SteamVR)"), 18, kWarn);
    } else if (ui.gaze.failed) {
        pen.text(40, sy, tr("Frame の SteamVR の設定を書き換えられませんでした", "Could not rewrite Frame's SteamVR settings"), 18, kWarn);
    } else {
        pen.text(40, sy, tr("Frame の SteamVR の設定に保存される。効かなければ SteamVR を再起動する",
                            "Saved to Frame's SteamVR settings. If it has no effect, restart SteamVR."), 18, kSub);
    }
}

/** 確認できなかった理由（betterframe-xp-update check の error）を文にする。 */
std::string updateErrorText(const std::string& code) {
    if (code == "not-found")
        return tr("リリースが見つからない（まだ公開されていないか、非公開のリポジトリ）",
                  "No release found (not published yet, or the repository is private)");
    if (code == "network") return tr("GitHub に繋がらない", "Cannot reach GitHub");
    if (code == "rate-limited") return tr("GitHub への問い合わせが多すぎる。しばらくしてから", "GitHub rate limit; try again later");
    if (code == "bad-version") return tr("リリースの版の書き方を読めない", "Cannot read the release's version");
    return tr("確認できなかった", "Could not check");
}

/** インストールの失敗の理由（betterframe-xp-update の error）を文にする。 */
std::string installErrorText(const std::string& code) {
    if (code == "no-checksums")
        return tr("リリースに、入れるファイルか SHA256SUMS が無い", "The release has no package file or SHA256SUMS");
    if (code == "checksum-mismatch")
        return tr("検証に失敗した（ファイルが壊れている）。何も入れていない", "Checksum mismatch (corrupt download). Nothing was installed");
    if (code == "download-failed") return tr("ダウンロードに失敗した", "Download failed");
    if (code == "install-failed") return tr("インストールに失敗した", "Install failed");
    if (code == "interrupted") return tr("途中で止まった", "It stopped partway");
    if (code == "busy") return tr("すでに更新を実行中", "An update is already running");
    return tr("更新に失敗した", "Update failed");
}

/** 更新タブの、状態で変わる部分（版・確認・入れる・進み）。見た目の確認は panel_preview.py の見本で行う。 */
void drawUpdateStatus(const Pen& pen, const UiState& ui, std::vector<Hit>& hits) {
    const UpdateInfo& u = ui.update;
    pen.text(40, 232, tr("いまの版", "Installed"), 21, kSub);
    pen.text(200, 232, u.current, 26, kText, true);
    pen.text(40, 274, tr("最新の版", "Latest"), 21, kSub);
    if (!u.error.empty()) {
        pen.text(200, 274, updateErrorText(u.error), 21, kWarn);
    } else if (!u.checked) {
        pen.text(200, 274, u.checking ? tr("確認中…", "Checking...") : tr("まだ確認していない", "Not checked yet"), 21, kSub);
    } else if (u.available) {
        const double w = pen.text(200, 274, u.latest, 26, kAccent, true);
        pen.text(200 + w + 16, 274, tr("新しい版がある", "A new version is available"), 21, kWarn);
    } else {
        const double w = pen.text(200, 274, u.latest, 26, kText, true);
        pen.text(200 + w + 16, 274, tr("最新です", "Up to date"), 21, kSub);
    }
    const bool running = u.install == "running";
    double x = 40;
    x += button(pen, x, 306, u.checking ? tr("確認中…", "Checking...") : tr("今すぐ確認", "Check now"), false, !u.checking && !running,
                HitKind::UpdateCheck, hits) + 14;
    if (u.available && u.installable)
        button(pen, x, 306, tr("この版に更新する", "Update to this version"), true, !running, HitKind::UpdateInstall, hits);
    if (u.available && !u.installable)
        pen.text(x, 336, tr("このリリースには入れるファイルが付いていない", "This release has no package file attached"), 19, kWarn);
    if (!u.url.empty()) pen.text(40, 384, tr("リリースのページ: ", "Release page: ") + u.url, 17, kSub);

    // 入れた結果・進み
    if (running) {
        const char* steps[][2] = {{"start", "準備中"}, {"download", "ダウンロード中"}, {"verify", "検証中"},
                                  {"extract", "展開中"}, {"install", "ビルドして入れ替え中（数分かかる）"}};
        const char* stepsEn[] = {"Preparing", "Downloading", "Verifying", "Unpacking", "Building and installing (takes a few minutes)"};
        std::string text = tr("更新中", "Updating");
        for (size_t i = 0; i < 5; ++i)
            if (u.step == steps[i][0]) text = tr(steps[i][1], stepsEn[i]);
        pen.text(40, 436, text + "…", 22, kAccent, true);
        pen.text(40, 466, tr("この画面を閉じても続く。終わるとパネルが一度消えて、新しい版で出直す",
                             "It keeps going if you close this screen. When done, the panel disappears once and comes back as the new version"), 19, kSub);
    } else if (u.install == "done") {
        pen.text(40, 436, tr("更新した: ", "Updated: ") + u.installVersion, 22, kAccent, true);
        pen.text(40, 466, tr("パネルが起動し直すと、新しい版になる（SteamVR を再起動してもよい）",
                             "The new version runs once the panel starts again (restarting SteamVR also works)"), 19, kWarn);
    } else if (u.install == "failed") {
        pen.text(40, 436, installErrorText(u.installError), 22, kWarn, true);
        pen.text(40, 466, tr("詳しいログ: ~/.cache/betterframe-xp/update.log", "Details: ~/.cache/betterframe-xp/update.log"), 19, kSub);
    }
}

void drawUpdate(const Pen& pen, const UiState& ui, std::vector<Hit>& hits) {
    heading(pen, 176, tr("更新", "Update"), tr("GitHub の最新リリースを確認して、ここから入れ替える", "Check GitHub's newest release and update from here"));
    drawUpdateStatus(pen, ui, hits);
    pen.text(40, 530, tr("ダウンロードしたファイルは SHA256SUMS で検証してから入れる。ホストは github.com だけ",
                         "The download is checked against SHA256SUMS before install. Only github.com is used"), 18, kSub);
    pen.text(40, 558, tr("入れ替えにはビルドが入るので数分かかる。ゲーム中は避けるのがよい",
                         "The update builds on the headset and takes a few minutes. Avoid it during a game"), 18, kSub);
    pen.text(40, 586, tr("SteamVR は再起動しない。入れ替えたあと、パネルとシャープのヘルパーだけを起動し直す",
                         "SteamVR is never restarted. After the update, only the panel and the sharpen helper are restarted"), 18, kSub);
    toggle(pen, 40, 628, tr("1 時間おきに自動で確認する", "Check automatically every hour"), value(ui, "updateAutoCheck", 1) >= 0.5, hits, HitKind::UpdateAuto);
}

void drawUi(cairo_surface_t* surface, const FontSet& fonts, const UiState& ui, std::vector<Hit>& hits) {
    hits.clear();
    gEnglish = value(ui, "uiLanguage", 0) >= 0.5;
    cairo_t* cr = cairo_create(surface);
    const Pen pen{cr, &fonts};
    pen.color(kBg);
    cairo_paint(cr);
    pen.text(40, 62, "BetterFrame XP", 34, kText, true);
    pen.text(40, 96, tr("Frame 標準シャープを 100% より強くする。視線の補正をオン/オフする。変更はすぐ反映される",
                        "Push Frame's standard sharpen above 100%, and switch the eye-tracking corrections. Changes apply instantly."),
             20, kSub);
    drawLanguage(pen, ui, hits);
    drawTabs(pen, ui, hits);
    switch (ui.tab) {
        case Tab::Sharpen: drawSharpen(pen, ui, hits); break;
        case Tab::SteamVr: drawSteamVr(pen, ui, hits); break;
        case Tab::Update: drawUpdate(pen, ui, hits); break;
    }
    cairo_destroy(cr);
    cairo_surface_flush(surface);
}

void render(const FontSet& fonts, const UiState& ui, std::vector<uint8_t>& rgba, std::vector<Hit>& hits) {
    cairo_surface_t* surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, kWidth, kHeight);
    drawUi(surface, fonts, ui, hits);
    surfaceToRgba(surface, rgba);
    cairo_surface_destroy(surface);
}

/** ダッシュボードのサムネイル（256 px）を描いた surface を返す（呼び出し側が cairo_surface_destroy する）。 */
cairo_surface_t* drawThumbnail(const FontSet& fonts) {
    cairo_surface_t* surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, kThumb, kThumb);
    cairo_t* cr = cairo_create(surface);
    const Pen pen{cr, &fonts};
    pen.roundedRect(16, 16, kThumb - 32, kThumb - 32, 40);
    pen.color(kCard);
    cairo_fill(cr);
    const double w = pen.measure("FX", 110, true);
    pen.text((kThumb - w) / 2, 168, "FX", 110, kAccent, true);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    return surface;
}

void thumbnail(const FontSet& fonts, std::vector<uint8_t>& rgba) {
    cairo_surface_t* surface = drawThumbnail(fonts);
    surfaceToRgba(surface, rgba);
    cairo_surface_destroy(surface);
}

// ---- 操作 ----

const Hit* hitTest(const std::vector<Hit>& hits, double x, double y) {
    for (const auto& h : hits)
        if (x >= h.x && x <= h.x + h.w && y >= h.y && y <= h.y + h.h) return &h;
    return nullptr;
}

void updateSlider(UiState& ui, int index, double x) {
    const ParamSpec& s = paramSpecs()[index];
    const double t = std::clamp((x - kSliderX) / kSliderW, 0.0, 1.0);
    double v = s.min + t * (s.max - s.min);
    v = std::round(v / s.step) * s.step;
    ui.values[s.key] = std::clamp(v, s.min, s.max);
    ui.dirty = true;
}

/** 0/1 のスイッチを反転する。def は params.conf に無いときの値。 */
void flip(UiState& ui, const char* key, double def) {
    ui.values[key] = value(ui, key, def) >= 0.5 ? 0 : 1;
    ui.dirty = true;
}

void activate(const Hit& hit, double x, UiState& ui) {
    switch (hit.kind) {
        case HitKind::GazeReproject: if (ui.gaze.known) ui.gazeRequest = 1; break;
        case HitKind::GazeEyeToHead: if (ui.gaze.known) ui.gazeRequest = 2; break;
        case HitKind::Language: ui.values["uiLanguage"] = hit.arg; ui.dirty = true; break;
        case HitKind::UpdateCheck: ui.updateRequest = 1; break;
        case HitKind::UpdateInstall: ui.updateRequest = 2; break;
        case HitKind::UpdateAuto: flip(ui, "updateAutoCheck", 1); break;
        case HitKind::HwReset: ui.values["hwSharpenPercent"] = 100; ui.dirty = true; break;
        case HitKind::Tab:
            ui.tab = static_cast<Tab>(hit.arg);
            ui.activeSlider = -1;
            break;
        case HitKind::Slider: ui.activeSlider = hit.arg; updateSlider(ui, hit.arg, x); break;
    }
}

/** ポインタの 1 件を処理する（ダッシュボードとブラウザ確認で共通）。描き直しが要れば true。 */
bool handlePointer(const PointerInput& e, UiState& ui, const std::vector<Hit>& hits) {
    if (e.type == PointerInput::Type::Move) {
        if (ui.activeSlider < 0) return false;
        updateSlider(ui, ui.activeSlider, e.x);
        return true;
    }
    if (e.type == PointerInput::Type::Leave || e.type == PointerInput::Type::Up) {
        ui.activeSlider = -1;
        return true;
    }
    if (const Hit* hit = hitTest(hits, e.x, e.y)) {
        activate(*hit, e.x, ui);
        return true;
    }
    return false;
}

/** ドラッグ中は 150 ms おき、離したらすぐ書く（ヘルパーは 0.25 s おきに読む）。 */
void saveIfDue(UiState& ui, const std::string& path, std::chrono::steady_clock::time_point& lastSave) {
    const auto now = std::chrono::steady_clock::now();
    if (ui.dirty && (ui.activeSlider < 0 || now - lastSave >= std::chrono::milliseconds(150))) {
        if (writeParams(path, ui.values)) ui.dirty = false;
        lastSave = now;
    }
}

double monoSeconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

/** 二重起動を防ぐ（$XDG_RUNTIME_DIR/betterframe-xp-panel.lock）。 */
bool takeLock() {
    const char* runtime = std::getenv("XDG_RUNTIME_DIR");
    const std::string path = std::string(runtime && *runtime ? runtime : "/tmp") + "/betterframe-xp-panel.lock";
    const int fd = open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    return fd >= 0 && flock(fd, LOCK_EX | LOCK_NB) == 0;  // fd はプロセス終了まで開いたまま
}

/** --render-png で描くタブ名から Tab を選ぶ（無ければシャープ）。 */
Tab tabFromName(const std::string& name) {
    if (name == "steamvr") return Tab::SteamVr;
    if (name == "update") return Tab::Update;
    return Tab::Sharpen;
}

} // namespace

int main(int argc, char** argv) {
    signal(SIGINT, stopHandler);
    signal(SIGTERM, stopHandler);
    // Layout check without SteamVR: betterframe-xp-panel --render-png out.png [sharpen|steamvr|update] [ja|en]
    if ((argc >= 3 && argc <= 5) && std::string(argv[1]) == "--render-png") {
        FontSet fonts;
        fonts.load(kFont, kBold);
        UiState ui;
        ui.tab = tabFromName(argc >= 4 ? argv[3] : "sharpen");
        ui.gaze.known = true;  // SteamVR に繋がないので、見た目確認用の状態（奥行き OFF・目の位置 ON）
        ui.gaze.eyeToHead = true;
        readParams(paramsPath(), ui.values);
        // 「シャープ」タブの見た目の確認用: BFXP_PREVIEW_HW_PERCENT（100〜200）
        if (const char* hp = std::getenv("BFXP_PREVIEW_HW_PERCENT")) ui.values["hwSharpenPercent"] = std::atof(hp);
        if (argc == 5) ui.values["uiLanguage"] = std::string(argv[4]) == "en" ? 1 : 0;  // 言語は引数で上書き
        ui.update.current = installedVersion();
        // Frame 標準シャープのヘルパーの状態の見本（見た目の確認用）: BFXP_PREVIEW_HW = ok / waiting / failed / mismatch / fighting / dpu / nopanel / nodebugfs
        // （無ければ「ヘルパーなし」）。値は BFXP_PREVIEW_HW_PERCENT（無ければ params.conf）
        if (const char* hw = std::getenv("BFXP_PREVIEW_HW")) {
            const std::string c = hw;
            const int want = hwWanted(ui);
            ui.hw.valid = true;
            ui.hw.target = ui.hw.wanted = want;
            ui.hw.applied = want;
            ui.hw.r = ui.hw.g = want;
            ui.hw.state = c == "ok" ? 1 : c == "failed" ? 2 : c == "mismatch" ? 3 : c == "fighting" ? 4 : c == "dpu" ? 5
                          : c == "nopanel" ? 6 : c == "nodebugfs" ? 7 : 0;
            if (c == "waiting") { ui.hw.state = 1; ui.hw.r = ui.hw.g = 100; ui.hw.applied = 100; }
            if (c == "mismatch" || c == "fighting") { ui.hw.r = ui.hw.g = 40; ui.hw.pauseLeft = 22; ui.hw.reapplied = 3; }
            if (c == "dpu" || c == "nopanel") { ui.hw.r = ui.hw.g = 100; ui.hw.applied = 100; }
        }
        std::vector<Hit> hits;
        cairo_surface_t* s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, kWidth, kHeight);
        drawUi(s, fonts, ui, hits);
        const bool ok = cairo_surface_write_to_png(s, argv[2]) == CAIRO_STATUS_SUCCESS;
        cairo_surface_destroy(s);
        std::printf("%s, %zu hit areas\n", ok ? "written" : "write failed", hits.size());
        return ok ? 0 : 1;
    }
    // Write the icon for the dashboard's "+" list (used by install.sh): betterframe-xp-panel --write-icon out.png [size]
    if ((argc == 3 || argc == 4) && std::string(argv[1]) == "--write-icon") {
        const int size = argc == 4 ? std::atoi(argv[3]) : kThumb;
        if (size < 16 || size > 1024) return 2;
        FontSet fonts;
        fonts.load(kFont, kBold);
        cairo_surface_t* big = drawThumbnail(fonts);
        cairo_surface_t* s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size, size);
        cairo_t* cr = cairo_create(s);
        cairo_scale(cr, static_cast<double>(size) / kThumb, static_cast<double>(size) / kThumb);
        cairo_set_source_surface(cr, big, 0, 0);
        cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BEST);
        cairo_paint(cr);
        cairo_destroy(cr);
        cairo_surface_flush(s);
        const bool ok = cairo_surface_write_to_png(s, argv[2]) == CAIRO_STATUS_SUCCESS;
        cairo_surface_destroy(s);
        cairo_surface_destroy(big);
        return ok ? 0 : 1;
    }
    if (!takeLock()) {
        std::fprintf(stderr, "betterframe-xp-panel is already running\n");
        return 0;
    }
    VrOverlay overlay;
    std::string error;
    while (!gStop) {
        const auto result = overlay.connect(kWidth, kHeight, error);
        if (result == VrOverlay::ConnectResult::Ok) break;
        if (result == VrOverlay::ConnectResult::Error) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
        std::this_thread::sleep_for(std::chrono::seconds(3));
    }
    if (gStop) return 0;

    FontSet fonts;
    fonts.load(kFont, kBold);
    std::vector<uint8_t> pixels;
    thumbnail(fonts, pixels);
    overlay.submitThumbnail(pixels.data(), kThumb);

    const std::string path = paramsPath();
    UiState ui;
    readParams(path, ui.values);
    writePanelAlive();  // 動いている印。Frame 標準シャープのヘルパーは、これが 10 秒より古いと 100% に戻す
    Updater updater(installedVersion());
    auto lastSave = std::chrono::steady_clock::now();
    std::vector<Hit> hits;
    bool redraw = true, wasVisible = false;
    double lastGaze = -1e9, lastAlive = monoSeconds(), lastHw = -1e9, lastSync = -1e9;

    while (!gStop && overlay.steamVrAlive()) {
        const VrEvents events = overlay.pollEvents();
        if (events.quit) break;
        if (events.closeRequested) {
            // The dashboard icon's "close": put Frame's standard sharpen back to 100% (nobody can adjust it once the
            // panel is gone), then exit cleanly (exit code 0, so the service is not restarted).
            // Start it again from the dashboard's "+" button, or from the next SteamVR start.
            std::fprintf(stderr, "closing because of the dashboard's close button; setting hwSharpenPercent = 100\n");
            readParams(path, ui.values);  // pick up changes made from outside, so only the sharpen differs
            ui.values["hwSharpenPercent"] = 100;  // ヘルパーが 0.25 秒以内に 100 に戻す
            if (!writeParams(path, ui.values)) std::fprintf(stderr, "cannot write %s\n", path.c_str());
            break;
        }
        for (const auto& e : events.pointer)
            if (handlePointer(e, ui, hits)) redraw = true;
        // 視線の補正: ユーザーがスイッチを押したときだけ SteamVR の設定を書く（反転した値を、書いたあとに読み直して表示）
        if (ui.gazeRequest != 0) {
            const bool reproj = ui.gazeRequest == 1;
            ui.gazeRequest = 0;
            bool r = false, e = false;
            if (overlay.readGazeSettings(r, e)) {
                std::string message;
                const char* key = reproj ? kGazeReprojectKey : kGazeEyeToHeadKey;
                const bool before = reproj ? r : e;
                // 最初に書き換える前の値を残す（アンインストールで戻すため）。残せなければ書き換えない
                if (!rememberFirstValue(gazeRecordPath(), key, before ? 1 : 0)) {
                    ui.gaze.failed = true;
                    std::fprintf(stderr, "[SteamVR settings] cannot save the original value of %s; not written\n", key);
                } else {
                    ui.gaze.failed = !overlay.setSteamVrBool(key, !before, message);
                    if (ui.gaze.failed) std::fprintf(stderr, "[SteamVR settings] write failed: %s\n", message.c_str());
                }
            }
            ui.gaze.known = overlay.readGazeSettings(ui.gaze.reproject, ui.gaze.eyeToHead);
            lastGaze = monoSeconds();
            redraw = true;
        }
        saveIfDue(ui, path, lastSave);

        const bool visible = overlay.panelVisible();
        const double t = monoSeconds();
        if (t - lastAlive >= 1.0) {  // 隠れているあいだも、動いている印を 1 秒おきに更新する
            lastAlive = t;
            writePanelAlive();
        }
        // 更新: 確認とインストールは別スレッド。ここでは頼むのと、結果を受け取るのだけ
        if (ui.updateRequest == 1) updater.startCheck();
        if (ui.updateRequest == 2) updater.startInstall();
        if (ui.updateRequest != 0) { ui.updateRequest = 0; redraw = true; }
        updater.setAutoCheck(value(ui, "updateAutoCheck", 1) >= 0.5);
        if (updater.tick(t)) redraw = true;
        ui.update = updater.info();
        if (visible && !wasVisible) {
            readParams(path, ui.values);  // betterframectl などで変えられていても追従する
            redraw = true;
        }
        // 見えている間は、1 秒おきに、外で変えられた Frame 標準シャープの値に追いつく
        // （betterframectl sharpen reset などを、表示に反映する。操作中・未保存のときは触らない）
        if (visible && !ui.dirty && ui.activeSlider < 0 && t - lastSync >= 1.0) {
            lastSync = t;
            std::map<std::string, double> latest;
            if (readParams(path, latest)) {
                const auto it = latest.find("hwSharpenPercent");
                if (it != latest.end() && value(ui, "hwSharpenPercent", -1) != it->second) {
                    ui.values["hwSharpenPercent"] = it->second;
                    redraw = true;
                }
            }
        }
        // Frame 標準シャープのヘルパーの状態: 見え始めたときと、見えている間は 1 秒おきに読む（tmpfs の小さなファイル）
        if (visible && (!wasVisible || t - lastHw >= 1.0)) {
            lastHw = t;
            const HwSharpenStatus now = readHwSharpenStatus();
            const HwSharpenStatus& old = ui.hw;
            if (now.valid != old.valid || now.applied != old.applied || now.wanted != old.wanted || now.r != old.r || now.g != old.g ||
                now.state != old.state || now.reapplied != old.reapplied || now.pauseLeft != old.pauseLeft)
                redraw = true;
            ui.hw = now;
        }
        // 視線の補正は、見え始めたときと 3 秒おきに読み直す（vrcmd など外で変えられても追いつく）
        if (visible && (!wasVisible || t - lastGaze >= 3.0)) {
            lastGaze = t;
            Gaze now = ui.gaze;
            now.known = overlay.readGazeSettings(now.reproject, now.eyeToHead);
            if (now.known != ui.gaze.known || now.reproject != ui.gaze.reproject || now.eyeToHead != ui.gaze.eyeToHead) {
                ui.gaze = now;
                redraw = true;
            }
        }
        if (visible && redraw) {
            render(fonts, ui, pixels, hits);
            overlay.submitPanel(pixels.data());
            redraw = false;
        }
        wasVisible = visible;
        std::this_thread::sleep_for(std::chrono::milliseconds(visible ? 33 : 250));
    }
    removePanelAlive();  // 終わる印。ヘルパーが Frame 標準シャープを 100% に戻す
    overlay.shutdown();
    return 0;
}

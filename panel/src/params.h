// params.conf（パネルとヘルパーの設定）と、ヘルパーが書く状態ファイルの読み書き。
#pragma once

#include <map>
#include <string>
#include <vector>

/** スライダー 1 本ぶんの定義。名前と説明は日本語と英語の両方を持つ。 */
struct ParamSpec {
    const char* key;      ///< params.conf のキー
    const char* label;    ///< パネルに出す名前（日本語）
    const char* labelEn;  ///< 同じ（英語）
    double min, max, step;
    int decimals;         ///< 表示の小数点以下の桁数
    const char* desc;     ///< パネルの説明（1 行、日本語）
    const char* descEn;   ///< 同じ（英語）
    double def = -1e30;   ///< params.conf に無いときに表示する値。-1e30 なら min
    const char* unit = "";  ///< 値のうしろに付ける単位（"%" など）
};

/** パネルに並べるスライダー（params.conf の順）。 */
const std::vector<ParamSpec>& paramSpecs();

/**
 * params.conf の場所（$BETTERFRAME_XP_PARAMS、なければ $XDG_CONFIG_HOME か ~/.config の下）。
 * @return パス
 */
std::string paramsPath();

/**
 * params.conf を読む。無いキーはそのまま残す。
 * @param path ファイル
 * @param values 読んだ値の書き込み先（key → 値）
 * @return 読めたら true
 */
bool readParams(const std::string& path, std::map<std::string, double>& values);

/**
 * params.conf を書く。コメントや知らないキーは残し、値の行だけ置き換える。
 * 一時ファイル → rename で書くので、ヘルパーが途中の状態を読むことはない。
 * @param path ファイル
 * @param values 書く値
 * @return 書けたら true
 */
bool writeParams(const std::string& path, const std::map<std::string, double>& values);

/**
 * SteamVR の視線の補正を最初に書き換える前の値を残すファイル（params.conf と同じ場所の gaze-before.conf）。
 * アンインストールで、ここに残した値に戻す。
 * @return パス
 */
std::string gazeRecordPath();

/**
 * key の値を、まだ残っていなければ残す。もう残っていれば何もしない（最初の値を守る）。
 * @param path ファイル（gazeRecordPath）
 * @param key キー（gazeDepReprojectEnable2 など）
 * @param value 残す値（1 / 0）
 * @return 残っている（今回残した・前から残っていた）なら true
 */
bool rememberFirstValue(const std::string& path, const std::string& key, double value);

/**
 * Frame 標準シャープを 100% より上げて保つヘルパー（betterframe-xp-sharpen）が書く状態。
 * state: 0 何も書いていない（100） / 1 書いて読み戻しで確かめた / 2 書けなかった / 3 読み戻しが違う（やり直し中） /
 * 4 何度も書き換えられて手を引いている / 5 新しい dpu error で 100 に戻して止まっている / 6 パネルが動いていない扱いで 100 /
 * 7 debugfs のファイルが無い・読めない
 */
struct HwSharpenStatus {
    bool valid = false;    ///< ファイルがあって新しい（3 秒以内）= ヘルパーが動いている
    int target = 100;      ///< params.conf の希望（ヘルパーが見ている値）
    int wanted = 100;      ///< いま書きたい値（安全のため target と違うことがある）
    int applied = 100;     ///< ヘルパーが書いた値（100 = 書いていない）
    int r = -1, g = -1;    ///< 読み戻した値（-1 = 読めない）
    int state = 0;
    int reapplied = 0;     ///< ドライバーなどに書き換えられて、書き直した回数
    int dpuErrors = 0;     ///< 起動後に増えた dpu error の数
    int pauseLeft = 0;     ///< 手を引いている残り（秒）
};

/**
 * $XDG_RUNTIME_DIR/betterframe-xp/hw-sharpen を読む。
 * @return 読んだ値（ファイルが無い・古いときは valid = false）
 */
HwSharpenStatus readHwSharpenStatus();

/**
 * パネルが動いている印（$XDG_RUNTIME_DIR/betterframe-xp/panel-alive に time = 秒）を書く。ヘルパーは、これが 10 秒より古いと
 * パネルが動いていないとみて、Frame 標準シャープを 100% に戻す。1 秒に 1 回ほど呼ぶ。
 */
void writePanelAlive();

/** パネルが終わるときに、印を消す（ヘルパーがすぐ 100% に戻す）。 */
void removePanelAlive();

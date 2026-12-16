#include "params.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <set>
#include <sstream>

#include <sys/stat.h>

namespace {

std::string trim(const std::string& s) {
    const auto b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return "";
    const auto e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

/** "key = value" の行なら key と値を取り出す。 */
bool parseLine(const std::string& raw, std::string& key, double& value) {
    std::string line = raw;
    const auto comment = line.find('#');
    if (comment != std::string::npos) line.erase(comment);
    const auto equal = line.find('=');
    if (equal == std::string::npos) return false;
    key = trim(line.substr(0, equal));
    const std::string val = trim(line.substr(equal + 1));
    char* end = nullptr;
    value = std::strtod(val.c_str(), &end);
    return !key.empty() && !val.empty() && end != val.c_str() && std::isfinite(value);
}

std::string format(double v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.3f", v);
    std::string s = buf;
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s;
}

} // namespace

const std::vector<ParamSpec>& paramSpecs() {
    static const std::vector<ParamSpec> specs = {
        // Frame 標準シャープ（ディスプレイのハード）を 100% より上げる。「シャープ」タブ。値はヘルパーが debugfs の 2 つのファイルに書く（上限 200）
        {"hwSharpenPercent", "Frame 標準シャープの強さ", "Strength", 100.0, 200.0, 5.0, 0,
         "100% = Frame の最大。それより上は、このパネルからだけ。まだ見た目の確認が済んでいない",
         "100% = Frame's maximum. Above that is only available from this panel. Not yet checked by eye.",
         100.0, "%"},
    };
    return specs;
}

std::string paramsPath() {
    if (const char* env = std::getenv("BETTERFRAME_XP_PARAMS"); env && *env) return env;
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    if (xdg && *xdg) return std::string(xdg) + "/betterframe-xp/params.conf";
    const char* home = std::getenv("HOME");
    return std::string(home ? home : "/tmp") + "/.config/betterframe-xp/params.conf";
}

bool readParams(const std::string& path, std::map<std::string, double>& values) {
    std::ifstream in(path);
    if (!in) return false;
    std::string line, key;
    double v = 0;
    while (std::getline(in, line))
        if (parseLine(line, key, v)) values[key] = v;
    return true;
}

bool writeParams(const std::string& path, const std::map<std::string, double>& values) {
    std::vector<std::string> lines;
    std::set<std::string> written;
    {
        std::ifstream in(path);
        std::string line, key;
        double v = 0;
        while (std::getline(in, line)) {
            if (parseLine(line, key, v) && values.count(key)) {
                lines.push_back(key + " = " + format(values.at(key)));
                written.insert(key);
            } else {
                lines.push_back(line);
            }
        }
    }
    for (const auto& [key, v] : values)
        if (!written.count(key)) lines.push_back(key + " = " + format(v));

    const std::string tmp = path + ".panel.tmp";
    {
        std::ofstream out(tmp, std::ios::trunc);
        if (!out) return false;
        for (const auto& l : lines) out << l << '\n';
        if (!out) return false;
    }
    return std::rename(tmp.c_str(), path.c_str()) == 0;
}

std::string gazeRecordPath() {
    const std::string params = paramsPath();
    return params.substr(0, params.rfind('/') + 1) + "gaze-before.conf";
}

bool rememberFirstValue(const std::string& path, const std::string& key, double value) {
    std::map<std::string, double> values;
    readParams(path, values);  // 無いファイルは空として扱う
    if (values.count(key)) return true;
    values[key] = value;
    return writeParams(path, values);
}

HwSharpenStatus readHwSharpenStatus() {
    HwSharpenStatus s;
    const char* runtime = std::getenv("XDG_RUNTIME_DIR");
    if (!runtime || !*runtime) return s;
    std::map<std::string, double> v;
    if (!readParams(std::string(runtime) + "/betterframe-xp/hw-sharpen", v)) return s;
    auto get = [&](const char* k, double def) { return v.count(k) ? v[k] : def; };
    const double t = get("time", 0);
    s.valid = t > 0 && std::difftime(std::time(nullptr), static_cast<time_t>(t)) <= 3.0;
    s.target = static_cast<int>(std::lround(get("target", 100)));
    s.wanted = static_cast<int>(std::lround(get("wanted", 100)));
    s.applied = static_cast<int>(std::lround(get("applied", 100)));
    s.r = static_cast<int>(std::lround(get("r", -1)));
    s.g = static_cast<int>(std::lround(get("g", -1)));
    s.state = static_cast<int>(std::lround(get("state", 0)));
    s.reapplied = static_cast<int>(std::lround(get("reapplied", 0)));
    s.dpuErrors = static_cast<int>(std::lround(get("dpuErrors", 0)));
    s.pauseLeft = static_cast<int>(std::lround(get("pauseLeft", 0)));
    return s;
}

namespace {
std::string panelAlivePath() {
    const char* runtime = std::getenv("XDG_RUNTIME_DIR");
    if (!runtime || !*runtime) return "";
    return std::string(runtime) + "/betterframe-xp/panel-alive";
}
} // namespace

void writePanelAlive() {
    const std::string path = panelAlivePath();
    if (path.empty()) return;
    ::mkdir(path.substr(0, path.rfind('/')).c_str(), 0700);  // 既にあれば失敗するだけ
    const std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp, std::ios::trunc);
        if (!out) return;
        out << "time = " << static_cast<long long>(std::time(nullptr)) << '\n';
        if (!out) return;
    }
    std::rename(tmp.c_str(), path.c_str());
}

void removePanelAlive() {
    const std::string path = panelAlivePath();
    if (!path.empty()) std::remove(path.c_str());
}

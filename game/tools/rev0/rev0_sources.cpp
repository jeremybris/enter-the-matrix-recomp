// The hooks in src/game and config/game.toml name functions, instructions and globals of the USA Rev 1 default.xbe.
// The first USA release is the same game built earlier: the same code and data at other addresses. This writes a copy
// of each source file with every Rev 1 address replaced by the first release's, from config/rev0_map.txt, for the
// second executable (EnterTheMatrixRev0) to be built from. Comments and strings are left as they are, so comments in
// the copies still give Rev 1 addresses.
//
//   rev0_sources <map> <out dir> [--set key=value ...] <file>...
//
// An address is a hex literal (0x...), a function name (sub_XXXXXXXX) or the eight digits of one alone (00XXXXXX, for a
// macro to paste after sub_), whose value lies inside the Rev 1 image. One
// the map does not have stops the build: add it to the map (scripts/revmap.py finds it), or mark it "=" there when it
// is a plain number. --set replaces the value of a key of a .toml file (its [xbe] table: path, out, library).
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

// Rev 1: image base 0x10000, headers below 0x11000, last section ends below 0x3AA000
constexpr uint32_t kFirst = 0x11000, kEnd = 0x3AA000;

std::map<uint32_t, uint32_t> g_map;  // an address mapped to itself is a plain number
int g_errors = 0;

bool Hex(char c) { return std::isxdigit(static_cast<unsigned char>(c)) != 0; }
bool Word(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

bool LoadMap(const fs::path& path) {
    std::ifstream f(path);
    if (!f) return false;
    std::string line;
    while (std::getline(f, line)) {
        std::istringstream s(line.substr(0, line.find('#')));
        std::string from, to;
        if (!(s >> from >> to)) continue;
        const uint32_t a = uint32_t(std::stoul(from, nullptr, 16));
        g_map[a] = to == "=" ? a : uint32_t(std::stoul(to, nullptr, 16));
    }
    return !g_map.empty();
}

// the digits at text[at, end) as an address of the first release, in the same width and letter case
bool Translate(const std::string& text, size_t at, size_t end, const std::string& file, int line, std::string& out) {
    if (end - at > 8) return false;
    const uint32_t v = uint32_t(std::stoul(text.substr(at, end - at), nullptr, 16));
    if (v < kFirst || v >= kEnd) return false;
    auto it = g_map.find(v);
    if (it == g_map.end()) {
        std::fprintf(stderr, "%s(%d): 0x%X is not in the address map (config/rev0_map.txt)\n", file.c_str(), line, v);
        g_errors++;
        return false;
    }
    bool lower = false;
    for (size_t i = at; i < end; i++) lower |= text[i] >= 'a' && text[i] <= 'f';
    char buf[16];
    std::snprintf(buf, sizeof buf, lower ? "%0*x" : "%0*X", int(end - at), it->second);
    out = buf;
    return true;
}

std::string Convert(const std::string& text, const std::string& file, bool toml) {
    std::string out;
    out.reserve(text.size() + 64);
    int line = 1;
    size_t i = 0;
    const size_t n = text.size();
    auto copy_to = [&](size_t end) {
        for (; i < end && i < n; i++) {
            if (text[i] == '\n') line++;
            out += text[i];
        }
    };
    while (i < n) {
        const char c = text[i];
        // comments
        if (toml ? c == '#' : (c == '/' && i + 1 < n && text[i + 1] == '/')) {
            size_t end = text.find('\n', i);
            copy_to(end == std::string::npos ? n : end);
            continue;
        }
        if (!toml && c == '/' && i + 1 < n && text[i + 1] == '*') {
            size_t end = text.find("*/", i + 2);
            copy_to(end == std::string::npos ? n : end + 2);
            continue;
        }
        // strings and character literals (a toml string holds no address either)
        if (c == '"' || (!toml && c == '\'' && (i == 0 || !Hex(text[i - 1])))) {
            size_t end = i + 1;
            while (end < n && text[end] != c && text[end] != '\n') end += text[end] == '\\' ? 2 : 1;
            copy_to(end + 1);
            continue;
        }
        const bool start = i == 0 || !Word(text[i - 1]);
        // 0x...
        if (start && c == '0' && i + 2 < n && (text[i + 1] == 'x' || text[i + 1] == 'X') && Hex(text[i + 2])) {
            size_t end = i + 2;
            while (end < n && Hex(text[end])) end++;
            std::string to;
            if (Translate(text, i + 2, end, file, line, to)) {
                out += text.substr(i, 2) + to;
                i = end;
            } else {
                copy_to(end);
            }
            continue;
        }
        // sub_XXXXXXXX, also inside __imp__sub_XXXXXXXX
        if (text.compare(i, 4, "sub_") == 0 && i + 12 <= n) {
            size_t end = i + 4;
            while (end < n && Hex(text[end])) end++;
            std::string to;
            if (end == i + 12 && (end == n || !Word(text[end])) && Translate(text, i + 4, end, file, line, to)) {
                out += "sub_" + to;
                i = end;
                continue;
            }
        }
        // 00XXXXXX bare, the address a macro pastes after sub_: ETM_HUD(00128830, Zone)
        if (start && c == '0' && i + 8 <= n && text[i + 1] == '0') {
            size_t end = i;
            while (end < n && Hex(text[end])) end++;
            std::string to;
            if (end == i + 8 && (end == n || !Word(text[end])) && Translate(text, i, end, file, line, to)) {
                out += to;
                i = end;
                continue;
            }
        }
        // any other word in one piece, so digits inside a name are not read as a number
        if (Word(c)) {
            size_t end = i;
            while (end < n && Word(text[end]) && text.compare(end, 4, "sub_") != 0) end++;
            if (end == i) end = i + 1;
            copy_to(end);
            continue;
        }
        copy_to(i + 1);
    }
    return out;
}

// key = value of a toml file: the value replaced, a comment after it kept
void Set(std::string& text, const std::string& key, const std::string& value) {
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        size_t k = at;
        while (k < end && (text[k] == ' ' || text[k] == '\t')) k++;
        if (text.compare(k, key.size(), key) == 0) {
            size_t eq = k + key.size();
            while (eq < end && text[eq] == ' ') eq++;
            if (eq < end && text[eq] == '=') {
                size_t stop = text.find('#', eq);
                if (stop == std::string::npos || stop > end) stop = end;
                while (stop > eq + 1 && (text[stop - 1] == ' ' || text[stop - 1] == '\r')) stop--;
                text.replace(eq + 1, stop - eq - 1, " " + value);
                return;
            }
        }
        at = end + 1;
    }
    std::fprintf(stderr, "--set %s: no such key\n", key.c_str());
    g_errors++;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage: rev0_sources <map> <out dir> [--set key=value ...] <file>...\n");
        return 2;
    }
    if (!LoadMap(argv[1])) {
        std::fprintf(stderr, "%s: no address map\n", argv[1]);
        return 1;
    }
    const fs::path out_dir = argv[2];
    std::error_code ec;
    fs::create_directories(out_dir, ec);
    std::vector<std::pair<std::string, std::string>> sets;
    for (int a = 3; a < argc; a++) {
        std::string arg = argv[a];
        if (arg == "--set" && a + 1 < argc) {
            std::string kv = argv[++a];
            const size_t eq = kv.find('=');
            if (eq != std::string::npos) sets.emplace_back(kv.substr(0, eq), kv.substr(eq + 1));
            continue;
        }
        const fs::path in = arg;
        std::ifstream f(in, std::ios::binary);
        if (!f) {
            std::fprintf(stderr, "%s: cannot read\n", arg.c_str());
            return 1;
        }
        std::string text((std::istreambuf_iterator<char>(f)), {});
        const bool toml = in.extension() == ".toml";
        std::string converted = Convert(text, in.filename().string(), toml);
        if (toml)
            for (auto& [key, value] : sets) Set(converted, key, value);
        const fs::path to = out_dir / in.filename();
        std::ifstream old(to, std::ios::binary);
        if (old && std::string((std::istreambuf_iterator<char>(old)), {}) == converted) continue;
        old.close();
        std::ofstream(to, std::ios::binary).write(converted.data(), std::streamsize(converted.size()));
    }
    return g_errors ? 1 : 0;
}

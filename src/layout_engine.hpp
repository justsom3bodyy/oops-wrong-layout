#pragma once
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

struct OwlRule {
    std::string trigger;
    std::string replacement;
    bool realtime;
    bool case_sensitive;
};

struct LayoutMap {
    std::unordered_map<std::string, std::string> forward;
    std::unordered_map<std::string, std::string> reverse;
};

// user-defined replacement rules (loaded from owl.ini at startup)
inline std::vector<OwlRule> default_owl_rules() {
    return {
        { ";sig", "js3 made ts lol", true, false },
        { "-->", "→", true, true },
        { "-- ", "— ", true, true },
    };
}

// this shit loads a per-language keymap file from layouts/<pair>.map (e.g. layouts/en-ru.map)
inline LayoutMap load_layout_map(const std::string& path) {
    LayoutMap result;
    std::ifstream file(path);
    std::string line;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        auto eq = line.find('=');
        if (eq == std::string::npos || eq == 0) continue;
        std::string src = line.substr(0, eq);
        std::string dst = line.substr(eq + 1);
        result.forward[src] = dst;
        if (result.reverse.find(dst) == result.reverse.end()) {
            result.reverse[dst] = src;
        }
    }
    return result;
}

//extracts the next UTF-8 codepoint sequence so multi-byte layouts (ru/uk/be/de/fr) map cleanly
inline std::string next_utf8_char(const std::string& text, size_t& index) {
    unsigned char lead = static_cast<unsigned char>(text[index]);
    size_t len = 1;
    if ((lead & 0xE0) == 0xC0) len = 2;
    else if ((lead & 0xF0) == 0xE0) len = 3;
    else if ((lead & 0xF8) == 0xF0) len = 4;
    if (index + len > text.size()) len = 1;
    std::string ch = text.substr(index, len);
    index += len;
    return ch;
}

inline std::string convert_by_layout_map(const std::string& input, const LayoutMap& map, bool reverse_dir = false) {
    const auto& table = reverse_dir ? map.reverse : map.forward;
    std::string out;
    out.reserve(input.size() * 2);
    size_t i = 0;
    while (i < input.size()) {
        std::string ch = next_utf8_char(input, i);
        auto it = table.find(ch);
        out += (it != table.end()) ? it->second : ch;
    }
    return out;
}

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

inline void trim_cr(std::string& line) {
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) {
        line.pop_back();
    }
}

// loads a per-language keymap file from layouts/<pair>.map (e.g. layouts/en-ru.map)
inline LayoutMap load_layout_map(const std::string& path) {
    LayoutMap result;
    std::ifstream file(path);
    std::string line;
    while (std::getline(file, line)) {
        trim_cr(line);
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

// loads custom rules from the [rules] section of owl.ini
inline std::vector<OwlRule> load_rules_from_ini(const std::string& ini_path) {
    std::ifstream file(ini_path);
    if (!file.is_open()) return default_owl_rules();

    std::vector<OwlRule> loaded;
    std::string line;
    bool in_rules = false;
    while (std::getline(file, line)) {
        trim_cr(line);
        if (line.empty() || line[0] == '#') continue;
        if (line[0] == '[') {
            in_rules = (line == "[rules]");
            continue;
        }
        if (!in_rules) continue;
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string left = line.substr(0, eq);
        std::string replacement = line.substr(eq + 1);

        // parse mode|case|boundary|trigger
        std::vector<std::string> parts;
        std::stringstream ss(left);
        std::string item;
        while (std::getline(ss, item, '|')) {
            parts.push_back(item);
        }
        if (parts.size() >= 4) {
            loaded.push_back({
                parts[3],
                replacement,
                parts[0] == "realtime",
                parts[1] == "cs"
            });
        }
    }
    return loaded.empty() ? default_owl_rules() : loaded;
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

inline bool detect_reverse_direction(const std::string& input, const LayoutMap& map) {
    size_t fwd_hits = 0;
    size_t rev_hits = 0;
    size_t i = 0;
    while (i < input.size()) {
        std::string ch = next_utf8_char(input, i);
        bool in_fwd = map.forward.find(ch) != map.forward.end();
        bool in_rev = map.reverse.find(ch) != map.reverse.end();
        if (in_fwd && !in_rev) fwd_hits++;
        if (in_rev && !in_fwd) rev_hits++;
    }
    return rev_hits > fwd_hits;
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

inline std::string transform_text(
    const std::string& input,
    const std::vector<OwlRule>& rules,
    const LayoutMap& active_map
) {
    for (const auto& r : rules) {
        if (input == r.trigger) return r.replacement;
    }
    std::string out = input;
    for (const auto& r : rules) {
        if (r.trigger.empty()) continue;
        size_t pos = 0;
        while ((pos = out.find(r.trigger, pos)) != std::string::npos) {
            out.replace(pos, r.trigger.size(), r.replacement);
            pos += r.replacement.size();
        }
    }
    if (out != input) return out;

    bool reverse_dir = detect_reverse_direction(input, active_map);
    return convert_by_layout_map(input, active_map, reverse_dir);
}

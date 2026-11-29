#pragma once
#include <string>
#include <unordered_map>
#include <vector>

struct OwlRule {
    std::string trigger;
    std::string replacement;
    bool realtime;
    bool case_sensitive;
};

// user-defined replacement rules (loaded from owl.ini at startup; no hardcoded translation phrases (cuz no hardcode yay!))
inline std::vector<OwlRule> default_owl_rules() {
    return {
        { ";sig", "js3 made ts lol", true, false },
        { "-->", "→", true, true },
        { "-- ", "— ", true, true },
    };
}

// yeah i hope ill remake it soon, holy hardcode JCUKEN BLYAT
inline std::string convert_qwerty_to_jcuken(const std::string& input) {
    static const std::unordered_map<char, const char*> en_ru = {
        {'q',"й"}, {'w',"ц"}, {'e',"у"}, {'r',"к"}, {'t',"е"}, {'y',"н"}, {'u',"г"}, {'i',"ш"}, {'o',"щ"}, {'p',"з"},
        {'[',"х"}, {']',"ъ"}, {'a',"ф"}, {'s',"ы"}, {'d',"в"}, {'f',"а"}, {'g',"п"}, {'h',"р"}, {'j',"о"}, {'k',"л"},
        {'l',"д"}, {';',"ж"}, {'\'',"э"}, {'z',"я"}, {'x',"ч"}, {'c',"с"}, {'v',"м"}, {'b',"и"}, {'n',"т"}, {'m',"ь"},
        {',',"б"}, {'.',"ю"}, {'/',"."}, {'Q',"Й"}, {'W',"Ц"}, {'E',"У"}, {'R',"К"}, {'T',"Е"}, {'Y',"Н"}, {'U',"Г"},
        {'I',"Ш"}, {'O',"Щ"}, {'P',"З"}, {'{',"Х"}, {'}',"Ъ"}, {'A',"Ф"}, {'S',"Ы"}, {'D',"В"}, {'F',"А"}, {'G',"П"},
        {'H',"Р"}, {'J',"О"}, {'K',"Л"}, {'L',"Д"}, {':',"Ж"}, {'"',"Э"}, {'Z',"Я"}, {'X',"Ч"}, {'C',"С"}, {'V',"М"},
        {'B',"И"}, {'N',"Т"}, {'M',"Ь"}, {'<',"Б"}, {'>',"Ю"}, {'?',","}
    };
    std::string out;
    out.reserve(input.size() * 2);
    for (char ch : input) {
        auto it = en_ru.find(ch);
        out += (it != en_ru.end()) ? it->second : std::string(1, ch);
    }
    return out;
}

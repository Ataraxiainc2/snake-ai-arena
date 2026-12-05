#include "text.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace game {

namespace {

Lang current = Lang::EN;

const char* const SPANISH[][2] = {
    {"Aristotle", "Aristóteles"}, {"Plato", "Platón"}, {"Socrates", "Sócrates"}, {"Aquinas", "Tomás de Aquino"},
    {"Confucius", "Confucio"}, {"Laozi", "Lao-Tse"}, {"Epicurus", "Epicuro"}, {"Lucretius", "Lucrecio"},
    {"Marcus Aurelius", "Marco Aurelio"}, {"Seneca", "Séneca"}, {"Epictetus", "Epicteto"}, {"Plotinus", "Plotino"},
    {"Protagoras", "Protágoras"}, {"Parmenides", "Parménides"}, {"Empedocles", "Empédocles"},
    {"Anaximander", "Anaximandro"},
};

const char* const PORTUGUESE[][2] = {
    {"Aristotle", "Aristóteles"}, {"Plato", "Platão"}, {"Socrates", "Sócrates"}, {"Spinoza", "Espinosa"},
    {"Aquinas", "Tomás de Aquino"}, {"Confucius", "Confúcio"}, {"Laozi", "Lao-Tsé"}, {"Epicurus", "Epicuro"},
    {"Lucretius", "Lucrécio"}, {"Marcus Aurelius", "Marco Aurélio"}, {"Seneca", "Sêneca"}, {"Epictetus", "Epicteto"},
    {"Plotinus", "Plotino"}, {"Protagoras", "Protágoras"}, {"Gorgias", "Górgias"}, {"Parmenides", "Parmênides"},
    {"Empedocles", "Empédocles"}, {"Anaximander", "Anaximandro"},
};

}  // namespace

void setLang(const std::string& code) { current = code == "es" ? Lang::ES : code == "pt" ? Lang::PT : Lang::EN; }
Lang lang() { return current; }

const char* tr(const char* es, const char* en, const char* pt) {
    return current == Lang::ES ? es : current == Lang::PT ? pt : en;
}

std::string fmt(const std::string& pattern, std::initializer_list<std::string> values) {
    std::vector<std::string> v(values);
    std::string out;
    for (size_t i = 0; i < pattern.size(); i++) {
        if (pattern[i] == '%' && i + 1 < pattern.size() && pattern[i + 1] >= '1' && pattern[i + 1] <= '9') {
            size_t k = size_t(pattern[i + 1] - '1');
            if (k < v.size()) out += v[k];
            i++;
        } else {
            out += pattern[i];
        }
    }
    return out;
}

std::string num(long long v) {
    std::string digits = std::to_string(v < 0 ? -v : v);
    std::string out;
    const char* sep = current == Lang::EN ? "," : ".";
    for (size_t i = 0; i < digits.size(); i++) {
        if (i && (digits.size() - i) % 3 == 0) out += sep;
        out += digits[i];
    }
    return (v < 0 ? "-" : "") + out;
}

std::string counted(long long n, const Noun& noun) {
    bool one = n == 1;
    const char* word = tr(one ? noun.es1 : noun.es, one ? noun.en1 : noun.en, one ? noun.pt1 : noun.pt);
    return num(n) + " " + word;
}

std::string fixed(double v, int decimals) {
    char b[48];
    std::snprintf(b, sizeof b, "%.*f", decimals, v);
    std::string s = b;
    if (current != Lang::EN)
        for (char& c : s)
            if (c == '.') c = ',';
    return s;
}

std::string philosopher(const std::string& name) {
    if (current == Lang::ES)
        for (auto& p : SPANISH)
            if (name == p[0]) return p[1];
    if (current == Lang::PT)
        for (auto& p : PORTUGUESE)
            if (name == p[0]) return p[1];
    return name;
}

std::string speakable(const std::string& name) {
    size_t dash = name.find('-');
    bool provider = dash != std::string::npos && dash > 0 && name.substr(0, dash).find('_') == std::string::npos &&
                    dash + 1 < name.size() && ((name[dash + 1] >= 'A' && name[dash + 1] <= 'Z') || (name[dash + 1] >= 'a' && name[dash + 1] <= 'z'));
    std::string model = provider ? name.substr(dash + 1) : name;
    std::string out, word;
    auto flush = [&] {
        bool unknown = word.size() == 7 && (word == "UNKNOWN" || word == "Unknown" || word == "unknown");
        if (!word.empty() && !unknown) out += (out.empty() ? "" : " ") + word;
        word.clear();
    };
    for (char c : model) {
        if (c == '_' || c == '-' || c == ' ') flush();
        else word += c;
    }
    flush();
    return out.empty() ? name : out;
}

}  // namespace game

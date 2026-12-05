#include "text.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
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

thread_local bool voice = false;

const char* const MONTHS[3][12] = {
    {"enero", "febrero", "marzo", "abril", "mayo", "junio", "julio", "agosto", "septiembre", "octubre", "noviembre",
     "diciembre"},
    {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November",
     "December"},
    {"janeiro", "fevereiro", "março", "abril", "maio", "junho", "julho", "agosto", "setembro", "outubro", "novembro",
     "dezembro"},
};

bool digit(char c) { return c >= '0' && c <= '9'; }

// A day's number since 1970 (civil calendar), to tell today and yesterday apart.
long long dayNumber(int y, int m, int d) {
    y -= m <= 2;
    long long era = (y >= 0 ? y : y - 399) / 400;
    long long yoe = y - era * 400;
    long long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

// "5.5" -> "cinco punto cinco" (versions up to 99.99).
std::string versionWords(const std::string& v) {
    size_t dot = v.find('.');
    if (dot == std::string::npos || dot == 0 || dot + 1 >= v.size() || dot > 2 || v.size() - dot - 1 > 2) return v;
    for (size_t i = 0; i < v.size(); i++)
        if (i != dot && !digit(v[i])) return v;
    return numberWords(std::stoi(v.substr(0, dot))) + " " + tr("punto", "point", "ponto") + " " +
           numberWords(std::stoi(v.substr(dot + 1)));
}

}  // namespace

ForVoice::ForVoice() : was_(voice) { voice = true; }
ForVoice::~ForVoice() { voice = was_; }
bool forVoice() { return voice; }

std::string numberWords(int n) {
    static const char* const ES[] = {"cero", "uno", "dos", "tres", "cuatro", "cinco", "seis", "siete", "ocho", "nueve",
                                     "diez", "once", "doce", "trece", "catorce", "quince", "dieciséis", "diecisiete",
                                     "dieciocho", "diecinueve", "veinte", "veintiuno", "veintidós", "veintitrés",
                                     "veinticuatro", "veinticinco", "veintiséis", "veintisiete", "veintiocho", "veintinueve"};
    static const char* const ES_TENS[] = {"", "", "", "treinta", "cuarenta", "cincuenta", "sesenta", "setenta", "ochenta", "noventa"};
    static const char* const EN[] = {"zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine",
                                     "ten", "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen", "seventeen",
                                     "eighteen", "nineteen"};
    static const char* const EN_TENS[] = {"", "", "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"};
    static const char* const PT[] = {"zero", "um", "dois", "três", "quatro", "cinco", "seis", "sete", "oito", "nove",
                                     "dez", "onze", "doze", "treze", "catorze", "quinze", "dezesseis", "dezessete",
                                     "dezoito", "dezenove"};
    static const char* const PT_TENS[] = {"", "", "vinte", "trinta", "quarenta", "cinquenta", "sessenta", "setenta", "oitenta", "noventa"};
    if (n < 0 || n > 99) return std::to_string(n);
    const int tens = n / 10, unit = n % 10;
    switch (current) {
        case Lang::ES:
            if (n < 30) return ES[n];
            return std::string(ES_TENS[tens]) + (unit ? std::string(" y ") + ES[unit] : "");
        case Lang::PT:
            if (n < 20) return PT[n];
            return std::string(PT_TENS[tens]) + (unit ? std::string(" e ") + PT[unit] : "");
        default:
            if (n < 20) return EN[n];
            return std::string(EN_TENS[tens]) + (unit ? std::string("-") + EN[unit] : "");
    }
}

std::string percent(long long n) {
    return voice ? std::to_string(n) + " " + tr("por ciento", "percent", "por cento") : std::to_string(n) + " %";
}

std::string day(const std::string& iso) {
    if (iso.size() < 10 || !digit(iso[0]) || iso[4] != '-' || iso[7] != '-') return iso;
    const int y = std::atoi(iso.substr(0, 4).c_str()), m = std::atoi(iso.substr(5, 2).c_str()),
              d = std::atoi(iso.substr(8, 2).c_str());
    if (m < 1 || m > 12 || d < 1 || d > 31) return iso;
    const std::time_t t = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    const int year = local.tm_year + 1900;
    if (voice) {
        const long long ago = dayNumber(year, local.tm_mon + 1, local.tm_mday) - dayNumber(y, m, d);
        if (ago == 0) return tr("hoy", "today", "hoje");
        if (ago == 1) return tr("ayer", "yesterday", "ontem");
    }
    const char* month = MONTHS[int(current)][m - 1];
    const bool sameYear = voice && y == year;
    if (current == Lang::EN) return std::string(month) + " " + std::to_string(d) + (sameYear ? "" : ", " + std::to_string(y));
    return std::to_string(d) + " de " + month + (sameYear ? "" : " de " + std::to_string(y));
}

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
    if (voice && v >= 10000) {
        // aloud: rounded down, and said so
        const long long millions = v / 1000000, thousands = v / 1000;
        const bool exact = millions > 0 ? v % 1000000 == 0 : v % 1000 == 0;
        std::string amount;
        if (millions == 1) amount = tr("un millón", "a million", "um milhão");
        else if (millions > 1) amount = num(millions) + " " + tr("millones", "million", "milhões");
        else amount = std::to_string(thousands) + " " + tr("mil", "thousand", "mil");
        return exact ? amount : tr("más de ", "over ", "mais de ") + amount;
    }
    if (voice) return std::to_string(v);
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
    // "más de un millón de jugadas", "mais de 2 milhões de jogadas" (English needs no "of")
    const bool of = voice && n >= 1000000 && current != Lang::EN;
    return num(n) + (of ? " de " : " ") + word;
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
    if (out.empty()) return name;
    if (!voice) return out;
    // aloud: "Qwen3.8" -> "Qwen tres punto ocho"; parameter counts ("375B", "A23B") left out
    std::string spoken;
    size_t i = 0;
    while (i <= out.size()) {
        size_t end = out.find(' ', i);
        if (end == std::string::npos) end = out.size();
        std::string w = out.substr(i, end - i);
        i = end + 1;
        if (w.empty()) continue;
        const bool count = w.size() >= 2 && (w.back() == 'B' || w.back() == 'b') && digit(w[w.size() - 2]);
        if (count) continue;
        size_t split = 0;
        while (split < w.size() && !digit(w[split])) split++;
        std::string letters = w.substr(0, split), rest = w.substr(split);
        if (!rest.empty() && rest.find('.') != std::string::npos) w = (letters.empty() ? "" : letters + " ") + versionWords(rest);
        spoken += (spoken.empty() ? "" : " ") + w;
    }
    return spoken.empty() ? out : spoken;
}

}  // namespace game

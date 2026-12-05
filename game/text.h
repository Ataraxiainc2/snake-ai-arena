// The game speaks the app's language: Spanish, English or Portuguese.
#pragma once

#include <initializer_list>
#include <string>

namespace game {

enum class Lang { ES, EN, PT };

void setLang(const std::string& code);
Lang lang();
const char* tr(const char* es, const char* en, const char* pt);
// `pattern` with %1, %2... replaced by the values, in order.
std::string fmt(const std::string& pattern, std::initializer_list<std::string> values);
std::string num(long long v);  // 12,345 / 12.345, as the language writes it
std::string fixed(double v, int decimals);

// A learning snake's philosopher in the app's language (Platón, Platão, Plato).
std::string philosopher(const std::string& name);
// A tactic's file name as words: without the lab, underscores as spaces ("Claude Opus 5.5 High IAN").
std::string speakable(const std::string& name);

}  // namespace game

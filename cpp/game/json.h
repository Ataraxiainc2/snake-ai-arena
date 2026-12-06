// A small JSON reader and writer for the game's own files (settings, players, history) and the tactics manifest.
#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace game {

struct JsonMember;

struct Json {
    enum Type { NUL, BOOL, NUMBER, STRING, ARRAY, OBJECT } type = NUL;
    bool b = false;
    double n = 0;
    std::string s;
    std::vector<Json> a;
    std::vector<JsonMember> o;  // in file order

    const Json& operator[](const std::string& key) const;
    bool has(const std::string& key) const;
    std::string str(const std::string& key, const std::string& fallback = "") const;
    double num(const std::string& key, double fallback = 0) const;
    bool flag(const std::string& key, bool fallback = false) const;

    static Json parse(const std::string& text, bool* ok = nullptr);
    static Json object();
    Json& set(const std::string& key, Json v);
    Json& set(const std::string& key, const std::string& v);
    Json& set(const std::string& key, const char* v) { return set(key, std::string(v)); }
    Json& set(const std::string& key, double v);
    Json& set(const std::string& key, bool v);
    std::string dump(int indent = 1) const;
};

// One key and its value. Not a std::pair: GCC's std::pair asks whether Json can be built while Json is still being
// defined, and refuses.
struct JsonMember {
    std::string first;
    Json second;
};

// After JsonMember: building a Json needs its member type complete.
inline Json Json::object() {
    Json j;
    j.type = Json::OBJECT;
    return j;
}

Json jsonNumber(double v);
Json jsonString(const std::string& v);

std::string readFile(const std::string& path);
// Writes through a temporary file and a rename, so a crash never leaves half a file.
bool writeFile(const std::string& path, const std::string& data);

}  // namespace game

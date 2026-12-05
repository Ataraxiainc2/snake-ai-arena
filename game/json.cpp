#include "json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

namespace game {

namespace {

const Json NONE;

struct Parser {
    const std::string& t;
    size_t i = 0;
    bool ok = true;

    void space() {
        while (i < t.size() && (t[i] == ' ' || t[i] == '\n' || t[i] == '\r' || t[i] == '\t')) i++;
    }
    bool eat(char c) {
        space();
        if (i < t.size() && t[i] == c) {
            i++;
            return true;
        }
        return false;
    }
    std::string string() {
        std::string out;
        if (!eat('"')) {
            ok = false;
            return out;
        }
        while (i < t.size() && t[i] != '"') {
            char c = t[i++];
            if (c != '\\') {
                out += c;
                continue;
            }
            if (i >= t.size()) break;
            char e = t[i++];
            switch (e) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'u': {
                    unsigned cp = unsigned(std::strtoul(t.substr(i, 4).c_str(), nullptr, 16));
                    i += 4;
                    if (cp < 0x80) out += char(cp);
                    else if (cp < 0x800) { out += char(0xC0 | cp >> 6); out += char(0x80 | (cp & 0x3F)); }
                    else { out += char(0xE0 | cp >> 12); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
                    break;
                }
                default: out += e;
            }
        }
        if (i < t.size()) i++;
        else ok = false;
        return out;
    }
    Json value(int depth) {
        Json v;
        space();
        if (i >= t.size() || depth > 64) {
            ok = false;
            return v;
        }
        char c = t[i];
        if (c == '{') {
            i++;
            v.type = Json::OBJECT;
            if (eat('}')) return v;
            do {
                std::string k = string();
                if (!eat(':')) { ok = false; return v; }
                v.o.emplace_back(k, value(depth + 1));
            } while (ok && eat(','));
            if (!eat('}')) ok = false;
        } else if (c == '[') {
            i++;
            v.type = Json::ARRAY;
            if (eat(']')) return v;
            do v.a.push_back(value(depth + 1));
            while (ok && eat(','));
            if (!eat(']')) ok = false;
        } else if (c == '"') {
            v.type = Json::STRING;
            v.s = string();
        } else if (t.compare(i, 4, "true") == 0) {
            v.type = Json::BOOL; v.b = true; i += 4;
        } else if (t.compare(i, 5, "false") == 0) {
            v.type = Json::BOOL; i += 5;
        } else if (t.compare(i, 4, "null") == 0) {
            i += 4;
        } else {
            char* end = nullptr;
            v.type = Json::NUMBER;
            v.n = std::strtod(t.c_str() + i, &end);
            if (end == t.c_str() + i) ok = false;
            i = size_t(end - t.c_str());
        }
        return v;
    }
};

void quote(std::string& out, const std::string& s) {
    out += '"';
    for (char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\t': out += "\\t"; break;
            case '\r': out += "\\r"; break;
            default:
                if ((unsigned char)c < 0x20) {
                    char b[8];
                    std::snprintf(b, sizeof b, "\\u%04x", c);
                    out += b;
                } else out += c;
        }
    }
    out += '"';
}

void write(std::string& out, const Json& v, int indent, int level) {
    std::string pad = indent > 0 ? "\n" + std::string(size_t(indent * (level + 1)), ' ') : "";
    std::string end = indent > 0 ? "\n" + std::string(size_t(indent * level), ' ') : "";
    switch (v.type) {
        case Json::NUL: out += "null"; break;
        case Json::BOOL: out += v.b ? "true" : "false"; break;
        case Json::NUMBER: {
            char b[32];
            if (std::floor(v.n) == v.n && std::fabs(v.n) < 9e15) std::snprintf(b, sizeof b, "%.0f", v.n);
            else std::snprintf(b, sizeof b, "%.6g", v.n);
            out += b;
            break;
        }
        case Json::STRING: quote(out, v.s); break;
        case Json::ARRAY:
            out += '[';
            for (size_t k = 0; k < v.a.size(); k++) {
                out += k ? "," + pad : pad;
                write(out, v.a[k], indent, level + 1);
            }
            out += v.a.empty() ? "" : end;
            out += ']';
            break;
        case Json::OBJECT:
            out += '{';
            for (size_t k = 0; k < v.o.size(); k++) {
                out += k ? "," + pad : pad;
                quote(out, v.o[k].first);
                out += indent > 0 ? ": " : ":";
                write(out, v.o[k].second, indent, level + 1);
            }
            out += v.o.empty() ? "" : end;
            out += '}';
            break;
    }
}

}  // namespace

Json jsonNumber(double v) { Json j; j.type = Json::NUMBER; j.n = v; return j; }
Json jsonString(const std::string& v) { Json j; j.type = Json::STRING; j.s = v; return j; }

const Json& Json::operator[](const std::string& key) const {
    for (auto& kv : o)
        if (kv.first == key) return kv.second;
    return NONE;
}
bool Json::has(const std::string& key) const { return &(*this)[key] != &NONE; }
std::string Json::str(const std::string& key, const std::string& fallback) const {
    const Json& v = (*this)[key];
    return v.type == STRING ? v.s : fallback;
}
double Json::num(const std::string& key, double fallback) const {
    const Json& v = (*this)[key];
    return v.type == NUMBER ? v.n : fallback;
}
bool Json::flag(const std::string& key, bool fallback) const {
    const Json& v = (*this)[key];
    return v.type == BOOL ? v.b : fallback;
}

Json Json::parse(const std::string& text, bool* ok) {
    Parser p{text};
    Json v = p.value(0);
    p.space();
    bool good = p.ok && p.i == text.size();
    if (ok) *ok = good;
    return good ? v : Json();
}

Json& Json::set(const std::string& key, Json v) {
    type = OBJECT;
    for (auto& kv : o)
        if (kv.first == key) {
            kv.second = std::move(v);
            return *this;
        }
    o.emplace_back(key, std::move(v));
    return *this;
}
Json& Json::set(const std::string& key, const std::string& v) { return set(key, jsonString(v)); }
Json& Json::set(const std::string& key, double v) { return set(key, jsonNumber(v)); }
Json& Json::set(const std::string& key, bool v) {
    Json j;
    j.type = BOOL;
    j.b = v;
    return set(key, std::move(j));
}

std::string Json::dump(int indent) const {
    std::string out;
    write(out, *this, indent, 0);
    return out;
}

std::string readFile(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return {};
    std::string out;
    char buf[1 << 14];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    std::fclose(f);
    return out;
}

bool writeFile(const std::string& path, const std::string& data) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    std::string tmp = path + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = std::fclose(f) == 0 && ok;
    if (ok) std::filesystem::rename(tmp, path, ec);
    return ok && !ec;
}

}  // namespace game

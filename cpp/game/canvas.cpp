#include "canvas.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

namespace game {

namespace {

struct Glyph {
    uint32_t cp;
    int x, y, w, h;
    uint32_t offset;
};

struct Face {
    int size, advance;
    const Glyph* glyphs;
    int count;
    const uint8_t* pixels;
};

#include "font_data.inc"

const Face& face(Size s) { return FACES[int(s)]; }

const Glyph* find(const Face& f, uint32_t cp) {
    // ASCII sits first, in order
    if (cp >= 32 && cp < 127 && f.count > int(cp - 32) && f.glyphs[cp - 32].cp == cp) return &f.glyphs[cp - 32];
    for (int i = 0; i < f.count; i++)
        if (f.glyphs[i].cp == cp) return &f.glyphs[i];
    return nullptr;
}

inline uint32_t mix(uint32_t under, uint32_t over, int a) {
    if (a >= 255) return over;
    int r = int((under >> 16) & 0xFF), g = int((under >> 8) & 0xFF), b = int(under & 0xFF);
    int R = int((over >> 16) & 0xFF), G = int((over >> 8) & 0xFF), B = int(over & 0xFF);
    r += (R - r) * a / 255;
    g += (G - g) * a / 255;
    b += (B - b) * a / 255;
    return uint32_t(r) << 16 | uint32_t(g) << 8 | uint32_t(b);
}

}  // namespace

uint32_t nextChar(const std::string& s, size_t& i) {
    unsigned char c = (unsigned char)s[i++];
    if (c < 0x80) return c;
    int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
    uint32_t cp = c & (0x3F >> extra);
    for (int k = 0; k < extra && i < s.size(); k++) cp = cp << 6 | ((unsigned char)s[i++] & 0x3F);
    return cp;
}

int Canvas::length(const std::string& s) {
    int n = 0;
    for (size_t i = 0; i < s.size();) {
        nextChar(s, i);
        n++;
    }
    return n;
}

std::string clip(const std::string& s, int n) {
    if (Canvas::length(s) <= n) return s;
    std::string out;
    size_t i = 0;
    for (int k = 0; k < n - 1 && i < s.size(); k++) {
        size_t start = i;
        nextChar(s, i);
        out += s.substr(start, i - start);
    }
    return out + "\u2026";
}

uint32_t scale(uint32_t c, int percent) {
    int r = std::min(255, int((c >> 16) & 0xFF) * percent / 100);
    int g = std::min(255, int((c >> 8) & 0xFF) * percent / 100);
    int b = std::min(255, int(c & 0xFF) * percent / 100);
    return uint32_t(r) << 16 | uint32_t(g) << 8 | uint32_t(b);
}

int Canvas::lineHeight(Size size) { return face(size).size * 118 / 100; }
int Canvas::charWidth(Size size) { return face(size).advance; }
int Canvas::textWidth(const std::string& s, Size size) { return length(s) * face(size).advance; }

void Canvas::clear(uint32_t color) {
    for (int y = 0; y < h_; y++) std::fill(row(y), row(y) + w_, color);
}

void Canvas::fill(int x, int y, int w, int h, uint32_t color) {
    int x0 = std::max(0, x), y0 = std::max(0, y), x1 = std::min(w_, x + w), y1 = std::min(h_, y + h);
    for (int yy = y0; yy < y1; yy++) std::fill(row(yy) + x0, row(yy) + std::max(x0, x1), color);
}

void Canvas::blend(int x, int y, int w, int h, uint32_t color, int alpha) {
    int x0 = std::max(0, x), y0 = std::max(0, y), x1 = std::min(w_, x + w), y1 = std::min(h_, y + h);
    for (int yy = y0; yy < y1; yy++) {
        uint32_t* p = row(yy);
        for (int xx = x0; xx < x1; xx++) p[xx] = mix(p[xx], color, alpha);
    }
}

void Canvas::frame(int x, int y, int w, int h, int t, uint32_t color) {
    fill(x, y, w, t, color);
    fill(x, y + h - t, w, t, color);
    fill(x, y, t, h, color);
    fill(x + w - t, y, t, h, color);
}

void Canvas::ring(int cx, int cy, int r, int t, uint32_t color) {
    if (r <= 0 || t <= 0) return;
    const int inner = std::max(0, r - t);
    for (int dy = -r; dy <= r; dy++) {
        // on this row the band runs over |dx| from a to b
        const int yy = dy * dy;
        const int b = int(std::sqrt(double(r * r - yy)));
        const int a = yy < inner * inner ? int(std::ceil(std::sqrt(double(inner * inner - yy)))) : 0;
        if (a == 0) {
            fill(cx - b, cy + dy, 2 * b + 1, 1, color);
        } else if (a <= b) {
            fill(cx - b, cy + dy, b - a + 1, 1, color);
            fill(cx + a, cy + dy, b - a + 1, 1, color);
        }
    }
}

void Canvas::line(int x0, int y0, int x1, int y1, int t, uint32_t color) {
    int steps = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
    for (int i = 0; i <= steps; i++) {
        int x = steps ? x0 + (x1 - x0) * i / steps : x0;
        int y = steps ? y0 + (y1 - y0) * i / steps : y0;
        fill(x - t / 2, y - t / 2, t, t, color);
    }
}

void Canvas::glyph(int x, int y, uint32_t cp, uint32_t color, Size size, int alpha) {
    const Face& f = face(size);
    const Glyph* g = find(f, cp);
    if (!g) g = find(f, '?');
    if (!g || g->w == 0) return;
    const uint8_t* data = f.pixels + g->offset;
    for (int gy = 0; gy < g->h; gy++) {
        int yy = y + g->y + gy;
        if (yy < 0 || yy >= h_) continue;
        uint32_t* p = row(yy);
        for (int gx = 0; gx < g->w; gx++) {
            int xx = x + g->x + gx;
            if (xx < 0 || xx >= w_) continue;
            int k = gy * g->w + gx;
            int v = (data[k >> 1] >> ((k & 1) * 4)) & 0xF;
            if (v) p[xx] = mix(p[xx], color, v * 17 * alpha / 255);
        }
    }
}

int Canvas::text(int x, int y, const std::string& s, uint32_t color, Size size, Align align, int alpha, bool shadow) {
    int width = textWidth(s, size);
    if (align == Align::CENTER) x -= width / 2;
    else if (align == Align::RIGHT) x -= width;
    int adv = face(size).advance;
    int off = std::max(1, face(size).size / 14);
    for (int pass = shadow ? 0 : 1; pass < 2; pass++) {
        int pen = x;
        for (size_t i = 0; i < s.size();) {
            uint32_t cp = nextChar(s, i);
            if (pass == 0) glyph(pen + off, y + off, cp, 0, size, alpha / 2);
            else glyph(pen, y, cp, color, size, alpha);
            pen += adv;
        }
    }
    return width;
}

int Canvas::paragraph(int x, int y, int width, const std::string& s, uint32_t color, Size size, Align align, int alpha) {
    int perLine = std::max(1, width / charWidth(size));
    std::vector<std::string> lines;
    std::string cur, word;
    auto flushWord = [&] {
        if (word.empty()) return;
        if (!cur.empty() && length(cur) + 1 + length(word) > perLine) {
            lines.push_back(cur);
            cur.clear();
        }
        cur += (cur.empty() ? "" : " ") + word;
        word.clear();
    };
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == ' ') flushWord();
        else if (s[i] == '\n') {
            flushWord();
            lines.push_back(cur);
            cur.clear();
        } else word += s[i];
    }
    flushWord();
    if (!cur.empty()) lines.push_back(cur);
    int lh = lineHeight(size);
    int ax = align == Align::CENTER ? x + width / 2 : align == Align::RIGHT ? x + width : x;
    for (size_t i = 0; i < lines.size(); i++) text(ax, y + int(i) * lh, lines[i], color, size, align, alpha);
    return int(lines.size()) * lh;
}

}  // namespace game

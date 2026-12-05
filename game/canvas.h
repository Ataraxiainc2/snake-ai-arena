// Drawing into the console's frame: rectangles, see-through bands and text in the game's font (UTF-8, five sizes and
// the big digits of the 3-2-1). Colours are 0xRRGGBB; alpha 0-255.
#pragma once

#include <cstdint>
#include <string>

namespace game {

enum class Size { SMALL, TEXT, LARGE, TITLE, BIG, DIGITS };
enum class Align { LEFT, CENTER, RIGHT };

class Canvas {
public:
    Canvas(uint32_t* pixels, int width, int height, int stride) : px_(pixels), w_(width), h_(height), stride_(stride) {}

    int width() const { return w_; }
    int height() const { return h_; }
    uint32_t* row(int y) { return px_ + size_t(y) * size_t(stride_); }

    void clear(uint32_t color);
    void fill(int x, int y, int w, int h, uint32_t color);
    void blend(int x, int y, int w, int h, uint32_t color, int alpha);
    void frame(int x, int y, int w, int h, int thickness, uint32_t color);
    // A circle's band: outer radius r, `thickness` pixels inward, centred on (cx, cy).
    void ring(int cx, int cy, int r, int thickness, uint32_t color);
    void line(int x0, int y0, int x1, int y1, int thickness, uint32_t color);

    // Draws one line of text with its top at y; returns its width. A shadow keeps it readable on any colour.
    int text(int x, int y, const std::string& s, uint32_t color, Size size, Align align = Align::LEFT, int alpha = 255,
             bool shadow = true);
    // Text wrapped to `width`; returns the height used.
    int paragraph(int x, int y, int width, const std::string& s, uint32_t color, Size size, Align align = Align::LEFT,
                  int alpha = 255);

    static int lineHeight(Size size);
    static int charWidth(Size size);
    static int textWidth(const std::string& s, Size size);
    // Characters (not bytes) in a UTF-8 string.
    static int length(const std::string& s);

private:
    void glyph(int x, int y, uint32_t cp, uint32_t color, Size size, int alpha);
    uint32_t* px_;
    int w_, h_, stride_;
};

// Decodes one UTF-8 character at s[i] and moves i past it.
uint32_t nextChar(const std::string& s, size_t& i);
// The first n characters of s, or s with "…" when longer.
std::string clip(const std::string& s, int n);

uint32_t scale(uint32_t color, int percent);

}  // namespace game

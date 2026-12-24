#pragma once
// A picture in memory and what the launcher draws into it: antialiased
// shapes, text in the launcher's own fonts, and pictures. No service of the
// console's is used, so it draws the same on a PC (switch/launcher/host).
#include <cstdint>
#include <string>
#include <vector>

namespace ui
{
    struct Color
    {
        uint8_t r = 0, g = 0, b = 0;
    };

    struct Point
    {
        float x = 0, y = 0;
    };

    // Red in the lowest byte, as the console's RGBA8888 is.
    inline uint32_t Pack(Color c, uint32_t a = 255) { return c.r | uint32_t(c.g) << 8 | uint32_t(c.b) << 16 | a << 24; }
    inline float Clamp(float v, float low = 0, float high = 1) { return v < low ? low : v > high ? high : v; }
    inline float Mix(float a, float b, float t) { return a + (b - a) * t; }
    Color Mix(Color a, Color b, float t);

    struct Picture
    {
        int width = 0, height = 0;
        std::vector<uint32_t> pixels;
        void Make(int w, int h, uint32_t fill = 0) { width = w; height = h; pixels.assign(size_t(w) * size_t(h), fill); }
        uint32_t* Row(int y) { return pixels.data() + size_t(y) * size_t(width); }
        const uint32_t* Row(int y) const { return pixels.data() + size_t(y) * size_t(width); }
    };

    enum class Font { Title, Label, Body, Strong };
    enum class Align { Left, Center, Right };

    class Canvas
    {
    public:
        explicit Canvas(Picture& target) : to(target) {}

        void Rect(float x, float y, float w, float h, Color color, float alpha = 1);
        // Between two opacities, from the top to the bottom.
        void Shade(int x, int y, int w, int h, Color color, float top, float bottom);
        // A convex shape, its corners in order.
        void Shape(const std::vector<Point>& points, Color color, float alpha = 1);
        void Line(float x0, float y0, float x1, float y1, float width, Color color, float alpha = 1);
        void Outline(const std::vector<Point>& points, float width, Color color, float alpha = 1);
        void Disc(float x, float y, float radius, Color color, float alpha = 1);
        void Ring(float x, float y, float radius, float width, Color color, float alpha = 1, float turn = 1);
        // A soft round light, added to what is there.
        void Glow(float x, float y, float radius, Color color, float alpha);

        // `y` is the line's top; `spacing` is added after each letter. Returns
        // the width.
        float Text(Font font, float size, float x, float y, const std::string& text, Color color, float alpha = 1,
                   Align align = Align::Left, float spacing = 0);
        static float Width(Font font, float size, const std::string& text, float spacing = 0);
        static std::vector<std::string> Wrap(Font font, float size, float width, const std::string& text);
        // The text cut with an ellipsis where it is wider than `width`.
        static std::string Fit(Font font, float size, float width, const std::string& text);

        // `back` with `front` over it, each from its own column (which may lie
        // between two), into a panel with its lower right corner cut off.
        // `life`: 1 as they are, 0 grey and dark.
        void Panel(const Picture& back, float backFrom, const Picture& front, float frontFrom, int x, int y, int w, int h,
                   int cut, float life);

        Picture& Target() { return to; }

    private:
        void Blend(int x, int y, Color color, uint32_t alpha256);
        Picture& to;
    };

    // The corners of a panel with its lower right corner cut off, `out` larger
    // on every side.
    std::vector<Point> CutPanel(float x, float y, float w, float h, float cut, float out = 0);
}

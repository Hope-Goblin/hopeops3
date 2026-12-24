#include "canvas.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "third_party/stb/stb_truetype.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

// The fonts, in the program itself (fonts.S).
extern "C" const unsigned char font_title[], font_label[], font_body[], font_strong[];

namespace ui
{
    Color Mix(Color a, Color b, float t)
    {
        t = Clamp(t);
        return { uint8_t(Mix(float(a.r), float(b.r), t) + 0.5f), uint8_t(Mix(float(a.g), float(b.g), t) + 0.5f),
                 uint8_t(Mix(float(a.b), float(b.b), t) + 0.5f) };
    }

    namespace
    {
        // a: 0 to 256.
        inline uint32_t Over(uint32_t under, uint32_t over, uint32_t a)
        {
            const uint32_t keep = 256 - a;
            const uint32_t rb = ((under & 0xFF00FF) * keep + (over & 0xFF00FF) * a) >> 8 & 0xFF00FF;
            const uint32_t g = ((under & 0x00FF00) * keep + (over & 0x00FF00) * a) >> 8 & 0x00FF00;
            return 0xFF000000u | rb | g;
        }

        struct Face
        {
            stbtt_fontinfo info{};
            int ascent = 0, descent = 0, gap = 0;
        };

        const Face& FaceOf(Font font)
        {
            static Face faces[4];
            static const bool ready = [] {
                const unsigned char* const files[] = { font_title, font_label, font_body, font_strong };
                for (int i = 0; i < 4; i++)
                {
                    stbtt_InitFont(&faces[i].info, files[i], 0);
                    stbtt_GetFontVMetrics(&faces[i].info, &faces[i].ascent, &faces[i].descent, &faces[i].gap);
                }
                return true;
            }();
            (void)ready;
            return faces[int(font)];
        }

        struct Glyph
        {
            int index = 0, width = 0, height = 0, left = 0, top = 0;
            float advance = 0;
            std::vector<uint8_t> ink;
        };

        // Kept for good: the launcher uses few sizes, and few letters of each.
        const Glyph& GlyphOf(Font font, float size, int letter, int shift)
        {
            static std::map<std::tuple<int, int, int, int>, Glyph> kept;
            auto [at, fresh] = kept.try_emplace({ int(font), int(size * 4), letter, shift });
            Glyph& glyph = at->second;
            if (!fresh) return glyph;
            const Face& face = FaceOf(font);
            const float scale = stbtt_ScaleForMappingEmToPixels(&face.info, size);
            glyph.index = stbtt_FindGlyphIndex(&face.info, letter);
            int advance = 0, bearing = 0;
            stbtt_GetGlyphHMetrics(&face.info, glyph.index, &advance, &bearing);
            glyph.advance = float(advance) * scale;
            int x0, y0, x1, y1;
            const float part = float(shift) / 4;
            stbtt_GetGlyphBitmapBoxSubpixel(&face.info, glyph.index, scale, scale, part, 0, &x0, &y0, &x1, &y1);
            glyph.left = x0;
            glyph.top = y0;
            glyph.width = x1 - x0;
            glyph.height = y1 - y0;
            if (glyph.width > 0 && glyph.height > 0)
            {
                glyph.ink.resize(size_t(glyph.width) * size_t(glyph.height));
                stbtt_MakeGlyphBitmapSubpixel(&face.info, glyph.ink.data(), glyph.width, glyph.height, glyph.width, scale,
                                              scale, part, 0, glyph.index);
            }
            return glyph;
        }

        // The letters of a UTF-8 text.
        std::vector<int> Letters(const std::string& text)
        {
            std::vector<int> out;
            for (size_t i = 0; i < text.size();)
            {
                const uint8_t c = uint8_t(text[i]);
                const int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
                int letter = more == 3 ? c & 7 : more == 2 ? c & 15 : more == 1 ? c & 31 : c;
                for (int k = 1; k <= more && i + size_t(k) < text.size(); k++) letter = letter << 6 | (text[i + size_t(k)] & 63);
                out.push_back(letter);
                i += size_t(more) + 1;
            }
            return out;
        }
    }

    void Canvas::Blend(int x, int y, Color color, uint32_t a)
    {
        if (x < 0 || y < 0 || x >= to.width || y >= to.height || !a) return;
        uint32_t& p = to.Row(y)[x];
        p = Over(p, Pack(color), a);
    }

    void Canvas::Rect(float x, float y, float w, float h, Color color, float alpha)
    {
        const int x0 = std::max(0, int(std::lround(x))), y0 = std::max(0, int(std::lround(y)));
        const int x1 = std::min(to.width, int(std::lround(x + w))), y1 = std::min(to.height, int(std::lround(y + h)));
        const uint32_t a = uint32_t(Clamp(alpha) * 256 + 0.5f), packed = Pack(color);
        for (int row = y0; row < y1; row++)
        {
            uint32_t* const p = to.Row(row);
            if (a == 256) std::fill(p + x0, p + std::max(x0, x1), packed);
            else for (int i = x0; i < x1; i++) p[i] = Over(p[i], packed, a);
        }
    }

    void Canvas::Shade(int x, int y, int w, int h, Color color, float top, float bottom)
    {
        const uint32_t packed = Pack(color);
        for (int row = std::max(0, y); row < std::min(to.height, y + h); row++)
        {
            const uint32_t a = uint32_t(Clamp(Mix(top, bottom, float(row - y) / float(std::max(1, h - 1)))) * 256);
            uint32_t* const p = to.Row(row);
            for (int i = std::max(0, x); i < std::min(to.width, x + w); i++) p[i] = Over(p[i], packed, a);
        }
    }

    void Canvas::Shape(const std::vector<Point>& points, Color color, float alpha)
    {
        if (points.size() < 3) return;
        float top = 1e9f, bottom = -1e9f, left = 1e9f, right = -1e9f;
        for (const Point& p : points)
        {
            top = std::min(top, p.y);
            bottom = std::max(bottom, p.y);
            left = std::min(left, p.x);
            right = std::max(right, p.x);
        }
        const int y0 = std::max(0, int(std::floor(top))), y1 = std::min(to.height - 1, int(std::ceil(bottom)));
        const int x0 = std::max(0, int(std::floor(left))), x1 = std::min(to.width - 1, int(std::ceil(right)));
        if (x0 > x1) return;
        constexpr int kLines = 4;
        static std::vector<float> cover;
        for (int y = y0; y <= y1; y++)
        {
            cover.assign(size_t(x1 - x0 + 2), 0);
            bool any = false;
            for (int k = 0; k < kLines; k++)
            {
                const float at = float(y) + (float(k) + 0.5f) / kLines;
                float a = 1e9f, b = -1e9f;
                for (size_t i = 0; i < points.size(); i++)
                {
                    const Point &p = points[i], &q = points[(i + 1) % points.size()];
                    if ((p.y <= at) == (q.y <= at)) continue;
                    const float x = p.x + (at - p.y) / (q.y - p.y) * (q.x - p.x);
                    a = std::min(a, x);
                    b = std::max(b, x);
                }
                a = std::max(a, float(x0));
                b = std::min(b, float(x1 + 1));
                if (a >= b) continue;
                any = true;
                const int first = int(a), last = std::min(int(b), x1);
                for (int x = first; x <= last; x++)
                    cover[size_t(x - x0)] += (std::min(b, float(x + 1)) - std::max(a, float(x))) / kLines;
            }
            if (!any) continue;
            for (int x = x0; x <= x1; x++)
                if (const float c = cover[size_t(x - x0)]; c > 0) Blend(x, y, color, uint32_t(Clamp(c * alpha) * 256 + 0.5f));
        }
    }

    void Canvas::Line(float x0, float y0, float x1, float y1, float width, Color color, float alpha)
    {
        const float dx = x1 - x0, dy = y1 - y0, length = std::sqrt(dx * dx + dy * dy);
        if (length < 1e-3f) return;
        const float nx = -dy / length * width / 2, ny = dx / length * width / 2;
        Shape({ { x0 + nx, y0 + ny }, { x1 + nx, y1 + ny }, { x1 - nx, y1 - ny }, { x0 - nx, y0 - ny } }, color, alpha);
    }

    void Canvas::Outline(const std::vector<Point>& points, float width, Color color, float alpha)
    {
        // Each side a shape of its own that meets its neighbours at the corners'
        // bisectors, so that nothing is drawn over twice.
        const size_t n = points.size();
        std::vector<Point> in(n);
        for (size_t i = 0; i < n; i++)
        {
            const Point &a = points[(i + n - 1) % n], &b = points[i], &c = points[(i + 1) % n];
            auto normal = [](Point p, Point q) {
                const float dx = q.x - p.x, dy = q.y - p.y, l = std::max(1e-3f, std::sqrt(dx * dx + dy * dy));
                return Point{ -dy / l, dx / l };
            };
            const Point u = normal(a, b), v = normal(b, c);
            const float k = width / std::max(0.2f, 1 + u.x * v.x + u.y * v.y);
            in[i] = { b.x + (u.x + v.x) * k, b.y + (u.y + v.y) * k };
        }
        for (size_t i = 0; i < n; i++)
        {
            const size_t j = (i + 1) % n;
            Shape({ points[i], points[j], in[j], in[i] }, color, alpha);
        }
    }

    void Canvas::Disc(float cx, float cy, float radius, Color color, float alpha)
    {
        for (int y = int(cy - radius) - 1; y <= int(cy + radius) + 1; y++)
            for (int x = int(cx - radius) - 1; x <= int(cx + radius) + 1; x++)
            {
                const float dx = float(x) + 0.5f - cx, dy = float(y) + 0.5f - cy;
                Blend(x, y, color, uint32_t(Clamp(radius + 0.5f - std::sqrt(dx * dx + dy * dy)) * alpha * 256));
            }
    }

    void Canvas::Ring(float cx, float cy, float radius, float width, Color color, float alpha, float turn)
    {
        const float outer = radius + width / 2;
        for (int y = int(cy - outer) - 1; y <= int(cy + outer) + 1; y++)
            for (int x = int(cx - outer) - 1; x <= int(cx + outer) + 1; x++)
            {
                const float dx = float(x) + 0.5f - cx, dy = float(y) + 0.5f - cy;
                const float c = Clamp(width / 2 + 0.5f - std::fabs(std::sqrt(dx * dx + dy * dy) - radius));
                if (c <= 0) continue;
                if (turn < 1)
                {
                    float at = std::atan2(dx, -dy) / 6.2831853f;
                    if (at < 0) at += 1;
                    if (at > turn) continue;
                }
                Blend(x, y, color, uint32_t(c * alpha * 256));
            }
    }

    void Canvas::Glow(float cx, float cy, float radius, Color color, float alpha)
    {
        const int x0 = std::max(0, int(cx - radius)), x1 = std::min(to.width - 1, int(cx + radius) + 1);
        for (int y = std::max(0, int(cy - radius)); y <= std::min(to.height - 1, int(cy + radius) + 1); y++)
        {
            uint32_t* const p = to.Row(y);
            for (int x = x0; x <= x1; x++)
            {
                const float dx = float(x) + 0.5f - cx, dy = float(y) + 0.5f - cy;
                const float d = 1 - (dx * dx + dy * dy) / (radius * radius);
                if (d <= 0) continue;
                const uint32_t a = uint32_t(d * d * alpha * 256), under = p[x];
                p[x] = 0xFF000000u | std::min(255u, (under & 255) + (color.r * a >> 8)) |
                       std::min(255u, (under >> 8 & 255) + (color.g * a >> 8)) << 8 |
                       std::min(255u, (under >> 16 & 255) + (color.b * a >> 8)) << 16;
            }
        }
    }

    float Canvas::Width(Font font, float size, const std::string& text, float spacing)
    {
        const Face& face = FaceOf(font);
        const float scale = stbtt_ScaleForMappingEmToPixels(&face.info, size);
        float width = 0;
        int before = 0;
        for (const int letter : Letters(text))
        {
            const Glyph& glyph = GlyphOf(font, size, letter, 0);
            if (before) width += float(stbtt_GetGlyphKernAdvance(&face.info, before, glyph.index)) * scale;
            width += glyph.advance + spacing;
            before = glyph.index;
        }
        return width > 0 ? width - spacing : 0;
    }

    float Canvas::Text(Font font, float size, float x, float y, const std::string& text, Color color, float alpha, Align align,
                       float spacing)
    {
        const float width = Width(font, size, text, spacing);
        if (align == Align::Center) x -= width / 2;
        if (align == Align::Right) x -= width;
        const Face& face = FaceOf(font);
        const float scale = stbtt_ScaleForMappingEmToPixels(&face.info, size);
        const int line = int(std::lround(y + float(face.ascent) * scale));
        const uint32_t a = uint32_t(Clamp(alpha) * 256 + 0.5f);
        int before = 0;
        for (const int letter : Letters(text))
        {
            const int index = GlyphOf(font, size, letter, 0).index;
            if (before) x += float(stbtt_GetGlyphKernAdvance(&face.info, before, index)) * scale;
            before = index;
            const float whole = std::floor(x);
            const Glyph& glyph = GlyphOf(font, size, letter, int((x - whole) * 4) & 3);
            for (int row = 0; row < glyph.height; row++)
                for (int column = 0; column < glyph.width; column++)
                    if (const uint32_t ink = glyph.ink[size_t(row * glyph.width + column)])
                        Blend(int(whole) + glyph.left + column, line + glyph.top + row, color, (ink + (ink >> 7)) * a >> 8);
            x += glyph.advance + spacing;
        }
        return width;
    }

    std::vector<std::string> Canvas::Wrap(Font font, float size, float width, const std::string& text)
    {
        std::vector<std::string> lines;
        std::string line;
        for (size_t at = 0; at < text.size();)
        {
            size_t end = text.find(' ', at);
            if (end == std::string::npos) end = text.size();
            const std::string word = text.substr(at, end - at);
            const std::string longer = line.empty() ? word : line + " " + word;
            if (!line.empty() && Width(font, size, longer) > width)
            {
                lines.push_back(line);
                line = word;
            }
            else line = longer;
            at = end + 1;
        }
        if (!line.empty()) lines.push_back(line);
        return lines;
    }

    std::string Canvas::Fit(Font font, float size, float width, const std::string& text)
    {
        if (Width(font, size, text) <= width) return text;
        std::string cut = text;
        while (!cut.empty() && Width(font, size, cut + "\xE2\x80\xA6") > width) cut.pop_back();
        while (!cut.empty() && cut.back() == ' ') cut.pop_back();
        return cut + "\xE2\x80\xA6";
    }

    void Canvas::Panel(const Picture& back, float backFrom, const Picture& front, float frontFrom, int x, int y, int w, int h,
                       int cut, float life)
    {
        const uint32_t light = uint32_t(Mix(0.40f, 1.0f, life) * 256), colour = uint32_t(Mix(0.30f, 1.0f, life) * 256);
        const int back0 = int(backFrom), front0 = int(frontFrom);
        const uint32_t backPart = uint32_t((backFrom - float(back0)) * 256), frontPart = uint32_t((frontFrom - float(front0)) * 256);
        // Between two pixels, all four parts.
        auto between = [](uint32_t a, uint32_t b, uint32_t t) {
            const uint32_t s = 256 - t;
            return (((a & 0xFF00FF) * s + (b & 0xFF00FF) * t) >> 8 & 0xFF00FF) |
                   ((((a >> 8) & 0xFF00FF) * s + ((b >> 8) & 0xFF00FF) * t) & 0xFF00FF00);
        };
        for (int row = 0; row < h; row++)
        {
            if (y + row < 0 || y + row >= to.height || row >= back.height || row >= front.height) continue;
            const int right = w - std::max(0, row - (h - cut));
            uint32_t* const p = to.Row(y + row) + x;
            const uint32_t* const b = back.Row(row) + back0;
            const uint32_t* const f = front.Row(row) + front0;
            for (int i = 0; i < right; i++)
            {
                const uint32_t under = between(b[i], b[i + 1], backPart), over = between(f[i], f[i + 1], frontPart);
                // The front's colours are already times their opacity.
                const uint32_t keep = 256 - (over >> 24) - (over >> 31);
                uint32_t r = ((under & 255) * keep >> 8) + (over & 255), g = ((under >> 8 & 255) * keep >> 8) + (over >> 8 & 255),
                         blue = ((under >> 16 & 255) * keep >> 8) + (over >> 16 & 255);
                const uint32_t grey = (r * 77 + g * 150 + blue * 29) >> 8;
                r = (grey * (256 - colour) + r * colour) * light >> 16;
                g = (grey * (256 - colour) + g * colour) * light >> 16;
                blue = (grey * (256 - colour) + blue * colour) * light >> 16;
                p[i] = 0xFF000000u | std::min(255u, r) | std::min(255u, g) << 8 | std::min(255u, blue) << 16;
            }
        }
    }

    std::vector<Point> CutPanel(float x, float y, float w, float h, float cut, float out)
    {
        const float c = cut + out * 0.586f;    // the slanted side as far out as the others
        return { { x - out, y - out }, { x + w + out, y - out }, { x + w + out, y + h + out - c },
                 { x + w + out - c, y + h + out }, { x - out, y + h + out } };
    }
}

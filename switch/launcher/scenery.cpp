#include "scenery.h"

#include <algorithm>
#include <cmath>

namespace
{
    using ui::Clamp;
    using ui::Color;
    using ui::Mix;
    using ui::Picture;

    uint32_t Hash(uint32_t x, uint32_t y, uint32_t seed)
    {
        uint32_t h = x * 374761393u + y * 668265263u + seed * 2246822519u;
        h = (h ^ h >> 13) * 1274126177u;
        return h ^ h >> 16;
    }
    float Unit(uint32_t x, uint32_t y, uint32_t seed) { return float(Hash(x, y, seed) & 0xFFFF) / 65535.0f; }

    // Smooth noise, 0 to 1.
    float Noise(float x, float y, uint32_t seed)
    {
        const float fx = std::floor(x), fy = std::floor(y);
        const uint32_t ix = uint32_t(int(fx)), iy = uint32_t(int(fy));
        float u = x - fx, v = y - fy;
        u = u * u * (3 - 2 * u);
        v = v * v * (3 - 2 * v);
        return Mix(Mix(Unit(ix, iy, seed), Unit(ix + 1, iy, seed), u), Mix(Unit(ix, iy + 1, seed), Unit(ix + 1, iy + 1, seed), u), v);
    }
    float Smoke(float x, float y, uint32_t seed)
    {
        return Noise(x, y, seed) * 0.53f + Noise(x * 2.1f, y * 2.1f, seed + 1) * 0.27f + Noise(x * 4.3f, y * 4.3f, seed + 2) * 0.13f +
               Noise(x * 8.7f, y * 8.7f, seed + 3) * 0.07f;
    }

    struct Light
    {
        float r = 0, g = 0, b = 0;
        Light() = default;
        Light(float r, float g, float b) : r(r), g(g), b(b) {}
        Light operator+(const Light& o) const { return { r + o.r, g + o.g, b + o.b }; }
        Light operator*(float k) const { return { r * k, g * k, b * k }; }
    };
    Light Between(const Light& a, const Light& b, float t) { return a * (1 - t) + b * t; }

    // A little noise under the last bit, so that a long slope of colour shows
    // no steps.
    uint32_t Store(const Light& l, int x, int y, float opacity = 1)
    {
        const float d = Unit(uint32_t(x), uint32_t(y), 77) - 0.5f;
        auto byte = [&](float v) { return uint32_t(Clamp(v * opacity * 255 + d + 0.5f, 0, 255)); };
        return byte(l.r) | byte(l.g) << 8 | byte(l.b) << 16 | uint32_t(Clamp(opacity) * 255 + 0.5f) << 24;
    }

    // The near pictures are drawn on black with their opacity kept apart, then
    // put together: a shape's alpha is what it covers.
    void Join(Picture& out, const Picture& colour, const Picture& cover)
    {
        for (size_t i = 0; i < out.pixels.size(); i++)
        {
            const uint32_t a = cover.pixels[i] & 255, c = colour.pixels[i];
            auto part = [&](int shift) { return ((c >> shift & 255) * a / 255) << shift; };
            out.pixels[i] = part(0) | part(8) | part(16) | a << 24;
        }
    }

    // The lower part of a panel goes dark, for the words on it.
    void Footing(Picture& front, int height, const Light& tint)
    {
        for (int y = 0; y < height; y++)
        {
            const float a = 0.88f * std::pow(Clamp((float(y) / float(height) - 0.42f) / 0.5f), 1.5f);
            if (a <= 0) continue;
            uint32_t* const row = front.Row(y);
            for (int x = 0; x < front.width; x++)
            {
                const uint32_t p = row[x];
                auto part = [&](int shift, float t) { return uint32_t(float(p >> shift & 255) * (1 - a) + t * 255 * a) << shift; };
                const float under = float(p >> 24) / 255;
                row[x] = part(0, tint.r) | part(8, tint.g) | part(16, tint.b) | uint32_t((under + (1 - under) * a) * 255) << 24;
            }
        }
    }

    struct Tree
    {
        ui::Canvas& colour;
        ui::Canvas& cover;
        uint32_t seed;
        Color bark;
        uint32_t drawn = 0;

        void Branch(float x, float y, float angle, float length, float width, int depth)
        {
            const uint32_t me = drawn++;
            // A limb is three pieces, each a little off the last one's line.
            for (int i = 0; i < 3; i++)
            {
                angle += (Unit(me, uint32_t(i), seed) - 0.5f) * 0.34f;
                const float nx = x + std::sin(angle) * length / 3, ny = y - std::cos(angle) * length / 3;
                const float next = width * (depth ? 0.86f : 0.6f);
                const float px = std::cos(angle), py = std::sin(angle);
                const std::vector<ui::Point> limb = { { x - px * width / 2, y - py * width / 2 }, { x + px * width / 2, y + py * width / 2 },
                                                      { nx + px * next / 2, ny + py * next / 2 }, { nx - px * next / 2, ny - py * next / 2 } };
                colour.Shape(limb, bark);
                cover.Shape(limb, { 255, 255, 255 });
                x = nx;
                y = ny;
                width = next;
                if (depth && i < 2 && Unit(me, 40 + uint32_t(i), seed) < 0.62f)
                    Branch(x, y, angle + (Unit(me, 50 + uint32_t(i), seed) < 0.5f ? -1 : 1) * (0.5f + Unit(me, 60 + uint32_t(i), seed) * 0.6f),
                           length * 0.56f, width * 0.5f, depth - 1);
            }
            if (!depth) return;
            const float spread = 0.32f + Unit(me, 9, seed) * 0.35f;
            Branch(x, y, angle - spread, length * 0.72f, width * 0.72f, depth - 1);
            Branch(x, y, angle + spread * 0.9f, length * 0.68f, width * 0.66f, depth - 1);
        }
    };
}

void scenery::Backdrop(Picture& out, int width, int height)
{
    out.Make(width, height);
    for (int y = 0; y < height; y++)
    {
        const float v = float(y) / float(height);
        for (int x = 0; x < width; x++)
        {
            const float u = float(x) / float(width);
            Light l = Between({ 0.050f, 0.053f, 0.060f }, { 0.018f, 0.018f, 0.021f }, v);
            const float warm = std::exp(-((u - 0.86f) * (u - 0.86f) * 3.2f + (v - 1.08f) * (v - 1.08f) * 5.5f));
            const float cold = std::exp(-((u - 0.05f) * (u - 0.05f) * 5.0f + (v + 0.05f) * (v + 0.05f) * 7.0f));
            const float smoke = Smoke(u * 5.2f, v * 3.4f, 5);
            l = l + Light(0.30f, 0.105f, 0.020f) * (warm * (0.35f + smoke * 0.85f)) + Light(0.045f, 0.060f, 0.075f) * (cold * (0.5f + smoke));
            // Slanted hairlines, only in the corners away from the words.
            const int slant = (x + y) % 14;
            if (slant < 1) l = l * (1 + 0.55f * Clamp(warm * 1.5f + cold * 0.8f));
            const float edge = std::max(std::fabs(u - 0.5f), std::fabs(v - 0.5f)) * 2;
            out.Row(y)[x] = Store(l * (1 - 0.35f * edge * edge * edge), x, y);
        }
    }
}

void scenery::City(Picture& far, Picture& near, int width, int height)
{
    width += kDrift;
    far.Make(width, height);
    const float w = float(width), h = float(height);
    // The sky, a band of light at the foot of it, and two searchlights.
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++)
        {
            const float u = float(x) / w, v = float(y) / h;
            const float smoke = Smoke(u * 6 + v * 1.5f, v * 5, 21);
            Light l = Between({ 0.030f, 0.052f, 0.078f }, { 0.20f, 0.27f, 0.32f }, Clamp(v * 1.5f));
            l = l * (0.55f + smoke * 0.95f);
            const float low = std::exp(-(v - 0.66f) * (v - 0.66f) * 24) * std::exp(-(u - 0.64f) * (u - 0.64f) * 5);
            l = l + Light(0.95f, 0.46f, 0.15f) * (low * 0.85f * (0.6f + smoke * 0.7f));
            const float beams[2][3] = { { 0.27f, -0.30f, 0.030f }, { 0.83f, 0.24f, 0.024f } };
            for (const auto& beam : beams)
            {
                const float up = 0.72f - v;
                if (up <= 0) continue;
                const float across = std::fabs(u - beam[0] - beam[1] * up) / (beam[2] * (0.25f + up * 2.2f));
                l = l + Light(0.50f, 0.66f, 0.74f) * (std::exp(-across * across * 2) * 0.24f * Clamp(1.15f - up * 1.1f) * (0.5f + smoke));
            }
            far.Row(y)[x] = Store(l, x, y);
        }
    // Three rows of buildings in the haze, the last in the near picture.
    Picture colour, cover;
    colour.Make(width, height, 0xFF000000u);
    cover.Make(width, height, 0xFF000000u);
    ui::Canvas distant(far), front(colour), mask(cover);
    for (int layer = 0; layer < 3; layer++)
    {
        const bool last = layer == 2;
        const Color wall = layer == 0 ? Color{ 47, 60, 69 } : layer == 1 ? Color{ 25, 34, 41 } : Color{ 9, 13, 17 };
        const float ground = h * (layer == 0 ? 0.74f : layer == 1 ? 0.84f : 1.0f);
        float x = -20;
        for (uint32_t i = 0; x < w; i++)
        {
            const float wide = (last ? 78.0f : layer ? 54.0f : 34.0f) * (0.6f + Unit(i, 1, 300 + uint32_t(layer)) * 0.95f);
            const float rise = Unit(i, 2, 300 + uint32_t(layer));
            const float tall = h * ((last ? 0.24f : layer ? 0.20f : 0.17f) + rise * rise * (last ? 0.34f : layer ? 0.42f : 0.40f));
            const float top = ground - tall;
            auto block = [&](float bx, float by, float bw, float bh) {
                if (last) { front.Rect(bx, by, bw, bh, wall); mask.Rect(bx, by, bw, bh, { 255, 255, 255 }); }
                else distant.Rect(bx, by, bw, bh, wall);
            };
            block(x, top, wide, h - top);
            if (Unit(i, 3, 300) < 0.5f) block(x + wide * 0.2f, top - 14 - 16 * rise, wide * 0.5f, 40);
            if (Unit(i, 4, 300 + uint32_t(layer)) < 0.32f)
            {
                block(x + wide * 0.45f, top - 62, last ? 4.0f : 2.0f, 70);
                if (last) { front.Disc(x + wide * 0.45f + 2, top - 62, 3, { 255, 80, 40 }); mask.Disc(x + wide * 0.45f + 2, top - 62, 3, { 255, 255, 255 }); }
            }
            // Windows, few of them lit.
            const float step = last ? 11.0f : layer ? 8.0f : 6.0f, pane = last ? 3.0f : 2.0f;
            const float foot = last ? std::min(ground, h * 0.70f) : ground;     // none behind the words
            uint32_t n = 0;
            for (float wy = top + 12; wy < foot - 6; wy += step * 1.25f)
                for (float wx = x + 8; wx < x + wide - 8; wx += step, n++)
                {
                    const float lit = Unit(n, i, 900 + uint32_t(layer));
                    if (lit > (last ? 0.16f : 0.20f)) continue;
                    const Color glow = lit < 0.09f ? Color{ 255, 176, 92 } : Color{ 150, 196, 214 };
                    (last ? front : distant).Rect(wx, wy, pane, pane * 1.5f, glow, last ? 0.62f : layer ? 0.5f : 0.3f);
                }
            x += wide + (Unit(i, 5, 300) < 0.3f ? 9.0f : 1.0f);
        }
        // Haze between one row and the next.
        if (!last) distant.Shade(0, int(h * 0.45f), width, int(h * 0.55f), { 96, 104, 104 }, 0, layer ? 0.42f : 0.34f);
    }
    near.Make(width, height);
    Join(near, colour, cover);
    Footing(near, height, { 0.012f, 0.016f, 0.020f });
}

void scenery::Woods(Picture& far, Picture& near, int width, int height)
{
    width += kDrift;
    far.Make(width, height);
    const float w = float(width), h = float(height);
    const float moonX = w * 0.66f, moonY = h * 0.34f, moon = h * 0.225f;
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++)
        {
            const float u = float(x) / w, v = float(y) / h;
            const float dx = float(x) - moonX, dy = float(y) - moonY, d = std::sqrt(dx * dx + dy * dy) / moon;
            const float cloud = Smoke(u * 5, v * 9, 41);
            Light l = Light(0.115f, 0.026f, 0.014f) * (0.5f + v * 0.9f) * (0.45f + cloud);
            l = l + Light(0.85f, 0.21f, 0.055f) * (0.50f / (0.6f + d * d * 0.75f)) * (0.35f + cloud * 0.8f);
            if (d < 1.02f)
            {
                const float round = std::sqrt(std::max(0.0f, 1 - d * d));
                const float marks = Smoke(dx / moon * 2.3f + 9, dy / moon * 2.3f + 4, 63);
                const Light face = Light(1.0f, 0.43f, 0.17f) * (0.48f + 0.40f * round) * (0.62f + 0.62f * marks);
                const float behind = Clamp((cloud - 0.50f) * 3.4f);     // a bank of cloud across it
                l = Between(l, Between(face, l, behind * 0.8f), Clamp((1.0f - d) * moon * 0.7f));
            }
            far.Row(y)[x] = Store(l, x, y);
        }
    ui::Canvas distant(far);
    {
        // The far trees, two rows deep, their feet in the mist.
        Picture unused;
        unused.Make(width, height);
        ui::Canvas none(unused);
        for (int layer = 0; layer < 2; layer++)
        {
            const Color bark = layer ? Color{ 42, 14, 9 } : Color{ 82, 25, 13 };
            for (uint32_t i = 0; i < (layer ? 9u : 14u); i++)
            {
                Tree tree{ distant, none, 500 + uint32_t(layer) * 50 + i, bark };
                const float x = w * (float(i) + Unit(i, 1, 700 + uint32_t(layer))) / (layer ? 9.0f : 14.0f);
                tree.Branch(x, h * (layer ? 1.02f : 0.90f), (Unit(i, 2, 700) - 0.5f) * 0.2f, h * (layer ? 0.27f : 0.20f) * (0.8f + 0.4f * Unit(i, 3, 700)),
                            layer ? 11.0f : 6.0f, 4);
            }
            for (int y = int(h * 0.44f); y < height; y++)
                for (int x = 0; x < width; x++)
                {
                    const float v = float(y) / h, mist = Smoke(float(x) / w * 7 + float(layer) * 3, v * 10, 81 + uint32_t(layer));
                    const float a = Clamp((v - 0.44f) * 1.9f) * (0.20f + mist * 0.85f);
                    uint32_t& p = far.Row(y)[x];
                    const Light under(float(p & 255) / 255, float(p >> 8 & 255) / 255, float(p >> 16 & 255) / 255);
                    p = Store(Between(under, layer ? Light(0.30f, 0.080f, 0.032f) : Light(0.46f, 0.125f, 0.045f), Clamp(a, 0, 0.88f)), x, y);
                }
        }
    }
    Picture colour, cover;
    colour.Make(width, height, 0xFF000000u);
    cover.Make(width, height, 0xFF000000u);
    ui::Canvas front(colour), mask(cover);
    const float trees[][4] = { { 0.055f, 0.30f, 34, 0.05f }, { 0.245f, 0.22f, 17, -0.08f }, { 0.965f, 0.29f, 30, -0.10f }, { 0.80f, 0.17f, 12, 0.10f } };
    for (uint32_t i = 0; i < 4; i++)
    {
        Tree tree{ front, mask, 640 + i * 7, { 8, 4, 4 } };
        tree.Branch(w * trees[i][0], h * 1.02f, trees[i][3], h * trees[i][1] * 1.28f, trees[i][2], 5);
    }
    // Eyes in the mist, in pairs.
    const float eyes[][3] = { { 0.385f, 0.640f, 1.0f }, { 0.475f, 0.585f, 0.62f }, { 0.560f, 0.665f, 1.15f }, { 0.715f, 0.610f, 0.75f }, { 0.150f, 0.600f, 0.7f } };
    for (const auto& pair : eyes)
        for (int side = -1; side <= 1; side += 2)
        {
            const float ex = w * pair[0] + float(side) * 6.5f * pair[2], ey = h * pair[1] + float(side) * pair[2];
            distant.Glow(ex, ey, 17 * pair[2], { 255, 150, 40 }, 0.55f);
            distant.Disc(ex, ey, 2.3f * pair[2], { 255, 236, 170 });
        }
    near.Make(width, height);
    Join(near, colour, cover);
    Footing(near, height, { 0.024f, 0.010f, 0.008f });
}

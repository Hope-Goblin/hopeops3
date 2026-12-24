// The Homebrew Menu icon (switch/icon.jpg), out of the launcher's own scenery: writes a 1024x1024 PPM to its argument.
#include "../scenery.h"
#include <algorithm>
#include <cstdio>
using namespace ui;
int main(int argc, char** argv)
{
    if (argc < 2)
        return 1;
    constexpr int S = 1024;
    Picture f, n, o;
    scenery::Woods(f, n, S * 852 / 480, S);
    o.Make(S, S);
    Canvas c(o);
    const int x0 = int(S * 852 / 480 * 0.66f) - S / 2 - 20;
    Picture a, b;
    a.Make(S + 2, S);
    b.Make(S + 2, S);
    for (int y = 0; y < S; y++)
        for (int x = 0; x < S + 2; x++)
        {
            int sx = std::min(x + x0, f.width - 1);
            a.Row(y)[x] = f.Row(y)[sx];
            b.Row(y)[x] = n.Row(y)[sx];
        }
    c.Panel(a, 0, b, 0, 0, 0, S, S, 0, 1);
    auto P = [&](float x, float y) { return Point{x, y}; };
    const float m = 300, k = S / 2 - m / 2, t = 610;
    c.Shape({P(k, t), P(k + m * 0.77f, t), P(k + m, t + m * 0.23f), P(k + m, t + m), P(k, t + m)}, {255, 122, 26});
    c.Shape({P(k + m * .23f, t + m * .65f), P(k + m * .65f, t + m * .23f), P(k + m * .77f, t + m * .35f),
             P(k + m * .35f, t + m * .77f)},
            {13, 13, 15});
    FILE* o2 = fopen(argv[1], "wb");
    fprintf(o2, "P6 %d %d 255\n", S, S);
    for (auto p : o.pixels)
        fwrite(&p, 3, 1, o2);
    fclose(o2);
}

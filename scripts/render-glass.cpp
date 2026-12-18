// Rebuild the shared nine-slice hover texture from the repository root:
// c++ -std=c++20 scripts/render-glass.cpp -o builds/render-glass $(pkg-config --cflags --libs Qt6Gui)
// builds/render-glass
#include <QImage>
#include <algorithm>
#include <cmath>
#include <random>

int main()
{
    // Fade to transparent inside the outline. Qt draws the rounded edge at screen scale.
    constexpr int w = 54, h = 36, radius = 8;
    QImage tile(w, h, QImage::Format_ARGB32);
    std::mt19937 grain(51);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const double u = std::min(x, w - 1 - x) + 0.5;
            const double v = std::min(y, h - 1 - y) + 0.5;
            const double dx = radius - u, dy = radius - v;
            const double depth = dx > 0 && dy > 0 ? radius - std::hypot(dx, dy) : std::min(u, v);
            const double coverage = std::clamp(depth - 0.5, 0., 1.);
            const double frost = 1. + grain() % 8 + (y < 9 ? (9 - y) * 0.5 : 0.);
            const int alpha = std::lround(coverage * frost);
            tile.setPixel(x, y, qRgba(255, 245, 232, alpha));
        }
    }
    return tile.save("assets/button-glass.png") ? 0 : 1;
}

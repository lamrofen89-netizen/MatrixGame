// Blue pictograms for the robot mode buttons, in the style of the touch sticks.
// Licensed under GPLv2 or any later version; see LICENSE.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
// Include after the renderer header that declares Matrix::Render::overlayStrip.

namespace ButtonIcons {

struct Point2 { float x, y; };
struct Stroke { const Point2* points; std::size_t count; };
template <std::size_t N>
constexpr Stroke stroke(const Point2 (&p)[N]) { return {p, N}; }

inline constexpr Point2 Attack0[] = {{-0.170f, 0.200f}, {-0.170f, -0.220f}, {-0.110f, -0.410f}, {0.000f, -0.560f}, {0.110f, -0.410f}, {0.170f, -0.220f}, {0.170f, 0.200f}, {-0.170f, 0.200f}};
inline constexpr Point2 Attack1[] = {{-0.170f, 0.060f}, {0.170f, 0.060f}};
inline constexpr Point2 Attack2[] = {{-0.110f, 0.320f}, {-0.110f, 0.500f}};
inline constexpr Point2 Attack3[] = {{0.000f, 0.320f}, {0.000f, 0.580f}};
inline constexpr Point2 Attack4[] = {{0.110f, 0.320f}, {0.110f, 0.500f}};
inline constexpr Stroke AttackStrokes[] = {stroke(Attack0), stroke(Attack1), stroke(Attack2), stroke(Attack3), stroke(Attack4)};
inline constexpr Point2 AutoFire0[] = {{0.000f, -0.420f}, {0.082f, -0.412f}, {0.161f, -0.388f}, {0.233f, -0.349f}, {0.297f, -0.297f}, {0.349f, -0.233f}, {0.388f, -0.161f}, {0.412f, -0.082f}, {0.420f, -0.000f}, {0.412f, 0.082f}, {0.388f, 0.161f}, {0.349f, 0.233f}, {0.297f, 0.297f}, {0.233f, 0.349f}, {0.161f, 0.388f}, {0.082f, 0.412f}, {0.000f, 0.420f}, {-0.082f, 0.412f}, {-0.161f, 0.388f}, {-0.233f, 0.349f}, {-0.297f, 0.297f}, {-0.349f, 0.233f}, {-0.388f, 0.161f}, {-0.412f, 0.082f}, {-0.420f, 0.000f}, {-0.412f, -0.082f}, {-0.388f, -0.161f}, {-0.349f, -0.233f}, {-0.297f, -0.297f}, {-0.233f, -0.349f}, {-0.161f, -0.388f}, {-0.082f, -0.412f}, {-0.000f, -0.420f}};
inline constexpr Point2 AutoFire1[] = {{0.000f, -0.620f}, {0.000f, -0.420f}};
inline constexpr Point2 AutoFire2[] = {{0.000f, 0.420f}, {0.000f, 0.620f}};
inline constexpr Point2 AutoFire3[] = {{-0.620f, 0.000f}, {-0.420f, 0.000f}};
inline constexpr Point2 AutoFire4[] = {{0.420f, 0.000f}, {0.620f, 0.000f}};
inline constexpr Point2 AutoFire5[] = {{-0.180f, 0.200f}, {0.000f, -0.220f}, {0.180f, 0.200f}};
inline constexpr Point2 AutoFire6[] = {{-0.100f, 0.040f}, {0.100f, 0.040f}};
inline constexpr Stroke AutoFireStrokes[] = {stroke(AutoFire0), stroke(AutoFire1), stroke(AutoFire2), stroke(AutoFire3), stroke(AutoFire4), stroke(AutoFire5), stroke(AutoFire6)};
inline constexpr Point2 Victory0[] = {{-0.280f, -0.440f}, {0.280f, -0.440f}, {0.260f, -0.140f}, {0.160f, 0.050f}, {0.000f, 0.120f}, {-0.160f, 0.050f}, {-0.260f, -0.140f}, {-0.280f, -0.440f}};
inline constexpr Point2 Victory1[] = {{-0.280f, -0.340f}, {-0.460f, -0.340f}, {-0.440f, -0.140f}, {-0.230f, -0.040f}};
inline constexpr Point2 Victory2[] = {{0.280f, -0.340f}, {0.460f, -0.340f}, {0.440f, -0.140f}, {0.230f, -0.040f}};
inline constexpr Point2 Victory3[] = {{0.000f, 0.120f}, {0.000f, 0.340f}};
inline constexpr Point2 Victory4[] = {{-0.220f, 0.460f}, {-0.160f, 0.340f}, {0.160f, 0.340f}, {0.220f, 0.460f}, {-0.220f, 0.460f}};
inline constexpr Stroke VictoryStrokes[] = {stroke(Victory0), stroke(Victory1), stroke(Victory2), stroke(Victory3), stroke(Victory4)};

enum class Icon { Attack, AutoFire, Victory };

inline void disc(float cx, float cy, float inner, float outer, DWORD color) {
    constexpr int segments = 40;
    D3DXVECTOR4 v[2 * (segments + 1)];
    for (int i = 0; i <= segments; ++i) {
        const float a = 6.2831853f * i / segments, x = std::sin(a), y = -std::cos(a);
        v[2 * i] = {cx + x * inner, cy + y * inner, 0, 1};
        v[2 * i + 1] = {cx + x * outer, cy + y * outer, 0, 1};
    }
    Matrix::Render::overlayStrip(v, 2 * (segments + 1), color);
}

// cx, cy are screen pixels; radius is in dp; active means pressed or switched on.
inline void draw(Icon icon, float cx, float cy, float radius, float dp, bool active) {
    const float r = radius * dp, half = .04f * r;
    disc(cx, cy, 0, r, active ? 0xa0308494 : 0x6605222c);
    disc(cx, cy, r - 2 * dp, r, active ? 0xffc7fbff : 0xca71ddee);
    const DWORD color = active ? 0xffffffff : 0xff71ddee;

    const Stroke* strokes = AttackStrokes;
    std::size_t count = std::size(AttackStrokes);
    if (icon == Icon::AutoFire) { strokes = AutoFireStrokes; count = std::size(AutoFireStrokes); }
    if (icon == Icon::Victory) { strokes = VictoryStrokes; count = std::size(VictoryStrokes); }

    for (std::size_t s = 0; s < count; ++s) {
        const Point2* p = strokes[s].points;
        for (std::size_t i = 0; i + 1 < strokes[s].count; ++i) {
            const float ax = cx + p[i].x * r, ay = cy + p[i].y * r;
            const float bx = cx + p[i + 1].x * r, by = cy + p[i + 1].y * r;
            const float len = std::max(.001f, std::hypot(bx - ax, by - ay));
            const float nx = -(by - ay) / len * half, ny = (bx - ax) / len * half;
            const D3DXVECTOR4 quad[4] = {{ax + nx, ay + ny, 0, 1}, {ax - nx, ay - ny, 0, 1},
                                         {bx + nx, by + ny, 0, 1}, {bx - nx, by - ny, 0, 1}};
            Matrix::Render::overlayStrip(quad, 4, color);
        }
        for (std::size_t i = 0; i < strokes[s].count; ++i)  // round joints and ends
            disc(cx + p[i].x * r, cy + p[i].y * r, 0, half, color);
    }
}

}  // namespace ButtonIcons

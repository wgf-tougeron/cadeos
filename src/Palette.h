// Colors of "Set random colors": a fixed palette, the same colors in the same
// order every time (deterministic), cycled when there are more shapes.
// The first 21 are those of cfdmsh's SetRandomColors (Salome scripts, its
// near-white and near-black made light and dark gray); the
// others were computed once (tools/make_palette.py: farthest-point sampling in CIELAB from an RGB
// grid, near-black / near-white left out) and are fixed here: each one is as
// far as possible from all the previous ones, so contrast stays high.
#pragma once

#include <cstdint>

namespace palette {

constexpr uint32_t kColors[] = {
    0xff0000, 0x0000ff, 0x00ff00, 0x00ffff, 0xff0080, 0xff8000, 0xffff00, 0xc8c8c8,
    0x404040, 0xff00ff, 0xff8080, 0x80ff80, 0x0080ff, 0xffff80, 0xff80ff, 0x80ffff,
    0x8000ff, 0x00ff80, 0x8080ff, 0x80ff00, 0x808080, 0x005500, 0x772266, 0x774400,
    0x33bbff, 0x88bb77, 0xdd99cc, 0x004477, 0x880022, 0x8800aa, 0xffbb77, 0x77aa00,
    0xeebb00, 0x008877, 0x0044ee, 0x777711, 0x223399, 0xee2244, 0xff00bb, 0xbb4411,
    0x00dd99, 0x995566, 0x334422, 0x00bb00, 0x119933, 0xaaaaff, 0xddaa99, 0xdd5599,
    0xbb7700, 0x77bbcc, 0x9966bb, 0xddddaa, 0x116677, 0xbbee33, 0xcc55ff, 0x7777aa,
    0xaa0088, 0x554455, 0xbbbb55, 0x998855, 0x0077cc, 0xff8855, 0xbbbbdd, 0x663322,
};
constexpr int kCount = sizeof(kColors) / sizeof(kColors[0]);

/// The i-th color (0xRRGGBB), cycling.
inline uint32_t color(int i) { return kColors[((i % kCount) + kCount) % kCount]; }

}  // namespace palette

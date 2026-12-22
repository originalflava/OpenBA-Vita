#pragma once
// ============================================================================
// src/ext/scene_scale/scene_scale_math.h -- the sizes of ext.scene_scale (NOT RETAIL, no engine types)
// ============================================================================
// Pure arithmetic (tests/unit/ext_scene_scale_test.cpp): the size of the 3D view for a frame and a percent,
// and a viewport or scissor of the frame moved into it.

#include <algorithm>
#include <cstdint>

namespace Ext {
namespace SceneScale {

struct Size {
    int32_t width = 0;
    int32_t height = 0;
};

// `percent` of the frame along each axis; 67 stands for two thirds, which keeps 960x544's shape (640x363).
// The frame's own size at 100 or more, and never below 1x1.
inline Size SceneSize(int32_t width, int32_t height, int32_t percent) {
    if (percent >= 100 || width <= 0 || height <= 0) return { width, height };
    const double scale = percent == 67 ? 2.0 / 3.0 : std::max(percent, 1) / 100.0;
    return { std::max(1, static_cast<int32_t>(width * scale + 0.5)),
             std::max(1, static_cast<int32_t>(height * scale + 0.5)) };
}

// ext.scene_scale_auto: the size for the next frames, from measurements of the GPU's time a frame for the
// picture's pixels and for its triangles. A smaller picture helps the pixels only, so it shrinks when they are
// what is slow, and grows when they would fit at the full percent. Two measurements in a row decide each time.
class AutoScale {
public:
    static constexpr float kSlowMs = 38.0f;   // the pixels alone miss 30 frames a second, with something over
    static constexpr float kFitMs  = 28.0f;   // ...and would hold them at the larger size
    static constexpr int   kInARow = 2;

    // One measurement, taken while the picture was drawn at Percent(from, least).
    void Measured(float pixelMs, float triangleMs, int32_t from, int32_t least) {
        bool turn = false;
        if (!_low) {
            turn = pixelMs > kSlowMs && pixelMs > triangleMs;
        } else {
            const float larger = static_cast<float>(from) / static_cast<float>(std::max(least, 1));
            turn = pixelMs * larger * larger < kFitMs;
        }
        _count = turn ? _count + 1 : 0;
        if (_count < kInARow) return;
        _low = !_low;
        _count = 0;
    }
    // The percent to draw at: `least` while low, never more than `from`; `least` 0 = never lowered.
    int32_t Percent(int32_t from, int32_t least) const {
        if (least <= 0 || !_low) return from;
        return std::min(from, least);
    }

private:
    bool _low = false;
    int  _count = 0;
};

// One axis of a scissor [from, to) of a frame `full` wide, in a scene `scene` wide: rounded outwards, so no
// pixel the full-size scissor touched is cut.
inline void ScaleSpan(int32_t* from, int32_t* to, int32_t full, int32_t scene) {
    if (full <= 0) return;
    const int64_t a = static_cast<int64_t>(*from) * scene;
    const int64_t b = static_cast<int64_t>(*to) * scene;
    *from = static_cast<int32_t>(a / full);
    *to = static_cast<int32_t>((b + full - 1) / full);
}

}  // namespace SceneScale
}  // namespace Ext

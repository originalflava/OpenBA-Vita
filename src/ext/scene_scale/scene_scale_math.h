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

// ext.scene_scale_auto: the size for the next frames, from measurements of the GPU's time a frame. Only the 3D
// view's own pixels change with its size: the reflection, the shadows, the interface and the triangles stay as
// they are, so the time at another size is theirs plus the view's, scaled. The size goes one step down while the
// pixels miss their budget and one step up when they would keep it at the larger size. The triangles are worked
// at the same time as the pixels: while they are what is slow, the pixels have as long. Two measurements in a
// row decide each step.
class AutoScale {
public:
    static constexpr float   kSlowMs = 33.0f;    // 30 frames a second
    static constexpr float   kFitMs  = 29.0f;    // ...with something over, for a step up
    static constexpr int     kInARow = 2;
    static constexpr int32_t kMiddle = 67;       // the step between the chosen percent and the least

    // One measurement, taken while the picture was drawn at Percent(from, least): all pixels, the view's alone,
    // the triangles.
    void Measured(float pixelMs, float viewMs, float triangleMs, int32_t from, int32_t least) {
        const int32_t now = Percent(from, least);
        const float rest = std::max(pixelMs - viewMs, 0.0f);
        int turn = 0;
        if (pixelMs > std::max(kSlowMs, triangleMs) && StepPercent(_step + 1, from, least) < now) {
            turn = 1;
        } else if (_step > 0) {
            const float larger = static_cast<float>(StepPercent(_step - 1, from, least)) / static_cast<float>(now);
            if (rest + viewMs * larger * larger < std::max(kFitMs, triangleMs * 0.9f)) turn = -1;
        }
        _count = turn != 0 && turn == _turn ? _count + 1 : (turn != 0 ? 1 : 0);
        _turn = turn;
        if (_count < kInARow) return;
        _step += turn;
        _count = 0;
    }
    // The percent to draw at: `from`, two thirds or `least`, never more than `from`; `least` 0 = never lowered.
    int32_t Percent(int32_t from, int32_t least) const {
        return StepPercent(_step, from, least);
    }

private:
    static int32_t StepPercent(int step, int32_t from, int32_t least) {
        if (least <= 0 || step <= 0 || least >= from) return from;
        if (step == 1 && kMiddle > least && kMiddle < from) return kMiddle;
        return least;
    }

    int _step = 0;    // 0 the chosen percent, 1 the middle, 2 the least
    int _turn = 0;
    int _count = 0;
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

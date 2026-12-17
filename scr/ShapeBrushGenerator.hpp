#pragma once

#include <Geode/Geode.hpp>
#include <vector>

enum class ShapeBrushMode {
    Inside,
    Outside,
    Path
};

enum class ShapeBrushDistribution {
    Sequential,
    Random
};

struct ShapeBrushSettings {
    ShapeBrushMode mode = ShapeBrushMode::Inside;
    ShapeBrushDistribution distribution = ShapeBrushDistribution::Random;

    float spacing = 45.f;
    float offset = 0.f;
    float scale = 1.f;

    bool rotateToPath = true;
};

extern ShapeBrushSettings g_shapeBrushSettings;
extern std::vector<int> g_shapeBrushSelectedSets;

bool shapeBrushGenerate();
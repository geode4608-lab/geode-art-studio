#pragma once

#include <Geode/Geode.hpp>
#include <vector>

enum class TextStudioBrushMode {
    Inside,
    Outside,
    Path
};

enum class TextStudioBrushDistribution {
    Random,
    Sequential
};

struct TextStudioBrushSettings {
    TextStudioBrushMode mode = TextStudioBrushMode::Inside;

    TextStudioBrushDistribution distribution =
        TextStudioBrushDistribution::Random;

    float spacing = 45.f;
    float offset = 0.f;
    float scale = 1.f;

    bool rotateToPath = true;
};

extern TextStudioBrushSettings g_textStudioBrushSettings;
extern std::vector<int> g_textStudioBrushSelectedSets;

bool textStudioBrushGenerate();
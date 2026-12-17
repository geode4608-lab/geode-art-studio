
#pragma once

#include <Geode/Geode.hpp>
#include <vector>

// Режим размещения наборов.
enum class TextStudioBrushMode {
    Inside,
    Outside
};

// Порядок выбора наборов.
enum class TextStudioBrushDistribution {
    Random,
    Sequential
};

// Настройки Text Studio Brush.
struct TextStudioBrushSettings {
    TextStudioBrushMode mode = TextStudioBrushMode::Inside;

    TextStudioBrushDistribution distribution =
        TextStudioBrushDistribution::Random;

    float spacing = 45.f;
    float offset = 0.f;
    float scale = 1.f;

    bool rotateToPath = true;
};

// Глобальные настройки генератора.
extern TextStudioBrushSettings g_textStudioBrushSettings;

// Индексы выбранных Object Brush Sets.
extern std::vector<int> g_textStudioBrushSelectedSets;

// Генерация объектов по текущей форме текста.
bool textStudioBrushGenerate();

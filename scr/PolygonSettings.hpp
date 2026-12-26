
#pragma once

struct PolygonGenerationSettings {
    // Расширение каждого треугольника от его центра.
    float trianglePadding = 0.f;

    // 0 = обычная триангуляция, 100 = случайная точка
    // добавляется в каждый треугольник.
    float randomAnchors = 0.f;
};

extern PolygonGenerationSettings g_polygonGenerationSettings;

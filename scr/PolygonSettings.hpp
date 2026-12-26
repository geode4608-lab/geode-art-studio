#pragma once

struct PolygonGenerationSettings {
    // Расширение каждого треугольника от его центра.
    float trianglePadding = 0.f;

    // Вероятность добавления каждой дополнительной точки.
    float randomAnchors = 0.f;

    // Количество дополнительных анкерных точек на всю фигуру.
    float extraAnchorPoints = 0.f;
};

extern PolygonGenerationSettings g_polygonGenerationSettings;
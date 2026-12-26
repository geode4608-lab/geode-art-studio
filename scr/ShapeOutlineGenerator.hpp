
#pragma once

#include <Geode/Geode.hpp>
#include "ShapeEditorCore.hpp"

#include <vector>

struct ShapeOutlineSettings {
    bool enabled = false;
    bool polygonMode = false;
    bool followPolygonContours = false;
    int brushSet = -1;

    float spacing = 24.f;
    float scale = 1.f;
    float offset = 0.f;
};

extern ShapeOutlineSettings g_shapeOutlineSettings;

void loadShapeOutlineSettings();
void saveShapeOutlineSettings();

void loadShapeOutlineMode();
void saveShapeOutlineMode();

bool shapeOutlineGenerateFromTriangles(
    std::vector<ShapeTriangle> const& triangles
);

bool shapeOutlineGenerateFromContours(
    std::vector<std::vector<ShapePoint>> const& contours
);

bool shapeOutlineGenerateFromPolygon(
    std::vector<ShapePoint> const& polygon
);

bool shapeOutlineGenerateConfiguredFromTriangles(
    std::vector<ShapeTriangle> const& triangles
);

bool shapeOutlineGenerateConfiguredFromContours(
    std::vector<std::vector<ShapePoint>> const& contours
);

bool shapeOutlineGenerateConfiguredFromPolygon(
    std::vector<ShapePoint> const& polygon
);

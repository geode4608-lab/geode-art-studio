#pragma once

#include <Geode/Geode.hpp>
#include "ShapeEditorCore.hpp"

#include <vector>

struct ShapeOutlineSettings {
    bool enabled = false;

    int brushSet = -1;

    float spacing = 24.f;
    float scale = 1.f;
};

extern ShapeOutlineSettings g_shapeOutlineSettings;

void loadShapeOutlineSettings();
void saveShapeOutlineSettings();

bool shapeOutlineGenerateFromTriangles(
    std::vector<ShapeTriangle> const& triangles
);

#pragma once

#include <Geode/Geode.hpp>
#include <array>
#include <cstddef>
#include <vector>

struct ShapePoint {
    double x = 0.0;
    double y = 0.0;

    bool operator==(ShapePoint const& other) const {
        return x == other.x && y == other.y;
    }
};

struct ShapeTriangle {
    std::array<ShapePoint, 3> points;
};

struct ShapePolygon {
    std::vector<ShapePoint> vertices;
    bool closed = false;
};

namespace shape_editor {
    double signedArea(std::vector<ShapePoint> const& points);
    double distanceSquared(ShapePoint const& a, ShapePoint const& b);
    bool isValidPolygon(std::vector<ShapePoint> const& points);
    std::vector<ShapeTriangle> triangulate(std::vector<ShapePoint> points);
}

// Состояние Shape Editor
extern ShapePolygon g_shapePolygon;
extern bool g_shapeEditorActive;
extern cocos2d::CCDrawNode* g_shapePreviewNode;

void shapeEditorReset();
void shapeEditorUndo();
void shapeEditorAddPoint(ShapePoint point);
bool shapeEditorFinish();
void updateShapeEditorPreview();

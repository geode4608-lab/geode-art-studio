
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

    // Одна управляющая точка на каждую сторону.
    // Если точка находится посередине стороны,
    // сторона остаётся прямой.
    std::vector<ShapePoint> edgeControls;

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
extern bool g_shapeEditorEditing;
extern cocos2d::CCDrawNode* g_shapePreviewNode;

// Выбранный элемент для перетаскивания:
// 0 — ничего, 1 — вершина, 2 — управляющая точка.
extern int g_shapeEditSelectionType;
extern std::size_t g_shapeEditSelectionIndex;

void shapeEditorReset();
void shapeEditorUndo();
void shapeEditorAddPoint(ShapePoint point);
bool shapeEditorFinish();

bool shapeEditorBeginEdit(ShapePoint point);
void shapeEditorMoveEdit(ShapePoint point);
void shapeEditorEndEdit();

std::vector<ShapePoint> shapeEditorBuildOutline();

bool shapeEditorGenerateTriangles();

void updateShapeEditorPreview();

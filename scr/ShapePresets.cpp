
#include "ShapePresets.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

using namespace geode::prelude;

namespace {
    constexpr double PI = 3.14159265358979323846;
    constexpr double HANDLE_RADIUS = 24.0;

    CCDrawNode* g_preview = nullptr;

    shape_presets::Preset g_preset =
        shape_presets::Preset::Rectangle;

    bool g_active = false;
    bool g_drawing = false;
    bool g_hasShape = false;

    ShapePoint g_start;
    ShapePoint g_end;

    std::vector<ShapePoint> g_basePoints;
    std::vector<ShapePoint> g_points;

    double g_minX = 0.0;
    double g_minY = 0.0;
    double g_maxX = 1.0;
    double g_maxY = 1.0;

    std::array<ShapePoint, 8> g_box{};

    int g_selectedHandle = -1;
    ShapePoint g_lastPoint;

    ShapePoint midpoint(
        ShapePoint const& a,
        ShapePoint const& b
    ) {
        return {
            (a.x + b.x) * 0.5,
            (a.y + b.y) * 0.5
        };
    }

    double distanceSquared(
        ShapePoint const& a,
        ShapePoint const& b
    ) {
        double dx = a.x - b.x;
        double dy = a.y - b.y;

        return dx * dx + dy * dy;
    }

    std::vector<ShapePoint> makeUnitShape(
        shape_presets::Preset preset
    ) {
        std::vector<ShapePoint> points;

        switch (preset) {
            case shape_presets::Preset::Rectangle:
            case shape_presets::Preset::Square:
                return {
                    {0, 0}, {1, 0},
                    {1, 1}, {0, 1}
                };

            case shape_presets::Preset::Triangle:
                return {
                    {0.5, 1},
                    {1, 0},
                    {0, 0}
                };

            case shape_presets::Preset::Diamond:
                return {
                    {0.5, 1},
                    {1, 0.5},
                    {0.5, 0},
                    {0, 0.5}
                };

            case shape_presets::Preset::Hexagon:
                for (int i = 0; i < 6; ++i) {
                    double angle =
                        PI * 0.5 + 2.0 * PI * i / 6.0;

                    points.push_back({
                        0.5 + 0.5 * std::cos(angle),
                        0.5 + 0.5 * std::sin(angle)
                    });
                }
                return points;

            case shape_presets::Preset::Star:
                for (int i = 0; i < 10; ++i) {
                    double angle =
                        PI * 0.5 + PI * i / 5.0;

                    double radius =
                        (i % 2 == 0) ? 0.5 : 0.22;

                    points.push_back({
                        0.5 + radius * std::cos(angle),
                        0.5 + radius * std::sin(angle)
                    });
                }
                return points;

            case shape_presets::Preset::Circle:
                for (int i = 0; i < 40; ++i) {
                    double angle =
                        2.0 * PI * i / 40.0;

                    points.push_back({
                        0.5 + 0.5 * std::cos(angle),
                        0.5 + 0.5 * std::sin(angle)
                    });
                }
                return points;
        }

        return {
            {0, 0}, {1, 0},
            {1, 1}, {0, 1}
        };
    }

    ShapePoint transformPoint(
        ShapePoint const& point
    ) {
        double width = std::max(
            1.0,
            g_maxX - g_minX
        );

        double height = std::max(
            1.0,
            g_maxY - g_minY
        );

        double u = std::clamp(
            (point.x - g_minX) / width,
            0.0,
            1.0
        );

        double v = std::clamp(
            (point.y - g_minY) / height,
            0.0,
            1.0
        );

        double w0 = (1.0 - u) * (1.0 - v);
        double w1 = u * (1.0 - v);
        double w2 = u * v;
        double w3 = (1.0 - u) * v;

        ShapePoint result{
            g_box[0].x * w0 +
                g_box[1].x * w1 +
                g_box[2].x * w2 +
                g_box[3].x * w3,

            g_box[0].y * w0 +
                g_box[1].y * w1 +
                g_box[2].y * w2 +
                g_box[3].y * w3
        };

        ShapePoint originalMidpoints[4] = {
            {(g_minX + g_maxX) * 0.5, g_minY},
            {g_maxX, (g_minY + g_maxY) * 0.5},
            {(g_minX + g_maxX) * 0.5, g_maxY},
            {g_minX, (g_minY + g_maxY) * 0.5}
        };

        double weights[4] = {
            2.0 * u * (1.0 - u) * (1.0 - v),
            2.0 * v * (1.0 - v) * u,
            2.0 * u * (1.0 - u) * v,
            2.0 * v * (1.0 - v) * (1.0 - u)
        };

        for (int i = 0; i < 4; ++i) {
            result.x +=
                (g_box[i + 4].x -
                 originalMidpoints[i].x) * weights[i];

            result.y +=
                (g_box[i + 4].y -
                 originalMidpoints[i].y) * weights[i];
        }

        return result;
    }

    void rebuildPoints() {
        g_points.clear();
        g_points.reserve(g_basePoints.size());

        for (auto const& point : g_basePoints) {
            g_points.push_back(transformPoint(point));
        }
    }

    void initializeBox() {
        if (g_basePoints.empty()) return;

        g_minX = g_maxX = g_basePoints.front().x;
        g_minY = g_maxY = g_basePoints.front().y;

        for (auto const& point : g_basePoints) {
            g_minX = std::min(g_minX, point.x);
            g_minY = std::min(g_minY, point.y);
            g_maxX = std::max(g_maxX, point.x);
            g_maxY = std::max(g_maxY, point.y);
        }

        if (g_maxX - g_minX < 1.0) {
            g_maxX = g_minX + 1.0;
        }

        if (g_maxY - g_minY < 1.0) {
            g_maxY = g_minY + 1.0;
        }

        double midX = (g_minX + g_maxX) * 0.5;
        double midY = (g_minY + g_maxY) * 0.5;

        g_box = {{
            {g_minX, g_minY},
            {g_maxX, g_minY},
            {g_maxX, g_maxY},
            {g_minX, g_maxY},

            {midX, g_minY},
            {g_maxX, midY},
            {midX, g_maxY},
            {g_minX, midY}
        }};

        g_hasShape = true;
        g_selectedHandle = -1;

        rebuildPoints();
    }

    void createShape() {
        auto unit = makeUnitShape(g_preset);

        if (unit.size() < 3) return;

        double left = std::min(g_start.x, g_end.x);
        double right = std::max(g_start.x, g_end.x);

        double bottom = std::min(g_start.y, g_end.y);
        double top = std::max(g_start.y, g_end.y);

        if (
            g_preset == shape_presets::Preset::Square ||
            g_preset == shape_presets::Preset::Circle
        ) {
            double side = std::max(
                right - left,
                top - bottom
            );

            double centerX = (g_start.x + g_end.x) * 0.5;
            double centerY = (g_start.y + g_end.y) * 0.5;

            left = centerX - side * 0.5;
            right = centerX + side * 0.5;

            bottom = centerY - side * 0.5;
            top = centerY + side * 0.5;
        }

        if (right - left < 4.0) {
            right = left + 4.0;
        }

        if (top - bottom < 4.0) {
            top = bottom + 4.0;
        }

        g_basePoints.clear();
        g_basePoints.reserve(unit.size());

        for (auto const& point : unit) {
            g_basePoints.push_back({
                left + point.x * (right - left),
                bottom + point.y * (top - bottom)
            });
        }

        initializeBox();
    }

    void drawLine(
        CCDrawNode* node,
        ShapePoint const& a,
        ShapePoint const& b,
        ccColor4F color,
        float width = 2.0f
    ) {
        node->drawSegment(
            ccp(a.x, a.y),
            ccp(b.x, b.y),
            width,
            color
        );
    }

    void drawTransformBox() {
        if (!g_preview || !g_hasShape) return;

        auto frameColor = ccc4f(
            0.25f, 0.9f, 1.f, 1.f
        );

        auto handleOuter = ccc4f(
            0.1f, 0.55f, 0.8f, 1.f
        );

        auto handleInner = ccc4f(
            1.f, 1.f, 1.f, 1.f
        );

        int order[8] = {
            0, 4, 1, 5, 2, 6, 3, 7
        };

        for (int i = 0; i < 8; ++i) {
            drawLine(
                g_preview,
                g_box[order[i]],
                g_box[order[(i + 1) % 8]],
                frameColor,
                2.2f
            );
        }

        for (auto const& handle : g_box) {
            g_preview->drawDot(
                ccp(handle.x, handle.y),
                10.f,
                handleOuter
            );

            g_preview->drawDot(
                ccp(handle.x, handle.y),
                5.5f,
                handleInner
            );
        }

        ShapePoint center{
            (
                g_box[0].x + g_box[1].x +
                g_box[2].x + g_box[3].x
            ) * 0.25,

            (
                g_box[0].y + g_box[1].y +
                g_box[2].y + g_box[3].y
            ) * 0.25
        };

        g_preview->drawDot(
            ccp(center.x, center.y),
            13.f,
            ccc4f(0.05f, 0.35f, 0.65f, 1.f)
        );

        g_preview->drawDot(
            ccp(center.x, center.y),
            7.f,
            handleInner
        );
    }
}

namespace shape_presets {

    void setPreviewNode(CCDrawNode* node) {
        g_preview = node;
        updatePreview();
    }

    void setPreset(Preset preset) {
        g_preset = preset;
        cancel();
    }

    Preset getPreset() {
        return g_preset;
    }

    const char* getPresetName() {
        switch (g_preset) {
            case Preset::Rectangle: return "RECTANGLE";
            case Preset::Square: return "SQUARE";
            case Preset::Circle: return "CIRCLE";
            case Preset::Triangle: return "TRIANGLE";
            case Preset::Diamond: return "DIAMOND";
            case Preset::Hexagon: return "HEXAGON";
            case Preset::Star: return "STAR";
        }

        return "UNKNOWN";
    }

    void setActive(bool active) {
        g_active = active;

        if (!active) {
            g_drawing = false;
            g_selectedHandle = -1;
        }

        updatePreview();
    }

    bool isActive() {
        return g_active;
    }

    bool hasShape() {
        return g_hasShape;
    }

    void begin(ShapePoint point) {
        if (!g_active) return;

        if (!g_hasShape) {
            g_drawing = true;
            g_start = point;
            g_end = point;

            updatePreview();
            return;
        }

        ShapePoint center{
            (
                g_box[0].x + g_box[1].x +
                g_box[2].x + g_box[3].x
            ) * 0.25,

            (
                g_box[0].y + g_box[1].y +
                g_box[2].y + g_box[3].y
            ) * 0.25
        };

        if (
            distanceSquared(point, center) <=
            HANDLE_RADIUS * HANDLE_RADIUS * 1.5
        ) {
            g_selectedHandle = 8;
            g_lastPoint = point;
            return;
        }

        double best = HANDLE_RADIUS * HANDLE_RADIUS;
        int selected = -1;

        for (int i = 0; i < 8; ++i) {
            double distance =
                distanceSquared(point, g_box[i]);

            if (distance <= best) {
                best = distance;
                selected = i;
            }
        }

        g_selectedHandle = selected;
        g_lastPoint = point;
    }

    void move(ShapePoint point) {
        if (!g_active) return;

        if (g_drawing) {
            g_end = point;
            updatePreview();
            return;
        }

        if (!g_hasShape || g_selectedHandle < 0) {
            return;
        }

        if (g_selectedHandle == 8) {
            double dx = point.x - g_lastPoint.x;
            double dy = point.y - g_lastPoint.y;

            for (auto& handle : g_box) {
                handle.x += dx;
                handle.y += dy;
            }

            g_lastPoint = point;
        }
        else {
            g_box[
                static_cast<std::size_t>(g_selectedHandle)
            ] = point;
        }

        rebuildPoints();
        updatePreview();
    }

    void end() {
        if (g_drawing) {
            g_drawing = false;
            createShape();
        }

        g_selectedHandle = -1;
        updatePreview();
    }

    bool applyToShapeEditor() {
        if (!g_hasShape || g_points.size() < 3) {
            return false;
        }

        if (!shape_editor::isValidPolygon(g_points)) {
            return false;
        }

        g_shapePolygon.vertices = g_points;
        g_shapePolygon.edgeControls.clear();

        g_shapePolygon.edgeControls.reserve(
            g_points.size()
        );

        for (
            std::size_t i = 0;
            i < g_points.size();
            ++i
        ) {
            auto const& a = g_points[i];
            auto const& b =
                g_points[(i + 1) % g_points.size()];

            g_shapePolygon.edgeControls.push_back(
                midpoint(a, b)
            );
        }

        g_shapePolygon.closed = true;

        g_shapeEditorActive = false;
        g_shapeEditorEditing = true;
        g_shapeEditSelectionType = 0;

        setActive(false);
        cancel();

        updateShapeEditorPreview();

        return true;
    }

    void cancel() {
        g_drawing = false;
        g_hasShape = false;
        g_selectedHandle = -1;

        g_basePoints.clear();
        g_points.clear();

        if (g_preview) {
            g_preview->clear();
        }
    }

    void updatePreview() {
        if (!g_preview) return;

        g_preview->clear();

        if (g_drawing) {
            g_preview->drawSegment(
                ccp(g_start.x, g_start.y),
                ccp(g_end.x, g_end.y),
                2.0f,
                ccc4f(0.2f, 0.85f, 1.f, 1.f)
            );

            return;
        }

        if (!g_hasShape || g_points.size() < 3) {
            return;
        }

        // Заливка через триангуляцию:
        // корректно работает и для звезды.
        auto triangles = shape_editor::triangulate(
            g_points
        );

        for (auto const& triangle : triangles) {
            CCPoint points[3] = {
                ccp(
                    triangle.points[0].x,
                    triangle.points[0].y
                ),
                ccp(
                    triangle.points[1].x,
                    triangle.points[1].y
                ),
                ccp(
                    triangle.points[2].x,
                    triangle.points[2].y
                )
            };

            g_preview->drawPolygon(
                points,
                3,
                ccc4f(0.15f, 0.65f, 1.f, 0.16f),
                0.f,
                ccc4f(0.15f, 0.85f, 1.f, 0.f)
            );
        }

        for (
            std::size_t i = 0;
            i < g_points.size();
            ++i
        ) {
            drawLine(
                g_preview,
                g_points[i],
                g_points[(i + 1) % g_points.size()],
                ccc4f(0.15f, 0.85f, 1.f, 1.f),
                2.0f
            );
        }

        drawTransformBox();
    }
}

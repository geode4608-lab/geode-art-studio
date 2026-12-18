#include "ShapePresets.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace geode::prelude;

namespace {
    constexpr double PI = 3.14159265358979323846;
    constexpr double MIN_SIZE = 4.0;

    CCDrawNode* g_preview = nullptr;

    shape_presets::Preset g_preset =
        shape_presets::Preset::Rectangle;

    bool g_active = false;
    bool g_drawing = false;

    ShapePoint g_start;
    ShapePoint g_end;

    ShapePoint midpoint(
        ShapePoint const& a,
        ShapePoint const& b
    ) {
        return {
            (a.x + b.x) * 0.5,
            (a.y + b.y) * 0.5
        };
    }

    std::vector<ShapePoint> makeUnitShape(
        shape_presets::Preset preset
    ) {
        std::vector<ShapePoint> points;

        switch (preset) {
            case shape_presets::Preset::Rectangle:
            case shape_presets::Preset::Square:
                return {
                    {0.0, 0.0},
                    {1.0, 0.0},
                    {1.0, 1.0},
                    {0.0, 1.0}
                };

            case shape_presets::Preset::Triangle:
                return {
                    {0.5, 1.0},
                    {1.0, 0.0},
                    {0.0, 0.0}
                };

            case shape_presets::Preset::Diamond:
                return {
                    {0.5, 1.0},
                    {1.0, 0.5},
                    {0.5, 0.0},
                    {0.0, 0.5}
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
                for (int i = 0; i < 48; ++i) {
                    double angle =
                        2.0 * PI * i / 48.0;

                    points.push_back({
                        0.5 + 0.5 * std::cos(angle),
                        0.5 + 0.5 * std::sin(angle)
                    });
                }
                return points;
        }

        return {};
    }

    std::vector<ShapePoint> buildShape(
        ShapePoint const& start,
        ShapePoint const& end,
        shape_presets::Preset preset
    ) {
        auto unit = makeUnitShape(preset);

        std::vector<ShapePoint> result;

        if (unit.size() < 3) {
            return result;
        }

        double left = std::min(start.x, end.x);
        double right = std::max(start.x, end.x);

        double bottom = std::min(start.y, end.y);
        double top = std::max(start.y, end.y);

        if (
            preset == shape_presets::Preset::Square ||
            preset == shape_presets::Preset::Circle
        ) {
            double side = std::max(
                right - left,
                top - bottom
            );

            double centerX = (start.x + end.x) * 0.5;
            double centerY = (start.y + end.y) * 0.5;

            left = centerX - side * 0.5;
            right = centerX + side * 0.5;

            bottom = centerY - side * 0.5;
            top = centerY + side * 0.5;
        }

        if (right - left < MIN_SIZE) {
            right = left + MIN_SIZE;
        }

        if (top - bottom < MIN_SIZE) {
            top = bottom + MIN_SIZE;
        }

        result.reserve(unit.size());

        for (auto const& point : unit) {
            result.push_back({
                left + point.x * (right - left),
                bottom + point.y * (top - bottom)
            });
        }

        return result;
    }

    void drawOutline(
        CCDrawNode* node,
        std::vector<ShapePoint> const& points,
        ccColor4F color,
        float width
    ) {
        if (!node || points.size() < 2) {
            return;
        }

        for (std::size_t i = 0; i < points.size(); ++i) {
            std::size_t next = (i + 1) % points.size();

            node->drawSegment(
                ccp(points[i].x, points[i].y),
                ccp(points[next].x, points[next].y),
                width,
                color
            );
        }
    }

    void createShapeInEditor() {
        auto points = buildShape(
            g_start,
            g_end,
            g_preset
        );

        if (points.size() < 3) {
            return;
        }

        if (!shape_editor::isValidPolygon(points)) {
            log::warn(
                "Allium Plus: preset produced an invalid polygon"
            );
            return;
        }

        g_shapePolygon.vertices = points;
        g_shapePolygon.edgeControls.clear();

        g_shapePolygon.edgeControls.reserve(
            points.size()
        );

        for (std::size_t i = 0; i < points.size(); ++i) {
            auto const& a = points[i];
            auto const& b = points[
                (i + 1) % points.size()
            ];

            g_shapePolygon.edgeControls.push_back(
                midpoint(a, b)
            );
        }

        g_shapePolygon.closed = true;

        g_shapeEditorActive = false;
        g_shapeEditorEditing = true;

        g_shapeEditSelectionType = 0;
        g_shapeEditSelectionIndex = 0;

        updateShapeEditorPreview();
    }
}

namespace shape_presets {

    void setPreviewNode(CCDrawNode* node) {
        g_preview = node;
        updatePreview();
    }

    void setPreset(Preset preset) {
        g_preset = preset;
        updatePreview();
    }

    Preset getPreset() {
        return g_preset;
    }

    const char* getPresetName() {
        switch (g_preset) {
            case Preset::Rectangle:
                return "RECTANGLE";

            case Preset::Square:
                return "SQUARE";

            case Preset::Circle:
                return "CIRCLE";

            case Preset::Triangle:
                return "TRIANGLE";

            case Preset::Diamond:
                return "DIAMOND";

            case Preset::Hexagon:
                return "HEXAGON";

            case Preset::Star:
                return "STAR";
        }

        return "UNKNOWN";
    }

    void setActive(bool active) {
        g_active = active;

        if (!active) {
            g_drawing = false;
        }

        updatePreview();
    }

    bool isActive() {
        return g_active;
    }

    void begin(ShapePoint point) {
        if (!g_active) return;

        g_drawing = true;
        g_start = point;
        g_end = point;

        updatePreview();
    }

    void move(ShapePoint point) {
        if (!g_active || !g_drawing) return;

        g_end = point;

        updatePreview();
    }

    void end() {
        if (!g_active || !g_drawing) return;

        g_end = g_end;
        g_drawing = false;

        createShapeInEditor();

        g_active = false;

        if (g_preview) {
            g_preview->clear();
        }
    }

    void cancel() {
        g_drawing = false;

        if (g_preview) {
            g_preview->clear();
        }
    }

    void updatePreview() {
        if (!g_preview) return;

        g_preview->clear();

        if (!g_active || !g_drawing) {
            return;
        }

        auto points = buildShape(
            g_start,
            g_end,
            g_preset
        );

        drawOutline(
            g_preview,
            points,
            ccc4f(0.15f, 0.85f, 1.0f, 1.0f),
            2.2f
        );
    }

    void drawThumbnail(
        CCDrawNode* node,
        Preset preset,
        CCPoint center,
        float size,
        bool selected
    ) {
        if (!node) return;

        node->clear();

        auto points = makeUnitShape(preset);

        if (points.size() < 3) {
            return;
        }

        for (auto& point : points) {
            point.x = center.x +
                (point.x - 0.5) * size;

            point.y = center.y +
                (point.y - 0.5) * size;
        }

        auto color = selected
            ? ccc4f(0.2f, 1.0f, 0.75f, 1.0f)
            : ccc4f(0.65f, 0.85f, 1.0f, 1.0f);

        drawOutline(
            node,
            points,
            color,
            selected ? 2.8f : 2.0f
        );
    }
}
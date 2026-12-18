#include "LassoTool.hpp"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

using namespace geode::prelude;

namespace {

    constexpr double MIN_POINT_DISTANCE = 2.0;
    constexpr double SIMPLIFY_TOLERANCE = 3.0;
    constexpr double MIN_POLYGON_AREA = 10.0;

    std::vector<ShapePoint> g_lassoPoints;

    cocos2d::CCDrawNode* g_lassoPreviewNode = nullptr;

    bool g_lassoActive = false;
    bool g_lassoDrawing = false;


    double pointLineDistanceSquared(
        ShapePoint const& point,
        ShapePoint const& start,
        ShapePoint const& end
    ) {
        double dx = end.x - start.x;
        double dy = end.y - start.y;

        double lengthSquared = dx * dx + dy * dy;

        if (lengthSquared <= 0.000001) {
            return shape_editor::distanceSquared(point, start);
        }

        double t =
            ((point.x - start.x) * dx +
             (point.y - start.y) * dy) /
            lengthSquared;

        t = std::max(0.0, std::min(1.0, t));

        ShapePoint projection = {
            start.x + t * dx,
            start.y + t * dy
        };

        return shape_editor::distanceSquared(
            point,
            projection
        );
    }


    void simplifySection(
        std::vector<ShapePoint> const& points,
        std::size_t first,
        std::size_t last,
        double toleranceSquared,
        std::vector<bool>& keep
    ) {
        if (last <= first + 1) return;

        double greatestDistance = toleranceSquared;
        std::size_t greatestIndex = first;

        for (
            std::size_t i = first + 1;
            i < last;
            ++i
        ) {
            double distance = pointLineDistanceSquared(
                points[i],
                points[first],
                points[last]
            );

            if (distance > greatestDistance) {
                greatestDistance = distance;
                greatestIndex = i;
            }
        }

        if (greatestIndex == first) return;

        keep[greatestIndex] = true;

        simplifySection(
            points,
            first,
            greatestIndex,
            toleranceSquared,
            keep
        );

        simplifySection(
            points,
            greatestIndex,
            last,
            toleranceSquared,
            keep
        );
    }


    std::vector<ShapePoint> simplifyPath(
        std::vector<ShapePoint> const& points
    ) {
        if (points.size() <= 3) {
            return points;
        }

        std::vector<bool> keep(points.size(), false);

        keep.front() = true;
        keep.back() = true;

        simplifySection(
            points,
            0,
            points.size() - 1,
            SIMPLIFY_TOLERANCE * SIMPLIFY_TOLERANCE,
            keep
        );

        std::vector<ShapePoint> result;
        result.reserve(points.size());

        for (std::size_t i = 0; i < points.size(); ++i) {
            if (keep[i]) {
                result.push_back(points[i]);
            }
        }

        return result;
    }


    ShapePoint midpoint(
        ShapePoint const& a,
        ShapePoint const& b
    ) {
        return {
            (a.x + b.x) * 0.5,
            (a.y + b.y) * 0.5
        };
    }


    void removeDuplicatePoints(
        std::vector<ShapePoint>& points
    ) {
        std::vector<ShapePoint> cleaned;
        cleaned.reserve(points.size());

        for (auto const& point : points) {
            if (cleaned.empty()) {
                cleaned.push_back(point);
                continue;
            }

            if (
                shape_editor::distanceSquared(
                    cleaned.back(),
                    point
                ) >= MIN_POINT_DISTANCE * MIN_POINT_DISTANCE
            ) {
                cleaned.push_back(point);
            }
        }

        if (
            cleaned.size() > 1 &&
            shape_editor::distanceSquared(
                cleaned.front(),
                cleaned.back()
            ) < MIN_POINT_DISTANCE * MIN_POINT_DISTANCE
        ) {
            cleaned.pop_back();
        }

        points = std::move(cleaned);
    }


    bool isUsablePolygon(
        std::vector<ShapePoint> const& points
    ) {
        if (points.size() < 3) {
            return false;
        }

        if (!shape_editor::isValidPolygon(points)) {
            return false;
        }

        return std::abs(
            shape_editor::signedArea(points)
        ) >= MIN_POLYGON_AREA;
    }

}


namespace lasso_tool {


    void setPreviewNode(cocos2d::CCDrawNode* node) {
        g_lassoPreviewNode = node;

        updatePreview();
    }


    void setActive(bool active) {
        g_lassoActive = active;

        cancel();

        if (active) {
            // При запуске Lasso не оставляем старый чертёж.
            shapeEditorReset();

            g_shapeEditorActive = false;
            g_shapeEditorEditing = false;
        }
    }


    bool isActive() {
        return g_lassoActive;
    }


    void begin(ShapePoint point) {
        if (!g_lassoActive) return;

        g_lassoPoints.clear();

        g_lassoPoints.push_back(point);

        g_lassoDrawing = true;

        updatePreview();
    }


    void move(ShapePoint point) {
        if (!g_lassoActive || !g_lassoDrawing) {
            return;
        }

        if (g_lassoPoints.empty()) {
            g_lassoPoints.push_back(point);
            updatePreview();
            return;
        }

        auto const& last = g_lassoPoints.back();

        if (
            shape_editor::distanceSquared(last, point) <
            MIN_POINT_DISTANCE * MIN_POINT_DISTANCE
        ) {
            return;
        }

        g_lassoPoints.push_back(point);

        updatePreview();
    }


    bool finish() {
        if (!g_lassoActive || !g_lassoDrawing) {
            return false;
        }

        g_lassoDrawing = false;

        auto polygon = simplifyPath(g_lassoPoints);

        removeDuplicatePoints(polygon);

        g_lassoPoints.clear();

        updatePreview();

        if (!isUsablePolygon(polygon)) {
            log::warn(
                "Allium Plus Lasso: invalid or too small contour"
            );

            return false;
        }

        // Передаём полученную геометрию в общий Shape Editor.
        shapeEditorReset();

        g_shapePolygon.vertices = polygon;
        g_shapePolygon.edgeControls.clear();

        g_shapePolygon.edgeControls.reserve(
            polygon.size()
        );

        for (
            std::size_t i = 0;
            i < polygon.size();
            ++i
        ) {
            std::size_t next = (i + 1) % polygon.size();

            g_shapePolygon.edgeControls.push_back(
                midpoint(
                    polygon[i],
                    polygon[next]
                )
            );
        }

        g_shapePolygon.closed = true;

        g_shapeEditorActive = false;
        g_shapeEditorEditing = true;

        g_shapeEditSelectionType = 0;
        g_shapeEditSelectionIndex = 0;

        updateShapeEditorPreview();

        log::info(
            "Allium Plus Lasso: created polygon with {} vertices",
            polygon.size()
        );

        return true;
    }


    void cancel() {
        g_lassoPoints.clear();

        g_lassoDrawing = false;

        updatePreview();
    }


    void updatePreview() {
        if (!g_lassoPreviewNode) {
            return;
        }

        g_lassoPreviewNode->clear();

        if (g_lassoPoints.empty()) {
            return;
        }

        auto color = cocos2d::ccc4f(
            0.15f,
            0.85f,
            1.0f,
            1.0f
        );

        // Рисуем линию по точкам, собранным пальцем.
        for (
            std::size_t i = 1;
            i < g_lassoPoints.size();
            ++i
        ) {
            auto const& a = g_lassoPoints[i - 1];
            auto const& b = g_lassoPoints[i];

            g_lassoPreviewNode->drawSegment(
                ccp(a.x, a.y),
                ccp(b.x, b.y),
                2.5f,
                color
            );
        }

        // Показываем предполагаемое замыкание контура.
        if (g_lassoPoints.size() >= 3) {
            auto const& first = g_lassoPoints.front();
            auto const& last = g_lassoPoints.back();

            g_lassoPreviewNode->drawSegment(
                ccp(last.x, last.y),
                ccp(first.x, first.y),
                1.5f,
                cocos2d::ccc4f(
                    0.15f,
                    0.85f,
                    1.0f,
                    0.45f
                )
            );
        }
    }

}
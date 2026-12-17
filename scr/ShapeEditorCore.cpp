
#include "ShapeEditorCore.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

ShapePolygon g_shapePolygon;

bool g_shapeEditorActive = false;
bool g_shapeEditorEditing = false;

cocos2d::CCDrawNode* g_shapePreviewNode = nullptr;

int g_shapeEditSelectionType = 0;
std::size_t g_shapeEditSelectionIndex = 0;

namespace {
    constexpr double EPSILON = 1e-7;
    constexpr double EDIT_RADIUS = 20.0;
    constexpr int CURVE_SEGMENTS = 12;

    ShapePoint midpoint(ShapePoint const& a, ShapePoint const& b) {
        return {
            (a.x + b.x) * 0.5,
            (a.y + b.y) * 0.5
        };
    }

    double cross(
        ShapePoint const& a,
        ShapePoint const& b,
        ShapePoint const& c
    ) {
        return (b.x - a.x) * (c.y - a.y) -
               (b.y - a.y) * (c.x - a.x);
    }

    bool samePoint(
        ShapePoint const& a,
        ShapePoint const& b
    ) {
        return shape_editor::distanceSquared(a, b) <=
            EPSILON * EPSILON;
    }

    bool pointInTriangle(
        ShapePoint const& p,
        ShapePoint const& a,
        ShapePoint const& b,
        ShapePoint const& c
    ) {
        double c1 = cross(a, b, p);
        double c2 = cross(b, c, p);
        double c3 = cross(c, a, p);

        bool negative =
            c1 < -EPSILON ||
            c2 < -EPSILON ||
            c3 < -EPSILON;

        bool positive =
            c1 > EPSILON ||
            c2 > EPSILON ||
            c3 > EPSILON;

        return !(negative && positive);
    }

    int orientation(
        ShapePoint const& a,
        ShapePoint const& b,
        ShapePoint const& c
    ) {
        double value = cross(a, b, c);

        if (value > EPSILON) return 1;
        if (value < -EPSILON) return -1;

        return 0;
    }

    bool onSegment(
        ShapePoint const& a,
        ShapePoint const& b,
        ShapePoint const& p
    ) {
        return
            p.x >= std::min(a.x, b.x) - EPSILON &&
            p.x <= std::max(a.x, b.x) + EPSILON &&
            p.y >= std::min(a.y, b.y) - EPSILON &&
            p.y <= std::max(a.y, b.y) + EPSILON;
    }

    bool segmentsIntersect(
        ShapePoint const& a,
        ShapePoint const& b,
        ShapePoint const& c,
        ShapePoint const& d
    ) {
        int o1 = orientation(a, b, c);
        int o2 = orientation(a, b, d);
        int o3 = orientation(c, d, a);
        int o4 = orientation(c, d, b);

        if (o1 != o2 && o3 != o4) {
            return true;
        }

        if (o1 == 0 && onSegment(a, b, c)) return true;
        if (o2 == 0 && onSegment(a, b, d)) return true;
        if (o3 == 0 && onSegment(c, d, a)) return true;
        if (o4 == 0 && onSegment(c, d, b)) return true;

        return false;
    }

    std::vector<ShapePoint> cleanPolygon(
        std::vector<ShapePoint> points
    ) {
        std::vector<ShapePoint> clean;
        clean.reserve(points.size());

        for (auto const& point : points) {
            if (
                clean.empty() ||
                !samePoint(clean.back(), point)
            ) {
                clean.push_back(point);
            }
        }

        if (
            clean.size() > 1 &&
            samePoint(clean.front(), clean.back())
        ) {
            clean.pop_back();
        }

        bool changed = true;

        while (changed && clean.size() >= 3) {
            changed = false;

            for (std::size_t i = 0; i < clean.size(); ++i) {
                auto const& previous =
                    clean[(i + clean.size() - 1) % clean.size()];

                auto const& current = clean[i];

                auto const& next =
                    clean[(i + 1) % clean.size()];

                if (
                    std::abs(cross(previous, current, next))
                    <= EPSILON
                ) {
                    clean.erase(
                        clean.begin() +
                        static_cast<std::ptrdiff_t>(i)
                    );

                    changed = true;
                    break;
                }
            }
        }

        return clean;
    }

    bool hasSelfIntersection(
        std::vector<ShapePoint> const& points
    ) {
        std::size_t count = points.size();

        for (std::size_t i = 0; i < count; ++i) {
            std::size_t iNext = (i + 1) % count;

            for (std::size_t j = i + 1; j < count; ++j) {
                std::size_t jNext = (j + 1) % count;

                if (
                    i == j ||
                    iNext == j ||
                    jNext == i
                ) {
                    continue;
                }

                if (
                    segmentsIntersect(
                        points[i],
                        points[iNext],
                        points[j],
                        points[jNext]
                    )
                ) {
                    return true;
                }
            }
        }

        return false;
    }

    ShapePoint quadraticBezier(
        ShapePoint const& start,
        ShapePoint const& control,
        ShapePoint const& end,
        double t
    ) {
        double oneMinusT = 1.0 - t;

        double a = oneMinusT * oneMinusT;
        double b = 2.0 * oneMinusT * t;
        double c = t * t;

        return {
            a * start.x + b * control.x + c * end.x,
            a * start.y + b * control.y + c * end.y
        };
    }
}

namespace shape_editor {

    double signedArea(
        std::vector<ShapePoint> const& points
    ) {
        if (points.size() < 3) return 0.0;

        double area = 0.0;

        for (std::size_t i = 0; i < points.size(); ++i) {
            auto const& current = points[i];
            auto const& next = points[(i + 1) % points.size()];

            area +=
                current.x * next.y -
                next.x * current.y;
        }

        return area * 0.5;
    }

    double distanceSquared(
        ShapePoint const& a,
        ShapePoint const& b
    ) {
        double dx = a.x - b.x;
        double dy = a.y - b.y;

        return dx * dx + dy * dy;
    }

    bool isValidPolygon(
        std::vector<ShapePoint> const& source
    ) {
        auto points = cleanPolygon(source);

        if (points.size() < 3) return false;

        if (std::abs(signedArea(points)) <= EPSILON) {
            return false;
        }

        if (hasSelfIntersection(points)) {
            return false;
        }

        return true;
    }

    std::vector<ShapeTriangle> triangulate(
        std::vector<ShapePoint> source
    ) {
        auto points = cleanPolygon(std::move(source));

        std::vector<ShapeTriangle> result;

        if (points.size() < 3) return result;

        if (std::abs(signedArea(points)) <= EPSILON) {
            return result;
        }

        if (hasSelfIntersection(points)) {
            return result;
        }

        if (signedArea(points) < 0.0) {
            std::reverse(points.begin(), points.end());
        }

        std::vector<std::size_t> indices(points.size());

        for (std::size_t i = 0; i < indices.size(); ++i) {
            indices[i] = i;
        }

        result.reserve(points.size() - 2);

        std::size_t safetyCounter = 0;
        std::size_t safetyLimit = points.size() * points.size();

        while (
            indices.size() > 3 &&
            safetyCounter++ < safetyLimit
        ) {
            bool earFound = false;

            for (std::size_t i = 0; i < indices.size(); ++i) {
                std::size_t previousIndex =
                    indices[
                        (i + indices.size() - 1) %
                        indices.size()
                    ];

                std::size_t currentIndex = indices[i];

                std::size_t nextIndex =
                    indices[(i + 1) % indices.size()];

                auto const& a = points[previousIndex];
                auto const& b = points[currentIndex];
                auto const& c = points[nextIndex];

                if (cross(a, b, c) <= EPSILON) {
                    continue;
                }

                bool containsOtherPoint = false;

                for (auto candidateIndex : indices) {
                    if (
                        candidateIndex == previousIndex ||
                        candidateIndex == currentIndex ||
                        candidateIndex == nextIndex
                    ) {
                        continue;
                    }

                    if (
                        pointInTriangle(
                            points[candidateIndex],
                            a,
                            b,
                            c
                        )
                    ) {
                        containsOtherPoint = true;
                        break;
                    }
                }

                if (containsOtherPoint) {
                    continue;
                }

                result.push_back({{a, b, c}});

                indices.erase(
                    indices.begin() +
                    static_cast<std::ptrdiff_t>(i)
                );

                earFound = true;
                break;
            }

            if (!earFound) {
                result.clear();
                return result;
            }
        }

        if (indices.size() == 3) {
            auto const& a = points[indices[0]];
            auto const& b = points[indices[1]];
            auto const& c = points[indices[2]];

            if (cross(a, b, c) > EPSILON) {
                result.push_back({{a, b, c}});
            }
        }

        if (result.size() != points.size() - 2) {
            result.clear();
        }

        return result;
    }
}


// ============================================================
// BUILD CURVED OUTLINE
// ============================================================

std::vector<ShapePoint> shapeEditorBuildOutline() {
    std::vector<ShapePoint> outline;

    auto const& vertices = g_shapePolygon.vertices;

    if (vertices.empty()) return outline;

    if (vertices.size() == 1) {
        outline.push_back(vertices.front());
        return outline;
    }

    std::size_t edgeCount = g_shapePolygon.closed
        ? vertices.size()
        : vertices.size() - 1;

    outline.push_back(vertices.front());

    for (std::size_t i = 0; i < edgeCount; ++i) {
        std::size_t next = (i + 1) % vertices.size();

        auto const& start = vertices[i];
        auto const& end = vertices[next];

        ShapePoint control = midpoint(start, end);

        if (i < g_shapePolygon.edgeControls.size()) {
            control = g_shapePolygon.edgeControls[i];
        }

        for (int step = 1; step <= CURVE_SEGMENTS; ++step) {
            double t =
                static_cast<double>(step) /
                static_cast<double>(CURVE_SEGMENTS);

            outline.push_back(
                quadraticBezier(start, control, end, t)
            );
        }
    }

    if (!g_shapePolygon.closed) {
        // Последняя вершина уже добавлена последним сегментом.
    }

    return outline;
}


// ============================================================
// SHAPE OPERATIONS
// ============================================================

void shapeEditorReset() {
    g_shapePolygon.vertices.clear();
    g_shapePolygon.edgeControls.clear();
    g_shapePolygon.closed = false;

    g_shapeEditorEditing = false;
    g_shapeEditSelectionType = 0;

    updateShapeEditorPreview();
}


void shapeEditorUndo() {
    if (g_shapePolygon.vertices.empty()) return;

    if (g_shapePolygon.closed) {
        g_shapePolygon.closed = false;

        if (!g_shapePolygon.edgeControls.empty()) {
            g_shapePolygon.edgeControls.pop_back();
        }
    }

    g_shapeEditorEditing = false;

    g_shapePolygon.vertices.pop_back();

    if (!g_shapePolygon.edgeControls.empty()) {
        g_shapePolygon.edgeControls.pop_back();
    }

    updateShapeEditorPreview();
}


void shapeEditorAddPoint(ShapePoint point) {
    if (g_shapePolygon.closed) return;

    if (!g_shapePolygon.vertices.empty()) {
        auto const& last = g_shapePolygon.vertices.back();

        if (
            shape_editor::distanceSquared(last, point)
            < 1.0
        ) {
            return;
        }

        g_shapePolygon.edgeControls.push_back(
            midpoint(last, point)
        );
    }

    g_shapePolygon.vertices.push_back(point);

    updateShapeEditorPreview();
}


bool shapeEditorFinish() {
    if (g_shapePolygon.vertices.size() < 3) {
        return false;
    }

    // Создаём управляющую точку для замыкающей стороны.
    if (
        g_shapePolygon.edgeControls.size() <
        g_shapePolygon.vertices.size()
    ) {
        g_shapePolygon.edgeControls.push_back(
            midpoint(
                g_shapePolygon.vertices.back(),
                g_shapePolygon.vertices.front()
            )
        );
    }

    g_shapePolygon.closed = true;

    auto outline = shapeEditorBuildOutline();

    if (!shape_editor::isValidPolygon(outline)) {
        g_shapePolygon.closed = false;

        if (
            g_shapePolygon.edgeControls.size() >
            g_shapePolygon.vertices.size() - 1
        ) {
            g_shapePolygon.edgeControls.pop_back();
        }

        updateShapeEditorPreview();
        return false;
    }

    g_shapeEditorActive = false;
    g_shapeEditorEditing = true;
    g_shapeEditSelectionType = 0;

    updateShapeEditorPreview();

    return true;
}


// ============================================================
// EDITING AND DRAGGING
// ============================================================

bool shapeEditorBeginEdit(ShapePoint point) {
    if (!g_shapeEditorEditing || !g_shapePolygon.closed) {
        return false;
    }

    double bestDistance = EDIT_RADIUS * EDIT_RADIUS;
    int bestType = 0;
    std::size_t bestIndex = 0;

    // Сначала проверяем вершины.
    for (
        std::size_t i = 0;
        i < g_shapePolygon.vertices.size();
        ++i
    ) {
        double distance =
            shape_editor::distanceSquared(
                point,
                g_shapePolygon.vertices[i]
            );

        if (distance <= bestDistance) {
            bestDistance = distance;
            bestType = 1;
            bestIndex = i;
        }
    }

    // Затем управляющие точки кривых.
    for (
        std::size_t i = 0;
        i < g_shapePolygon.edgeControls.size();
        ++i
    ) {
        double distance =
            shape_editor::distanceSquared(
                point,
                g_shapePolygon.edgeControls[i]
            );

        if (distance < bestDistance) {
            bestDistance = distance;
            bestType = 2;
            bestIndex = i;
        }
    }

    if (bestType == 0) {
        return false;
    }

    g_shapeEditSelectionType = bestType;
    g_shapeEditSelectionIndex = bestIndex;

    return true;
}


void shapeEditorMoveEdit(ShapePoint point) {
    if (g_shapeEditSelectionType == 1) {
        if (
            g_shapeEditSelectionIndex <
            g_shapePolygon.vertices.size()
        ) {
            g_shapePolygon.vertices[
                g_shapeEditSelectionIndex
            ] = point;
        }
    }
    else if (g_shapeEditSelectionType == 2) {
        if (
            g_shapeEditSelectionIndex <
            g_shapePolygon.edgeControls.size()
        ) {
            g_shapePolygon.edgeControls[
                g_shapeEditSelectionIndex
            ] = point;
        }
    }
    else {
        return;
    }

    updateShapeEditorPreview();
}


void shapeEditorEndEdit() {
    g_shapeEditSelectionType = 0;
}

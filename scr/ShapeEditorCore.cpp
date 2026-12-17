
#include "ShapeEditorCore.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

ShapePolygon g_shapePolygon;
bool g_shapeEditorActive = false;
cocos2d::CCDrawNode* g_shapePreviewNode = nullptr;

void shapeEditorReset() {
    g_shapePolygon.vertices.clear();
    g_shapePolygon.closed = false;
    updateShapeEditorPreview();
}

void shapeEditorUndo() {
    if (g_shapePolygon.vertices.empty()) return;

    g_shapePolygon.vertices.pop_back();
    g_shapePolygon.closed = false;

    updateShapeEditorPreview();
}

void shapeEditorAddPoint(ShapePoint point) {
    if (g_shapePolygon.closed) return;

    if (!g_shapePolygon.vertices.empty()) {
        auto const& last = g_shapePolygon.vertices.back();

        if (shape_editor::distanceSquared(last, point) < 16.0) {
            return;
        }
    }

    g_shapePolygon.vertices.push_back(point);
    updateShapeEditorPreview();
}

bool shapeEditorFinish() {
    if (!shape_editor::isValidPolygon(g_shapePolygon.vertices)) {
        return false;
    }

    g_shapePolygon.closed = true;
    g_shapeEditorActive = false;

    updateShapeEditorPreview();
    return true;
}

namespace shape_editor {

    namespace {
        constexpr double EPSILON = 1e-7;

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
            return distanceSquared(a, b) <=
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

        // Удаляем повторяющиеся и лишние коллинеарные точки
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
                        clean[(i + clean.size() - 1) %
                            clean.size()];

                    auto const& current = clean[i];

                    auto const& next =
                        clean[(i + 1) % clean.size()];

                    if (
                        std::abs(
                            cross(previous, current, next)
                        ) <= EPSILON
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

        // Проверка пересечений сторон
        bool hasSelfIntersection(
            std::vector<ShapePoint> const& points
        ) {
            std::size_t count = points.size();

            for (std::size_t i = 0; i < count; ++i) {
                std::size_t iNext = (i + 1) % count;

                for (
                    std::size_t j = i + 1;
                    j < count;
                    ++j
                ) {
                    std::size_t jNext = (j + 1) % count;

                    // Соседние стороны не проверяем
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
    }

    double signedArea(
        std::vector<ShapePoint> const& points
    ) {
        if (points.size() < 3) return 0.0;

        double area = 0.0;

        for (
            std::size_t i = 0;
            i < points.size();
            ++i
        ) {
            auto const& current = points[i];

            auto const& next =
                points[(i + 1) % points.size()];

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

        if (
            std::abs(signedArea(points)) <= EPSILON
        ) {
            return false;
        }

        if (hasSelfIntersection(points)) {
            return false;
        }

        return true;
    }

    // Алгоритм Ear Clipping
    std::vector<ShapeTriangle> triangulate(
        std::vector<ShapePoint> source
    ) {
        auto points = cleanPolygon(
            std::move(source)
        );

        std::vector<ShapeTriangle> result;

        if (points.size() < 3) return result;

        if (
            std::abs(signedArea(points)) <= EPSILON
        ) {
            return result;
        }

        if (hasSelfIntersection(points)) {
            return result;
        }

        // Нормализуем направление обхода
        if (signedArea(points) < 0.0) {
            std::reverse(
                points.begin(),
                points.end()
            );
        }

        std::vector<std::size_t> indices(
            points.size()
        );

        for (
            std::size_t i = 0;
            i < indices.size();
            ++i
        ) {
            indices[i] = i;
        }

        result.reserve(points.size() - 2);

        std::size_t safetyCounter = 0;

        std::size_t safetyLimit =
            points.size() * points.size();

        while (
            indices.size() > 3 &&
            safetyCounter++ < safetyLimit
        ) {
            bool earFound = false;

            for (
                std::size_t i = 0;
                i < indices.size();
                ++i
            ) {
                std::size_t previousIndex =
                    indices[
                        (i + indices.size() - 1) %
                        indices.size()
                    ];

                std::size_t currentIndex =
                    indices[i];

                std::size_t nextIndex =
                    indices[
                        (i + 1) % indices.size()
                    ];

                auto const& a = points[previousIndex];
                auto const& b = points[currentIndex];
                auto const& c = points[nextIndex];

                // Угол должен быть выпуклым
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

                result.push_back({
                    {a, b, c}
                });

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

        // Последний треугольник
        if (indices.size() == 3) {
            auto const& a = points[indices[0]];
            auto const& b = points[indices[1]];
            auto const& c = points[indices[2]];

            if (cross(a, b, c) > EPSILON) {
                result.push_back({
                    {a, b, c}
                });
            }
        }

        // Защита от неполной триангуляции
        if (
            result.size() != points.size() - 2
        ) {
            result.clear();
        }

        return result;
    }
}

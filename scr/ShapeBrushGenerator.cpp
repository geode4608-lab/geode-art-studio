
#include "ShapeEditorCore.hpp"
#include "ShapeOutlineGenerator.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

using namespace geode::prelude;

namespace {

    constexpr double SIMPLIFY_TOLERANCE = 1.25;
    constexpr double MIDPOINT_EPSILON = 0.0001;

    double distanceSquared(
        ShapePoint const& a,
        ShapePoint const& b
    ) {
        double dx = a.x - b.x;
        double dy = a.y - b.y;
        return dx * dx + dy * dy;
    }


    double pointSegmentDistanceSquared(
        ShapePoint const& point,
        ShapePoint const& start,
        ShapePoint const& end
    ) {
        double dx = end.x - start.x;
        double dy = end.y - start.y;

        double lengthSquared =
            dx * dx + dy * dy;

        if (lengthSquared <= 1e-12) {
            return distanceSquared(point, start);
        }

        double t =
            ((point.x - start.x) * dx +
             (point.y - start.y) * dy) /
            lengthSquared;

        t = std::clamp(t, 0.0, 1.0);

        ShapePoint projection{
            start.x + dx * t,
            start.y + dy * t
        };

        return distanceSquared(
            point,
            projection
        );
    }


    std::vector<ShapePoint> simplifyOpen(
        std::vector<ShapePoint> const& points,
        double tolerance
    ) {
        if (points.size() <= 2) {
            return points;
        }

        double toleranceSquared =
            tolerance * tolerance;

        std::vector<bool> keep(
            points.size(),
            false
        );

        keep.front() = true;
        keep.back() = true;

        std::vector<std::pair<std::size_t, std::size_t>> stack;

        stack.push_back({
            0,
            points.size() - 1
        });

        while (!stack.empty()) {
            auto range = stack.back();
            stack.pop_back();

            std::size_t first = range.first;
            std::size_t last = range.second;

            if (last <= first + 1) {
                continue;
            }

            double maximumDistance =
                toleranceSquared;

            std::size_t maximumIndex = last;

            for (
                std::size_t i = first + 1;
                i < last;
                ++i
            ) {
                double distance =
                    pointSegmentDistanceSquared(
                        points[i],
                        points[first],
                        points[last]
                    );

                if (distance > maximumDistance) {
                    maximumDistance = distance;
                    maximumIndex = i;
                }
            }

            if (maximumIndex == last) {
                continue;
            }

            keep[maximumIndex] = true;

            stack.push_back({
                first,
                maximumIndex
            });

            stack.push_back({
                maximumIndex,
                last
            });
        }

        std::vector<ShapePoint> result;
        result.reserve(points.size());

        for (
            std::size_t i = 0;
            i < points.size();
            ++i
        ) {
            if (keep[i]) {
                result.push_back(points[i]);
            }
        }

        return result;
    }


    std::vector<ShapePoint> simplifyClosed(
        std::vector<ShapePoint> const& points,
        double tolerance
    ) {
        if (points.size() <= 3) {
            return points;
        }

        // Ищем точку, наиболее удалённую от первой.
        // Она разделит замкнутый контур на две открытые цепочки.

        std::size_t first = 0;
        std::size_t opposite = 1;

        double maximumDistance = 0.0;

        for (
            std::size_t i = 1;
            i < points.size();
            ++i
        ) {
            double distance =
                distanceSquared(
                    points[first],
                    points[i]
                );

            if (distance > maximumDistance) {
                maximumDistance = distance;
                opposite = i;
            }
        }

        if (maximumDistance < 1e-8) {
            return points;
        }

        std::vector<ShapePoint> firstChain;
        std::vector<ShapePoint> secondChain;

        // Первая половина контура.
        for (
            std::size_t i = first;
            ;
            i = (i + 1) % points.size()
        ) {
            firstChain.push_back(points[i]);

            if (i == opposite) {
                break;
            }
        }

        // Вторая половина контура.
        for (
            std::size_t i = opposite;
            ;
            i = (i + 1) % points.size()
        ) {
            secondChain.push_back(points[i]);

            if (i == first) {
                break;
            }
        }

        auto simplifiedFirst = simplifyOpen(
            firstChain,
            tolerance
        );

        auto simplifiedSecond = simplifyOpen(
            secondChain,
            tolerance
        );

        std::vector<ShapePoint> result;

        result.reserve(
            simplifiedFirst.size() +
            simplifiedSecond.size()
        );

        // Не дублируем общие конечные точки цепочек.
        for (auto const& point : simplifiedFirst) {
            result.push_back(point);
        }

        if (simplifiedSecond.size() > 2) {
            for (
                std::size_t i = 1;
                i + 1 < simplifiedSecond.size();
                ++i
            ) {
                result.push_back(
                    simplifiedSecond[i]
                );
            }
        }

        if (result.size() < 3) {
            return points;
        }

        return result;
    }


    bool hasOnlyStraightEdges() {
        auto const& vertices =
            g_shapePolygon.vertices;

        auto const& controls =
            g_shapePolygon.edgeControls;

        if (
            !g_shapePolygon.closed ||
            vertices.size() < 3 ||
            controls.size() < vertices.size()
        ) {
            return false;
        }

        for (
            std::size_t i = 0;
            i < vertices.size();
            ++i
        ) {
            auto const& a = vertices[i];

            auto const& b =
                vertices[(i + 1) % vertices.size()];

            auto const& control = controls[i];

            ShapePoint expected{
                (a.x + b.x) * 0.5,
                (a.y + b.y) * 0.5
            };

            if (
                distanceSquared(
                    control,
                    expected
                ) >
                MIDPOINT_EPSILON * MIDPOINT_EPSILON
            ) {
                return false;
            }
        }

        return true;
    }


    std::vector<ShapePoint> buildOptimizedOutline() {
        // У Fill Tool все управляющие точки находятся
        // посередине сторон. Значит, это прямой контур,
        // и 12 промежуточных точек на каждую сторону
        // совершенно не нужны.

        if (hasOnlyStraightEdges()) {
            auto simplified = simplifyClosed(
                g_shapePolygon.vertices,
                SIMPLIFY_TOLERANCE
            );

            if (simplified.size() >= 3) {
                return simplified;
            }

            return g_shapePolygon.vertices;
        }

        // Настоящие кривые оставляем без изменений.
        return shapeEditorBuildOutline();
    }

}


bool shapeEditorGenerateTriangles() {
    if (!g_shapePolygon.closed) {
        return false;
    }

    auto editor = LevelEditorLayer::get();

    if (!editor || !editor->m_objectLayer) {
        return false;
    }

    auto outline = buildOptimizedOutline();

    if (outline.size() < 3) {
        return false;
    }

    auto triangles = shape_editor::triangulate(
        std::move(outline)
    );

    if (triangles.empty()) {
        return false;
    }

    auto objects = cocos2d::CCArray::create();

    if (!objects) {
        return false;
    }

    constexpr double OBJECT_SCALE = 30.0;
    constexpr double PI = 3.14159265358979323846;

    int colorID = 0;

    auto ui = EditorUI::get();

    if (ui && ui->m_selectedObject) {
        if (ui->m_selectedObject->m_baseColor) {
            colorID =
                ui->m_selectedObject->m_baseColor->m_colorID;
        }
    }

    for (auto const& triangle : triangles) {
        auto const& p1 = triangle.points[0];
        auto const& p2 = triangle.points[1];
        auto const& p3 = triangle.points[2];

        double ix = (p1.x - p3.x) / OBJECT_SCALE;
        double iy = (p1.y - p3.y) / OBJECT_SCALE;

        double jx = (p2.x - p1.x) / OBJECT_SCALE;
        double jy = (p2.y - p1.y) / OBJECT_SCALE;

        double scaleX = std::sqrt(
            ix * ix + iy * iy
        );

        double scaleY = std::sqrt(
            jx * jx + jy * jy
        );

        if (
            scaleX < 0.001 ||
            scaleY < 0.001
        ) {
            continue;
        }

        double rotationY = std::atan2(
            -iy,
            ix
        );

        double rotationX = std::atan2(
            jx,
            jy
        );

        cocos2d::CCPoint position(
            static_cast<float>(
                (p2.x + p3.x) * 0.5
            ),
            static_cast<float>(
                (p2.y + p3.y) * 0.5
            )
        );

        auto object = editor->createObject(
            693,
            position,
            false
        );

        if (!object) {
            continue;
        }

        object->setRotationX(
            static_cast<float>(
                rotationX * 180.0 / PI
            )
        );

        object->setRotationY(
            static_cast<float>(
                rotationY * 180.0 / PI
            )
        );

        object->updateCustomScaleX(
            static_cast<float>(scaleX)
        );

        object->updateCustomScaleY(
            static_cast<float>(scaleY)
        );

        if (object->m_baseColor) {
            object->m_baseColor->m_colorID = colorID;
            object->m_updateParents = true;
        }

        if (object->m_detailColor) {
            object->m_detailColor->m_colorID = colorID;
            object->m_updateParents = true;
        }

        objects->addObject(object);

        if (editor->m_undoObjects) {
            editor->m_undoObjects->removeLastObject();
        }
    }

    if (objects->count() == 0) {
        return false;
    }

    if (ui) {
        ui->deselectAll();
        ui->selectObjects(objects, false);
        ui->onGroupSticky(nullptr);
        ui->deselectAll();
    }

    if (editor->m_undoObjects) {
        editor->m_undoObjects->addObject(
            UndoObject::createWithArray(
                objects,
                UndoCommand::Paste
            )
        );
    }

    if (!shapeOutlineGenerateConfiguredFromTriangles(triangles)) {
        log::warn(
            "Polygon was generated, but its outline could not be created"
        );
    }

    log::info(
        "Allium Plus: generated {} triangles from optimized outline",
        triangles.size()
    );

    return true;
}

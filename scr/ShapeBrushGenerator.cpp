
#include "ShapeEditorCore.hpp"
#include "ShapeOutlineGenerator.hpp"
#include "PolygonSettings.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <random>
#include <vector>

using namespace geode::prelude;

namespace {

constexpr double SIMPLIFY_TOLERANCE = 1.25;
constexpr double MIDPOINT_EPSILON = 0.0001;
constexpr int CURVE_SEGMENTS = 12;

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

    double lengthSquared = dx * dx + dy * dy;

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

    return distanceSquared(point, projection);
}

std::vector<ShapePoint> simplifyOpen(
    std::vector<ShapePoint> const& points,
    double tolerance
) {
    if (points.size() <= 2) {
        return points;
    }

    double toleranceSquared = tolerance * tolerance;

    std::vector<bool> keep(points.size(), false);
    keep.front() = true;
    keep.back() = true;

    std::vector<std::pair<std::size_t, std::size_t>> stack;
    stack.push_back({0, points.size() - 1});

    while (!stack.empty()) {
        auto range = stack.back();
        stack.pop_back();

        std::size_t first = range.first;
        std::size_t last = range.second;

        if (last <= first + 1) {
            continue;
        }

        double maximumDistance = toleranceSquared;
        std::size_t maximumIndex = last;

        for (std::size_t i = first + 1; i < last; ++i) {
            double distance = pointSegmentDistanceSquared(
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

        stack.push_back({first, maximumIndex});
        stack.push_back({maximumIndex, last});
    }

    std::vector<ShapePoint> result;
    result.reserve(points.size());

    for (std::size_t i = 0; i < points.size(); ++i) {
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

    std::size_t first = 0;
    std::size_t opposite = 1;
    double maximumDistance = 0.0;

    for (std::size_t i = 1; i < points.size(); ++i) {
        double distance = distanceSquared(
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

    for (auto const& point : simplifiedFirst) {
        result.push_back(point);
    }

    if (simplifiedSecond.size() > 2) {
        for (
            std::size_t i = 1;
            i + 1 < simplifiedSecond.size();
            ++i
        ) {
            result.push_back(simplifiedSecond[i]);
        }
    }

    if (result.size() < 3) {
        return points;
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

ShapePoint quadraticBezier(
    ShapePoint const& start,
    ShapePoint const& control,
    ShapePoint const& end,
    double t
) {
    double inverse = 1.0 - t;

    double a = inverse * inverse;
    double b = 2.0 * inverse * t;
    double c = t * t;

    return {
        a * start.x + b * control.x + c * end.x,
        a * start.y + b * control.y + c * end.y
    };
}

bool hasOnlyStraightEdges(
    ShapePolygon const& polygon
) {
    auto const& vertices = polygon.vertices;
    auto const& controls = polygon.edgeControls;

    if (
        !polygon.closed ||
        vertices.size() < 3 ||
        controls.size() < vertices.size()
    ) {
        return false;
    }

    for (std::size_t i = 0; i < vertices.size(); ++i) {
        auto const& a = vertices[i];
        auto const& b = vertices[(i + 1) % vertices.size()];
        auto const& control = controls[i];

        ShapePoint expected = midpoint(a, b);

        if (
            distanceSquared(control, expected) >
            MIDPOINT_EPSILON * MIDPOINT_EPSILON
        ) {
            return false;
        }
    }

    return true;
}

std::vector<ShapePoint> buildOutlineForPolygon(
    ShapePolygon const& polygon
) {
    if (!polygon.closed || polygon.vertices.size() < 3) {
        return {};
    }

    if (hasOnlyStraightEdges(polygon)) {
        auto simplified = simplifyClosed(
            polygon.vertices,
            SIMPLIFY_TOLERANCE
        );

        if (simplified.size() >= 3) {
            return simplified;
        }

        return polygon.vertices;
    }

    std::vector<ShapePoint> outline;
    auto const& vertices = polygon.vertices;

    outline.push_back(vertices.front());

    for (std::size_t i = 0; i < vertices.size(); ++i) {
        std::size_t next = (i + 1) % vertices.size();

        auto const& start = vertices[i];
        auto const& end = vertices[next];

        ShapePoint control = midpoint(start, end);

        if (i < polygon.edgeControls.size()) {
            control = polygon.edgeControls[i];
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

    return outline;
}

std::vector<ShapePoint> buildOptimizedCurrentOutline() {
    ShapePolygon current = g_shapePolygon;
    return buildOutlineForPolygon(current);
}

std::vector<ShapeTriangle> triangulatePolygon(
    ShapePolygon const& polygon
) {
    auto outline = buildOutlineForPolygon(polygon);

    if (outline.size() < 3) {
        return {};
    }

    return shape_editor::triangulate(
        std::move(outline)
    );
}


// ============================================================
// POLYGON GENERATION SETTINGS
// ============================================================

void applyPolygonGenerationSettings(
    std::vector<ShapeTriangle>& triangles
) {
    auto const& settings = g_polygonGenerationSettings;

    // Расширяем каждый треугольник от его центра.
    // Это создаёт небольшое перекрытие между соседними объектами.
    const double padding = std::clamp(
        static_cast<double>(settings.trianglePadding),
        0.0,
        12.0
    );

    if (padding > 0.0001) {
        for (auto& triangle : triangles) {
            ShapePoint center{
                (triangle.points[0].x + triangle.points[1].x + triangle.points[2].x) / 3.0,
                (triangle.points[0].y + triangle.points[1].y + triangle.points[2].y) / 3.0
            };

            for (auto& point : triangle.points) {
                double dx = point.x - center.x;
                double dy = point.y - center.y;
                double distance = std::hypot(dx, dy);

                if (distance <= 0.0001) continue;

                double amount = padding / distance;
                point.x += dx * amount;
                point.y += dy * amount;
            }
        }
    }

    // Случайные опорные точки: выбранные треугольники делятся
    // на три меньших, сходящихся к случайной внутренней точке.
    const double chance = std::clamp(
        static_cast<double>(settings.randomAnchors),
        0.0,
        100.0
    );

    if (chance <= 0.0001 || triangles.empty()) {
        return;
    }

    static std::mt19937 randomEngine{std::random_device{}()};
    std::uniform_real_distribution<double> percent(0.0, 100.0);
    std::uniform_real_distribution<double> unit(0.0, 1.0);

    std::vector<ShapeTriangle> refined;
    refined.reserve(triangles.size() * 2);

    for (auto const& triangle : triangles) {
        if (percent(randomEngine) >= chance) {
            refined.push_back(triangle);
            continue;
        }

        auto const& a = triangle.points[0];
        auto const& b = triangle.points[1];
        auto const& c = triangle.points[2];

        // Равномерная случайная точка внутри треугольника.
        double root = std::sqrt(unit(randomEngine));
        double second = unit(randomEngine);

        double wa = 1.0 - root;
        double wb = root * (1.0 - second);
        double wc = root * second;

        ShapePoint anchor{
            wa * a.x + wb * b.x + wc * c.x,
            wa * a.y + wb * b.y + wc * c.y
        };

        refined.push_back({{a, b, anchor}});
        refined.push_back({{b, c, anchor}});
        refined.push_back({{c, a, anchor}});
    }

    triangles.swap(refined);
}

} // namespace


bool shapeEditorGenerateTriangles() {
    auto editor = LevelEditorLayer::get();

    if (!editor || !editor->m_objectLayer) {
        return false;
    }

    std::vector<ShapeTriangle> allTriangles;

    auto const& fillDrawings = shapeEditorGetFillDrawings();

    if (!fillDrawings.empty()) {
        // ====================================================
        // FILL TOOL: ГЕНЕРИРУЕМ ВСЕ СОХРАНЁННЫЕ ЧЕРТЕЖИ
        // ====================================================

        std::size_t successfulDrawings = 0;

        for (auto const& drawing : fillDrawings) {
            if (!drawing.closed || drawing.vertices.size() < 3) {
                continue;
            }

            auto triangles = triangulatePolygon(drawing);

            if (triangles.empty()) {
                log::warn(
                    "Fill drawing could not be triangulated"
                );
                continue;
            }

            allTriangles.insert(
                allTriangles.end(),
                triangles.begin(),
                triangles.end()
            );

            successfulDrawings++;
        }

        if (successfulDrawings == 0) {
            return false;
        }

        log::info(
            "Allium Plus: prepared {} fill drawings and {} triangles",
            successfulDrawings,
            allTriangles.size()
        );
    }
    else {
        // ====================================================
        // ОБЫЧНЫЙ SHAPE EDITOR / LASSO
        // ====================================================

        if (!g_shapePolygon.closed) {
            return false;
        }

        auto outline = buildOptimizedCurrentOutline();

        if (outline.size() < 3) {
            return false;
        }

        allTriangles = shape_editor::triangulate(
            std::move(outline)
        );
    }

    if (allTriangles.empty()) {
        return false;
    }

    applyPolygonGenerationSettings(allTriangles);

    // ========================================================
    // СОЗДАНИЕ ИГРОВЫХ ОБЪЕКТОВ ДЛЯ ВСЕХ ТРЕУГОЛЬНИКОВ
    // ========================================================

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

    for (auto const& triangle : allTriangles) {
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

    // ========================================================
    // ОБЩЕЕ ВЫДЕЛЕНИЕ И UNDO ДЛЯ ВСЕХ ЧЕРТЕЖЕЙ
    // ========================================================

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

    // Обводка тоже строится сразу по объединённому набору
    // треугольников, то есть учитывает все залитые области.
    if (!shapeOutlineGenerateConfiguredFromTriangles(allTriangles)) {
        log::warn(
            "Polygons were generated, but their outline could not be created"
        );
    }

    log::info(
        "Allium Plus: generated {} triangles from all fill drawings",
        allTriangles.size()
    );

    return true;
}


#include "ShapeEditorCore.hpp"
#include "ShapeOutlineGenerator.hpp"
#include "PolygonSettings.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <random>
#include <utility>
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

        double maximumDistance = toleranceSquared;
        std::size_t maximumIndex = last;

        for (
            std::size_t i = first + 1;
            i < last;
            ++i
        ) {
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
    if (
        !polygon.closed ||
        polygon.vertices.size() < 3
    ) {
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
        std::size_t next =
            (i + 1) % vertices.size();

        auto const& start = vertices[i];
        auto const& end = vertices[next];

        ShapePoint control = midpoint(
            start,
            end
        );

        if (i < polygon.edgeControls.size()) {
            control = polygon.edgeControls[i];
        }

        for (
            int step = 1;
            step <= CURVE_SEGMENTS;
            ++step
        ) {
            double t =
                static_cast<double>(step) /
                static_cast<double>(CURVE_SEGMENTS);

            outline.push_back(
                quadraticBezier(
                    start,
                    control,
                    end,
                    t
                )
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
// EXTRA ANCHOR POINT GENERATION
// ============================================================

double triangleArea(
    ShapeTriangle const& triangle
) {
    auto const& a = triangle.points[0];
    auto const& b = triangle.points[1];
    auto const& c = triangle.points[2];

    double area = std::abs(
        (b.x - a.x) * (c.y - a.y) -
        (b.y - a.y) * (c.x - a.x)
    ) * 0.5;

    return area;
}

// Выбирает точку внутри треугольника.
// Часть точек располагается ближе к краям,
// остальные — ближе к центральной области.
ShapePoint createAnchorPoint(
    ShapeTriangle const& triangle,
    std::mt19937& randomEngine
) {
    auto const& a = triangle.points[0];
    auto const& b = triangle.points[1];
    auto const& c = triangle.points[2];

    std::uniform_real_distribution<double> unit(
        0.0,
        1.0
    );

    std::uniform_int_distribution<int> anchorMode(
        0,
        1
    );

    double wa = 0.0;
    double wb = 0.0;
    double wc = 0.0;

    if (anchorMode(randomEngine) == 0) {
        // Edge-biased anchor.
        // Один вес небольшой, поэтому точка
        // располагается ближе к одной из сторон.

        std::uniform_int_distribution<int> smallWeightIndex(
            0,
            2
        );

        int smallIndex = smallWeightIndex(
            randomEngine
        );

        double smallWeight =
            0.025 + unit(randomEngine) * 0.14;

        double remaining = 1.0 - smallWeight;
        double split = 0.3 + unit(randomEngine) * 0.4;

        if (smallIndex == 0) {
            wa = smallWeight;
            wb = remaining * split;
            wc = remaining - wb;
        }
        else if (smallIndex == 1) {
            wb = smallWeight;
            wa = remaining * split;
            wc = remaining - wa;
        }
        else {
            wc = smallWeight;
            wa = remaining * split;
            wb = remaining - wa;
        }
    }
    else {
        // Center-biased anchor.
        wa = 0.2 + unit(randomEngine) * 0.25;
        wb = 0.2 + unit(randomEngine) * 0.25;
        wc = 1.0 - wa - wb;
    }

    return {
        a.x * wa + b.x * wb + c.x * wc,
        a.y * wa + b.y * wb + c.y * wc
    };
}

// Вставляет одну дополнительную анкерную точку
// в случайный треугольник всей фигуры.
// Исходные треугольники не дробятся автоматически:
// выбирается только область, куда попала новая точка.
bool insertExtraAnchor(
    std::vector<ShapeTriangle>& triangles,
    std::mt19937& randomEngine
) {
    if (triangles.empty()) {
        return false;
    }

    std::vector<double> areas;

    areas.reserve(triangles.size());

    double totalArea = 0.0;

    for (auto const& triangle : triangles) {
        double area = triangleArea(triangle);

        areas.push_back(area);
        totalArea += area;
    }

    if (totalArea <= 0.000001) {
        return false;
    }

    std::uniform_real_distribution<double> areaDistribution(
        0.0,
        totalArea
    );

    double selectedArea = areaDistribution(
        randomEngine
    );

    std::size_t selectedIndex = 0;
    double accumulatedArea = 0.0;

    for (std::size_t i = 0; i < areas.size(); ++i) {
        accumulatedArea += areas[i];

        if (selectedArea <= accumulatedArea) {
            selectedIndex = i;
            break;
        }
    }

    if (selectedIndex >= triangles.size()) {
        selectedIndex = triangles.size() - 1;
    }

    ShapeTriangle original = triangles[selectedIndex];

    if (triangleArea(original) <= 0.000001) {
        return false;
    }

    ShapePoint anchor = createAnchorPoint(
        original,
        randomEngine
    );

    auto const& a = original.points[0];
    auto const& b = original.points[1];
    auto const& c = original.points[2];

    ShapeTriangle first{{
        a,
        b,
        anchor
    }};

    ShapeTriangle second{{
        b,
        c,
        anchor
    }};

    ShapeTriangle third{{
        c,
        a,
        anchor
    }};

    triangles[selectedIndex] = first;

    triangles.push_back(second);
    triangles.push_back(third);

    return true;
}

std::vector<ShapeTriangle> applyPolygonGenerationSettings(
    std::vector<ShapeTriangle> const& source
) {
    std::vector<ShapeTriangle> result = source;

    float padding = std::clamp(
        g_polygonGenerationSettings.trianglePadding,
        0.f,
        12.f
    );

    float randomChance = std::clamp(
        g_polygonGenerationSettings.randomAnchors,
        0.f,
        100.f
    );

    int extraAnchorPoints = static_cast<int>(
        std::round(
            std::clamp(
                g_polygonGenerationSettings.extraAnchorPoints,
                0.f,
                100.f
            )
        )
    );

    std::mt19937 randomEngine(
        std::random_device{}()
    );

    std::uniform_real_distribution<float> chanceDistribution(
        0.f,
        100.f
    );

    // Дополнительные точки распределяются по всей фигуре.
    // Random Anchors задаёт вероятность появления каждой точки.
    for (int i = 0; i < extraAnchorPoints; ++i) {
        if (
            randomChance <= 0.f ||
            chanceDistribution(randomEngine) >= randomChance
        ) {
            continue;
        }

        insertExtraAnchor(
            result,
            randomEngine
        );
    }

    // Triangle Padding.
    if (padding > 0.f) {
        for (auto& triangle : result) {
            ShapePoint center{
                (
                    triangle.points[0].x +
                    triangle.points[1].x +
                    triangle.points[2].x
                ) / 3.0,

                (
                    triangle.points[0].y +
                    triangle.points[1].y +
                    triangle.points[2].y
                ) / 3.0
            };

            for (auto& point : triangle.points) {
                double dx = point.x - center.x;
                double dy = point.y - center.y;

                double length = std::sqrt(
                    dx * dx + dy * dy
                );

                if (length <= 0.000001) {
                    continue;
                }

                point.x +=
                    dx / length * padding;

                point.y +=
                    dy / length * padding;
            }
        }
    }

    return result;
}

} // namespace

bool shapeEditorGenerateTriangles() {
    auto editor = LevelEditorLayer::get();

    if (!editor || !editor->m_objectLayer) {
        return false;
    }

    std::vector<ShapeTriangle> allTriangles;

    auto const& fillDrawings =
        shapeEditorGetFillDrawings();

    if (!fillDrawings.empty()) {
        std::size_t successfulDrawings = 0;

        for (auto const& drawing : fillDrawings) {
            if (
                !drawing.closed ||
                drawing.vertices.size() < 3
            ) {
                continue;
            }

            auto triangles = triangulatePolygon(
                drawing
            );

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

    allTriangles = applyPolygonGenerationSettings(
        allTriangles
    );

    if (allTriangles.empty()) {
        return false;
    }

    // ========================================================
    // CREATE GAME OBJECTS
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
    // SELECTION + UNDO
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

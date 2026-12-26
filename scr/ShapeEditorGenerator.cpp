#include "ShapeEditorCore.hpp"
#include "ShapeOutlineGenerator.hpp"
#include "PolygonSettings.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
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
// RANDOM ANCHORS + EXTRA ANCHOR POINTS
// ============================================================

double triangleArea(ShapeTriangle const& triangle) {
    auto const& a = triangle.points[0];
    auto const& b = triangle.points[1];
    auto const& c = triangle.points[2];

    return std::abs(
        (b.x - a.x) * (c.y - a.y) -
        (b.y - a.y) * (c.x - a.x)
    ) * 0.5;
}

double crossProduct(
    ShapePoint const& a,
    ShapePoint const& b,
    ShapePoint const& c
) {
    return (b.x - a.x) * (c.y - a.y) -
           (b.y - a.y) * (c.x - a.x);
}

ShapePoint createAnchorPoint(
    ShapeTriangle const& triangle,
    std::mt19937& randomEngine
) {
    auto const& a = triangle.points[0];
    auto const& b = triangle.points[1];
    auto const& c = triangle.points[2];

    std::uniform_real_distribution<double> unit(0.0, 1.0);
    std::uniform_int_distribution<int> anchorMode(0, 1);

    double wa = 0.0;
    double wb = 0.0;
    double wc = 0.0;

    if (anchorMode(randomEngine) == 0) {
        std::uniform_int_distribution<int> smallWeightIndex(0, 2);
        int smallIndex = smallWeightIndex(randomEngine);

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
        wa = 0.2 + unit(randomEngine) * 0.25;
        wb = 0.2 + unit(randomEngine) * 0.25;
        wc = 1.0 - wa - wb;
    }

    return {
        a.x * wa + b.x * wb + c.x * wc,
        a.y * wa + b.y * wb + c.y * wc
    };
}

void splitTriangleAtPoint(
    std::vector<ShapeTriangle>& triangles,
    std::size_t index,
    ShapePoint const& point
) {
    ShapeTriangle original = triangles[index];

    auto const& a = original.points[0];
    auto const& b = original.points[1];
    auto const& c = original.points[2];

    triangles[index] = ShapeTriangle{{a, b, point}};

    triangles.push_back(
        ShapeTriangle{{b, c, point}}
    );

    triangles.push_back(
        ShapeTriangle{{c, a, point}}
    );
}

// Random Anchors — независимая старая механика.
// Каждый исходный треугольник отдельно получает шанс
// разделиться на три части вокруг одной внутренней точки.
void applyRandomAnchors(
    std::vector<ShapeTriangle>& triangles,
    float chance,
    std::mt19937& randomEngine
) {
    if (chance <= 0.f || triangles.empty()) {
        return;
    }

    std::uniform_real_distribution<float> chanceDistribution(
        0.f,
        100.f
    );

    std::size_t originalCount = triangles.size();

    for (std::size_t i = 0; i < originalCount; ++i) {
        if (chanceDistribution(randomEngine) >= chance) {
            continue;
        }

        if (triangleArea(triangles[i]) <= 0.000001) {
            continue;
        }

        ShapePoint point = createAnchorPoint(
            triangles[i],
            randomEngine
        );

        splitTriangleAtPoint(
            triangles,
            i,
            point
        );
    }
}

using VertexKey = std::array<long long, 2>;
using EdgeKey = std::array<long long, 4>;

VertexKey makeVertexKey(ShapePoint const& point) {
    return {
        static_cast<long long>(std::llround(point.x * 1000.0)),
        static_cast<long long>(std::llround(point.y * 1000.0))
    };
}

EdgeKey makeEdgeKey(
    ShapePoint const& a,
    ShapePoint const& b
) {
    VertexKey first = makeVertexKey(a);
    VertexKey second = makeVertexKey(b);

    if (second < first) {
        std::swap(first, second);
    }

    return {
        first[0],
        first[1],
        second[0],
        second[1]
    };
}

struct MeshEdgeUse {
    std::size_t triangleIndex = 0;
    ShapePoint a;
    ShapePoint b;
    ShapePoint opposite;
};

double incircleDeterminant(
    ShapePoint const& a,
    ShapePoint const& b,
    ShapePoint const& c,
    ShapePoint const& d
) {
    double ax = a.x - d.x;
    double ay = a.y - d.y;

    double bx = b.x - d.x;
    double by = b.y - d.y;

    double cx = c.x - d.x;
    double cy = c.y - d.y;

    double aa = ax * ax + ay * ay;
    double bb = bx * bx + by * by;
    double cc = cx * cx + cy * cy;

    return aa * (bx * cy - by * cx)
         - bb * (ax * cy - ay * cx)
         + cc * (ax * by - ay * bx);
}

bool shouldFlipEdge(
    ShapePoint const& a,
    ShapePoint const& b,
    ShapePoint const& c,
    ShapePoint const& d
) {
    double sideC = crossProduct(a, b, c);
    double sideD = crossProduct(a, b, d);

    double sideA = crossProduct(c, d, a);
    double sideB = crossProduct(c, d, b);

    // Переворачиваем только выпуклый четырёхугольник.
    if (
        sideC * sideD >= -0.000001 ||
        sideA * sideB >= -0.000001
    ) {
        return false;
    }

    double determinant = incircleDeterminant(
        a,
        b,
        c,
        d
    );

    double orientation = crossProduct(a, b, c);

    return orientation > 0.0
        ? determinant > 0.00001
        : determinant < -0.00001;
}

// Перестраивает внутренние рёбра после добавления новой точки.
// Граничные рёбра фигуры не изменяются.
void legalizeMesh(
    std::vector<ShapeTriangle>& triangles
) {
    if (triangles.size() < 2) {
        return;
    }

    const std::size_t maxPasses = std::min<std::size_t>(
        80,
        triangles.size() * 2 + 8
    );

    for (std::size_t pass = 0; pass < maxPasses; ++pass) {
        std::map<
            EdgeKey,
            std::vector<MeshEdgeUse>
        > edges;

        for (std::size_t i = 0; i < triangles.size(); ++i) {
            auto const& p = triangles[i].points;

            edges[makeEdgeKey(p[0], p[1])].push_back({
                i,
                p[0],
                p[1],
                p[2]
            });

            edges[makeEdgeKey(p[1], p[2])].push_back({
                i,
                p[1],
                p[2],
                p[0]
            });

            edges[makeEdgeKey(p[2], p[0])].push_back({
                i,
                p[2],
                p[0],
                p[1]
            });
        }

        bool changed = false;

        for (auto const& entry : edges) {
            auto const& uses = entry.second;

            // Одноразовые рёбра — граница фигуры.
            if (uses.size() != 2) {
                continue;
            }

            auto const& first = uses[0];
            auto const& second = uses[1];

            if (
                first.triangleIndex ==
                second.triangleIndex
            ) {
                continue;
            }

            if (!shouldFlipEdge(
                first.a,
                first.b,
                first.opposite,
                second.opposite
            )) {
                continue;
            }

            ShapeTriangle newFirst{{
                first.opposite,
                second.opposite,
                first.a
            }};

            ShapeTriangle newSecond{{
                second.opposite,
                first.opposite,
                first.b
            }};

            if (
                triangleArea(newFirst) <= 0.000001 ||
                triangleArea(newSecond) <= 0.000001
            ) {
                continue;
            }

            triangles[first.triangleIndex] = newFirst;
            triangles[second.triangleIndex] = newSecond;

            changed = true;
            break;
        }

        if (!changed) {
            break;
        }
    }
}

ShapePoint createUniformPoint(
    ShapeTriangle const& triangle,
    std::mt19937& randomEngine
) {
    std::uniform_real_distribution<double> unit(
        0.0,
        1.0
    );

    double r1 = std::sqrt(unit(randomEngine));
    double r2 = unit(randomEngine);

    double wa = 1.0 - r1;
    double wb = r1 * (1.0 - r2);
    double wc = r1 * r2;

    auto const& a = triangle.points[0];
    auto const& b = triangle.points[1];
    auto const& c = triangle.points[2];

    return {
        a.x * wa + b.x * wb + c.x * wc,
        a.y * wa + b.y * wb + c.y * wc
    };
}

bool insertDistributedAnchor(
    std::vector<ShapeTriangle>& triangles,
    std::vector<ShapePoint>& insertedPoints,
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

    std::uniform_real_distribution<double> areaPick(
        0.0,
        totalArea
    );

    double target = areaPick(randomEngine);

    std::size_t selectedIndex = 0;
    double accumulated = 0.0;

    for (std::size_t i = 0; i < areas.size(); ++i) {
        accumulated += areas[i];

        if (target <= accumulated) {
            selectedIndex = i;
            break;
        }
    }

    if (selectedIndex >= triangles.size()) {
        selectedIndex = triangles.size() - 1;
    }

    // Выбираем кандидата, который находится дальше
    // от уже добавленных дополнительных точек.
    ShapePoint bestPoint = createUniformPoint(
        triangles[selectedIndex],
        randomEngine
    );

    double bestDistance = -1.0;

    for (int candidateIndex = 0; candidateIndex < 16; ++candidateIndex) {
        ShapePoint candidate = createUniformPoint(
            triangles[selectedIndex],
            randomEngine
        );

        double nearestDistance =
            std::numeric_limits<double>::max();

        for (auto const& existing : insertedPoints) {
            nearestDistance = std::min(
                nearestDistance,
                distanceSquared(candidate, existing)
            );
        }

        if (insertedPoints.empty()) {
            nearestDistance = 0.0;
        }

        if (nearestDistance > bestDistance) {
            bestDistance = nearestDistance;
            bestPoint = candidate;
        }
    }

    ShapeTriangle const& selected = triangles[selectedIndex];

    if (triangleArea(selected) <= 0.000001) {
        return false;
    }

    // Не добавляем практически совпадающие точки.
    for (auto const& existing : insertedPoints) {
        if (distanceSquared(bestPoint, existing) < 4.0) {
            return false;
        }
    }

    splitTriangleAtPoint(
        triangles,
        selectedIndex,
        bestPoint
    );

    insertedPoints.push_back(bestPoint);

    // Новая точка влияет на окружающую сетку.
    legalizeMesh(triangles);

    return true;
}

std::vector<ShapeTriangle> applyPolygonGenerationSettings(
    std::vector<ShapeTriangle> const& source,
    std::vector<ShapeTriangle>* outlineTriangles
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

    // Random Anchors и Extra Anchor Points независимы.
    applyRandomAnchors(
        result,
        randomChance,
        randomEngine
    );

    // Extra Anchor Points — количество новых точек
    // на всю фигуру, а не вероятность разделения треугольников.
    std::vector<ShapePoint> insertedPoints;

    insertedPoints.reserve(
        static_cast<std::size_t>(extraAnchorPoints)
    );

    for (int i = 0; i < extraAnchorPoints; ++i) {
        if (!insertDistributedAnchor(
            result,
            insertedPoints,
            randomEngine
        )) {
            break;
        }
    }

    // Сохраняем геометрию сетки до Triangle Padding.
    // Игровые объекты получат раздвинутые треугольники,
    // а Polygon Outline будет строиться по исходным общим рёбрам.
    if (outlineTriangles) {
        *outlineTriangles = result;
    }

    // Triangle Padding применяется последним.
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

                point.x += dx / length * padding;
                point.y += dy / length * padding;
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

    // Отдельная сетка для Outline, без Triangle Padding.
    std::vector<ShapeTriangle> outlineTriangles;

    allTriangles = applyPolygonGenerationSettings(
        allTriangles,
        &outlineTriangles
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

    // Outline получает сетку до Triangle Padding.
    if (!shapeOutlineGenerateConfiguredFromTriangles(outlineTriangles)) {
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
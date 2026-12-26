#include "ShapeOutlineGenerator.hpp"
#include "ArtStudioCore.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <utility>
#include <vector>

using namespace geode::prelude;

namespace {

constexpr double PI = 3.14159265358979323846;
constexpr double EPSILON = 0.001;
constexpr double SQUARE_SIZE = 30.0;
constexpr int SQUARE_OBJECT_ID = 211;

struct Vec2 {
    double x = 0.0;
    double y = 0.0;
};

struct Segment {
    Vec2 a;
    Vec2 b;
    Vec2 normal;
};

struct EndpointRef {
    size_t segment = 0;
    bool isStart = false;
};

Vec2 add(Vec2 a, Vec2 b) {
    return {a.x + b.x, a.y + b.y};
}

Vec2 sub(Vec2 a, Vec2 b) {
    return {a.x - b.x, a.y - b.y};
}

Vec2 mul(Vec2 a, double value) {
    return {a.x * value, a.y * value};
}

double dot(Vec2 a, Vec2 b) {
    return a.x * b.x + a.y * b.y;
}

double cross(Vec2 a, Vec2 b) {
    return a.x * b.y - a.y * b.x;
}

double length(Vec2 v) {
    return std::sqrt(dot(v, v));
}

Vec2 normalize(Vec2 v) {
    double len = length(v);

    if (len < EPSILON) {
        return {};
    }

    return mul(v, 1.0 / len);
}

std::array<long long, 2> pointKey(Vec2 point) {
    return {
        static_cast<long long>(std::llround(point.x * 1000.0)),
        static_cast<long long>(std::llround(point.y * 1000.0))
    };
}

std::array<long long, 4> edgeKey(Vec2 a, Vec2 b) {
    auto first = pointKey(a);
    auto second = pointKey(b);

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

double ringArea(
    std::vector<ShapePoint> const& ring
) {
    double area = 0.0;

    for (size_t i = 0; i < ring.size(); i++) {
        auto const& a = ring[i];
        auto const& b = ring[(i + 1) % ring.size()];

        area += a.x * b.y - b.x * a.y;
    }

    return area * 0.5;
}

bool pointInsideRing(
    ShapePoint const& point,
    std::vector<ShapePoint> const& ring
) {
    if (ring.size() < 3) {
        return false;
    }

    bool inside = false;

    for (
        size_t i = 0, j = ring.size() - 1;
        i < ring.size();
        j = i++
    ) {
        auto const& a = ring[i];
        auto const& b = ring[j];

        bool crosses =
            ((a.y > point.y) != (b.y > point.y)) &&
            (
                point.x <
                (b.x - a.x) * (point.y - a.y) /
                ((b.y - a.y) == 0.0
                    ? 1e-12
                    : b.y - a.y)
                + a.x
            );

        if (crosses) {
            inside = !inside;
        }
    }

    return inside;
}

void addSegment(
    std::vector<Segment>& segments,
    Vec2 a,
    Vec2 b,
    Vec2 normal
) {
    if (length(sub(b, a)) < EPSILON) {
        return;
    }

    normal = normalize(normal);

    if (length(normal) < EPSILON) {
        return;
    }

    segments.push_back({a, b, normal});
}

Vec2 triangleOutsideNormal(
    ShapePoint const& a,
    ShapePoint const& b,
    ShapePoint const& opposite
) {
    Vec2 direction{
        b.x - a.x,
        b.y - a.y
    };

    double len = length(direction);

    if (len < EPSILON) {
        return {};
    }

    double crossValue =
        direction.x * (opposite.y - a.y) -
        direction.y * (opposite.x - a.x);

    if (crossValue > 0.0) {
        return {
            direction.y / len,
            -direction.x / len
        };
    }

    return {
        -direction.y / len,
        direction.x / len
    };
}

// ------------------------------------------------------------
// Извлечение внешних рёбер триангуляции
// ------------------------------------------------------------

void buildFromTriangles(
    std::vector<ShapeTriangle> const& triangles,
    std::vector<Segment>& segments
) {
    struct EdgeData {
        Vec2 a;
        Vec2 b;
        Vec2 opposite;
        int count = 0;
    };

    std::map<std::array<long long, 4>, EdgeData> edges;

    for (auto const& triangle : triangles) {
        for (int i = 0; i < 3; i++) {
            auto const& a = triangle.points[i];
            auto const& b = triangle.points[(i + 1) % 3];
            auto const& c = triangle.points[(i + 2) % 3];

            Vec2 va{a.x, a.y};
            Vec2 vb{b.x, b.y};
            Vec2 vc{c.x, c.y};

            auto key = edgeKey(va, vb);
            auto found = edges.find(key);

            if (found == edges.end()) {
                edges.emplace(
                    key,
                    EdgeData{va, vb, vc, 1}
                );
            }
            else {
                found->second.count++;
            }
        }
    }

    for (auto const& entry : edges) {
        auto const& edge = entry.second;

        if (edge.count != 1) {
            continue;
        }

        Vec2 normal = triangleOutsideNormal(
            {edge.a.x, edge.a.y},
            {edge.b.x, edge.b.y},
            {edge.opposite.x, edge.opposite.y}
        );

        addSegment(
            segments,
            edge.a,
            edge.b,
            normal
        );
    }
}

// ------------------------------------------------------------
// Извлечение рёбер непосредственно из контуров
// ------------------------------------------------------------

void buildFromContours(
    std::vector<std::vector<ShapePoint>> const& contours,
    std::vector<Segment>& segments
) {
    for (size_t ringIndex = 0; ringIndex < contours.size(); ringIndex++) {
        auto const& ring = contours[ringIndex];

        if (ring.size() < 3) {
            continue;
        }

        double area = ringArea(ring);

        if (std::abs(area) < EPSILON) {
            continue;
        }

        int depth = 0;

        for (size_t other = 0; other < contours.size(); other++) {
            if (other == ringIndex) {
                continue;
            }

            if (
                std::abs(ringArea(contours[other])) > std::abs(area) &&
                pointInsideRing(ring.front(), contours[other])
            ) {
                depth++;
            }
        }

        bool isHole = (depth % 2) != 0;
        double orientation = area > 0.0 ? 1.0 : -1.0;

        if (isHole) {
            orientation *= -1.0;
        }

        for (size_t i = 0; i < ring.size(); i++) {
            auto const& a = ring[i];
            auto const& b = ring[(i + 1) % ring.size()];

            Vec2 va{a.x, a.y};
            Vec2 vb{b.x, b.y};

            Vec2 direction = sub(vb, va);
            double len = length(direction);

            if (len < EPSILON) {
                continue;
            }

            Vec2 normal{
                direction.y / len * orientation,
                -direction.x / len * orientation
            };

            addSegment(
                segments,
                va,
                vb,
                normal
            );
        }
    }
}

// ------------------------------------------------------------
// Все уникальные рёбра отдельных треугольников.
//
// Общие стороны двух соседних треугольников добавляются
// только один раз. Внутренние рёбра при этом сохраняются.
//
// Дополнительно длинные рёбра разбиваются в точках,
// где к ним примыкают более короткие рёбра соседних
// треугольников. Это предотвращает двойную обводку
// при несовпадающем разбиении общих сторон.
// ------------------------------------------------------------

void buildFromTriangleContours(
    std::vector<std::vector<ShapePoint>> const& contours,
    std::vector<Segment>& segments
) {
    struct EdgeData {
        Vec2 a;
        Vec2 b;
    };

    // Сначала собираем все уникальные вершины.
    std::map<
        std::array<long long, 2>,
        Vec2
    > uniqueVertices;

    for (auto const& triangle : contours) {
        for (auto const& point : triangle) {
            Vec2 p{point.x, point.y};
            uniqueVertices[pointKey(p)] = p;
        }
    }

    std::vector<Vec2> vertices;
    vertices.reserve(uniqueVertices.size());

    for (auto const& entry : uniqueVertices) {
        vertices.push_back(entry.second);
    }

    // Здесь будут храниться уже разбитые уникальные рёбра.
    std::map<
        std::array<long long, 4>,
        EdgeData
    > edges;

    constexpr double POINT_ON_EDGE_EPSILON = 0.01;
    constexpr double PARAMETER_EPSILON = 0.00001;

    for (auto const& triangle : contours) {
        if (triangle.size() != 3) {
            continue;
        }

        for (size_t i = 0; i < 3; i++) {
            Vec2 a{
                triangle[i].x,
                triangle[i].y
            };

            Vec2 b{
                triangle[(i + 1) % 3].x,
                triangle[(i + 1) % 3].y
            };

            Vec2 direction = sub(b, a);
            double edgeLength = length(direction);

            if (edgeLength < EPSILON) {
                continue;
            }

            double lengthSquared = dot(
                direction,
                direction
            );

            std::vector<std::pair<double, Vec2>> pointsOnEdge;

            pointsOnEdge.push_back({0.0, a});
            pointsOnEdge.push_back({1.0, b});

            // Ищем все вершины, лежащие на текущем ребре.
            for (auto const& vertex : vertices) {
                double t = dot(
                    sub(vertex, a),
                    direction
                ) / lengthSquared;

                if (
                    t <= PARAMETER_EPSILON ||
                    t >= 1.0 - PARAMETER_EPSILON
                ) {
                    continue;
                }

                Vec2 projected = add(
                    a,
                    mul(direction, t)
                );

                double distance = length(
                    sub(vertex, projected)
                );

                if (distance <= POINT_ON_EDGE_EPSILON) {
                    pointsOnEdge.push_back({
                        t,
                        vertex
                    });
                }
            }

            // Сортируем точки вдоль ребра.
            std::sort(
                pointsOnEdge.begin(),
                pointsOnEdge.end(),
                [](auto const& lhs, auto const& rhs) {
                    return lhs.first < rhs.first;
                }
            );

            // Создаём отдельные участки между соседними точками.
            for (
                size_t pointIndex = 0;
                pointIndex + 1 < pointsOnEdge.size();
                pointIndex++
            ) {
                Vec2 partA = pointsOnEdge[pointIndex].second;
                Vec2 partB = pointsOnEdge[pointIndex + 1].second;

                if (length(sub(partB, partA)) < EPSILON) {
                    continue;
                }

                auto key = edgeKey(partA, partB);

                auto ka = pointKey(partA);
                auto kb = pointKey(partB);

                // Сохраняем стабильный порядок концов.
                if (kb < ka) {
                    std::swap(partA, partB);
                }

                // Совпадающие участки будут добавлены только один раз.
                edges.emplace(
                    key,
                    EdgeData{partA, partB}
                );
            }
        }
    }

    // Превращаем уникальные участки в сегменты обводки.
    for (auto const& entry : edges) {
        auto const& edge = entry.second;

        Vec2 direction = normalize(
            sub(edge.b, edge.a)
        );

        if (length(direction) < EPSILON) {
            continue;
        }

        Vec2 normal{
            -direction.y,
            direction.x
        };

        addSegment(
            segments,
            edge.a,
            edge.b,
            normal
        );
    }
}

// ------------------------------------------------------------
// Объединение соседних коллинеарных отрезков
// ------------------------------------------------------------

size_t findRoot(
    std::vector<size_t>& parent,
    size_t index
) {
    if (parent[index] != index) {
        parent[index] = findRoot(parent, parent[index]);
    }

    return parent[index];
}

void unite(
    std::vector<size_t>& parent,
    size_t a,
    size_t b
) {
    a = findRoot(parent, a);
    b = findRoot(parent, b);

    if (a != b) {
        parent[b] = a;
    }
}

std::vector<Segment> mergeCollinearSegments(
    std::vector<Segment> const& input
) {
    if (input.size() < 2) {
        return input;
    }

    std::vector<size_t> parent(input.size());

    for (size_t i = 0; i < parent.size(); i++) {
        parent[i] = i;
    }

    std::map<
        std::array<long long, 2>,
        std::vector<size_t>
    > endpointMap;

    for (size_t i = 0; i < input.size(); i++) {
        endpointMap[pointKey(input[i].a)].push_back(i);
        endpointMap[pointKey(input[i].b)].push_back(i);
    }

    for (auto const& entry : endpointMap) {
        auto const& connected = entry.second;

        if (connected.size() < 2) {
            continue;
        }

        for (size_t i = 0; i < connected.size(); i++) {
            for (size_t j = i + 1; j < connected.size(); j++) {
                size_t first = connected[i];
                size_t second = connected[j];

                Vec2 dirA = normalize(
                    sub(input[first].b, input[first].a)
                );

                Vec2 dirB = normalize(
                    sub(input[second].b, input[second].a)
                );

                if (std::abs(cross(dirA, dirB)) > 0.00001) {
                    continue;
                }

                if (dot(input[first].normal, input[second].normal) < 0.95) {
                    continue;
                }

                unite(parent, first, second);
            }
        }
    }

    std::map<size_t, std::vector<size_t>> groups;

    for (size_t i = 0; i < input.size(); i++) {
        groups[findRoot(parent, i)].push_back(i);
    }

    std::vector<Segment> result;
    result.reserve(groups.size());

    for (auto const& entry : groups) {
        auto const& indices = entry.second;

        if (indices.size() == 1) {
            result.push_back(input[indices.front()]);
            continue;
        }

        auto const& first = input[indices.front()];

        Vec2 axis = normalize(
            sub(first.b, first.a)
        );

        Vec2 origin = first.a;

        double minProjection = 0.0;
        double maxProjection = 0.0;

        Vec2 normalSum{};

        for (size_t index : indices) {
            auto const& segment = input[index];

            double projectionA = dot(
                sub(segment.a, origin),
                axis
            );

            double projectionB = dot(
                sub(segment.b, origin),
                axis
            );

            minProjection = std::min(
                minProjection,
                std::min(projectionA, projectionB)
            );

            maxProjection = std::max(
                maxProjection,
                std::max(projectionA, projectionB)
            );

            normalSum = add(
                normalSum,
                segment.normal
            );
        }

        Vec2 mergedNormal = normalize(normalSum);

        if (length(mergedNormal) < EPSILON) {
            mergedNormal = first.normal;
        }

        Vec2 a = add(
            origin,
            mul(axis, minProjection)
        );

        Vec2 b = add(
            origin,
            mul(axis, maxProjection)
        );

        addSegment(
            result,
            a,
            b,
            mergedNormal
        );
    }

    return result;
}

// ------------------------------------------------------------
// Расчёт пересечения смещённых линий в углах
// ------------------------------------------------------------

bool lineIntersection(
    Vec2 p,
    Vec2 directionA,
    Vec2 q,
    Vec2 directionB,
    Vec2& result
) {
    double denominator = cross(directionA, directionB);

    if (std::abs(denominator) < 0.00001) {
        return false;
    }

    double t = cross(
        sub(q, p),
        directionB
    ) / denominator;

    result = add(
        p,
        mul(directionA, t)
    );

    return true;
}

Vec2 calculateJoinPoint(
    size_t segmentIndex,
    bool isStart,
    double sideDistance,
    std::vector<Segment> const& segments,
    std::map<
        std::array<long long, 2>,
        std::vector<EndpointRef>
    > const& adjacency
) {
    auto const& current = segments[segmentIndex];

    Vec2 vertex = isStart ? current.a : current.b;

    Vec2 currentDirection = normalize(
        sub(current.b, current.a)
    );

    Vec2 fallback = add(
        vertex,
        mul(current.normal, sideDistance)
    );

    auto found = adjacency.find(pointKey(vertex));

    if (found == adjacency.end()) {
        return fallback;
    }

    double bestCross = 0.0;
    Vec2 bestPoint = fallback;
    bool foundIntersection = false;

    for (auto const& ref : found->second) {
        if (ref.segment == segmentIndex) {
            continue;
        }

        auto const& other = segments[ref.segment];

        Vec2 otherDirection = normalize(
            sub(other.b, other.a)
        );

        double angle = std::abs(
            cross(currentDirection, otherDirection)
        );

        if (angle < 0.00001 || angle <= bestCross) {
            continue;
        }

        Vec2 lineA = add(
            vertex,
            mul(current.normal, sideDistance)
        );

        Vec2 lineB = add(
            vertex,
            mul(other.normal, sideDistance)
        );

        Vec2 intersection;

        if (!lineIntersection(
            lineA,
            currentDirection,
            lineB,
            otherDirection,
            intersection
        )) {
            continue;
        }

        double maxMiter = std::max(
            20.0,
            (std::abs(sideDistance) + 1.0) * 10.0
        );

        if (length(sub(intersection, vertex)) > maxMiter) {
            continue;
        }

        bestCross = angle;
        bestPoint = intersection;
        foundIntersection = true;
    }

    return foundIntersection ? bestPoint : fallback;
}

// ------------------------------------------------------------
// Создание одного растянутого декоративного квадрата
// ------------------------------------------------------------

double positiveDegrees(double radians) {
    double degrees = radians * 180.0 / PI;

    degrees = std::fmod(degrees, 360.0);

    if (degrees < 0.0) {
        degrees += 360.0;
    }

    return degrees;
}

GameObject* createAlliumSquare(
    LevelEditorLayer* editor,
    Vec2 p1,
    Vec2 p2,
    Vec2 p4,
    cocos2d::CCArray* output
) {
    if (!editor || !output) {
        return nullptr;
    }

    Vec2 i{
        -(p4.x - p1.x) / SQUARE_SIZE,
        -(p4.y - p1.y) / SQUARE_SIZE
    };

    Vec2 j{
        (p2.x - p1.x) / SQUARE_SIZE,
        (p2.y - p1.y) / SQUARE_SIZE
    };

    double iLength = length(i);
    double jLength = length(j);

    if (iLength < 0.001 || jLength < 0.001) {
        return nullptr;
    }

    double rotationY = -std::atan2(i.y, i.x);
    double rotationX = PI * 0.5 - std::atan2(j.y, j.x);

    cocos2d::CCPoint position(
        static_cast<float>((p2.x + p4.x) * 0.5),
        static_cast<float>((p2.y + p4.y) * 0.5)
    );

    auto object = editor->createObject(
        SQUARE_OBJECT_ID,
        position,
        false
    );

    if (!object) {
        return nullptr;
    }

    object->setRotationX(
        static_cast<float>(positiveDegrees(rotationX))
    );

    object->setRotationY(
        static_cast<float>(positiveDegrees(rotationY))
    );

    object->updateCustomScaleX(
        static_cast<float>(iLength)
    );

    object->updateCustomScaleY(
        static_cast<float>(jLength)
    );

    if (object->m_baseColor) {
        object->m_baseColor->m_colorID = 0;
        object->m_updateParents = true;
    }

    if (object->m_detailColor) {
        object->m_detailColor->m_colorID = 0;
        object->m_updateParents = true;
    }

    output->addObject(object);

    if (editor->m_undoObjects) {
        editor->m_undoObjects->removeLastObject();
    }

    return object;
}

// ------------------------------------------------------------
// Генерация геометрической обводки
//
// simpleBands = true:
// каждое ребро получает самостоятельную полосу с прямыми
// торцами. Пересечения линий в вершинах не рассчитываются.
// Это используется для плотной сети треугольников.
// ------------------------------------------------------------

bool generateGeometry(
    std::vector<Segment> const& sourceSegments,
    bool simpleBands = false
) {
    auto editor = LevelEditorLayer::get();
    auto ui = EditorUI::get();

    if (
        !editor ||
        !editor->m_objectLayer ||
        !ui ||
        sourceSegments.empty()
    ) {
        return false;
    }

    auto segments = mergeCollinearSegments(sourceSegments);

    if (segments.empty()) {
        return false;
    }

    auto objects = cocos2d::CCArray::create();

    if (!objects) {
        return false;
    }

    double width = std::max(
        1.0,
        static_cast<double>(
            g_shapeOutlineSettings.scale * SQUARE_SIZE
        )
    );

    double halfWidth = width * 0.5;
    double offset = g_shapeOutlineSettings.offset;

    std::map<
        std::array<long long, 2>,
        std::vector<EndpointRef>
    > adjacency;

    if (!simpleBands) {
        for (size_t i = 0; i < segments.size(); i++) {
            adjacency[pointKey(segments[i].a)].push_back({
                i,
                true
            });

            adjacency[pointKey(segments[i].b)].push_back({
                i,
                false
            });
        }
    }

    for (size_t i = 0; i < segments.size(); i++) {
        auto const& segment = segments[i];

        Vec2 startPositive;
        Vec2 endPositive;
        Vec2 startNegative;

        if (simpleBands) {
            Vec2 positiveNormal = mul(
                segment.normal,
                offset + halfWidth
            );

            Vec2 negativeNormal = mul(
                segment.normal,
                offset - halfWidth
            );

            startPositive = add(segment.a, positiveNormal);
            endPositive = add(segment.b, positiveNormal);
            startNegative = add(segment.a, negativeNormal);
        }
        else {
            startPositive = calculateJoinPoint(
                i,
                true,
                offset + halfWidth,
                segments,
                adjacency
            );

            endPositive = calculateJoinPoint(
                i,
                false,
                offset + halfWidth,
                segments,
                adjacency
            );

            startNegative = calculateJoinPoint(
                i,
                true,
                offset - halfWidth,
                segments,
                adjacency
            );
        }

        createAlliumSquare(
            editor,
            startPositive,
            endPositive,
            startNegative,
            objects
        );
    }

    if (objects->count() == 0) {
        return false;
    }

    ui->deselectAll();
    ui->selectObjects(objects, false);
    ui->onGroupSticky(nullptr);
    ui->deselectAll();

    if (editor->m_undoObjects) {
        editor->m_undoObjects->addObject(
            UndoObject::createWithArray(
                objects,
                UndoCommand::Paste
            )
        );
    }

    log::info(
        "Polygon Outline: generated {} square objects from {} source segments",
        objects->count(),
        sourceSegments.size()
    );

    return true;
}

// ------------------------------------------------------------
// Получение исходного контура Shape Editor.
// ------------------------------------------------------------

ShapePoint outlineMidpoint(
    ShapePoint const& a,
    ShapePoint const& b
) {
    return {
        (a.x + b.x) * 0.5,
        (a.y + b.y) * 0.5
    };
}

ShapePoint outlineQuadraticBezier(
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

std::vector<ShapePoint> buildSourceContour(
    ShapePolygon const& polygon
) {
    if (
        !polygon.closed ||
        polygon.vertices.size() < 3
    ) {
        return {};
    }

    bool hasCurves = false;

    if (polygon.edgeControls.size() >= polygon.vertices.size()) {
        for (size_t i = 0; i < polygon.vertices.size(); ++i) {
            auto const& a = polygon.vertices[i];
            auto const& b = polygon.vertices[(i + 1) % polygon.vertices.size()];
            auto const& control = polygon.edgeControls[i];

            auto expected = outlineMidpoint(a, b);

            double dx = control.x - expected.x;
            double dy = control.y - expected.y;

            if (dx * dx + dy * dy > 0.00000001) {
                hasCurves = true;
                break;
            }
        }
    }

    if (!hasCurves) {
        return polygon.vertices;
    }

    constexpr int CURVE_SEGMENTS = 12;

    std::vector<ShapePoint> contour;

    contour.reserve(
        polygon.vertices.size() * CURVE_SEGMENTS + 1
    );

    contour.push_back(polygon.vertices.front());

    for (size_t i = 0; i < polygon.vertices.size(); ++i) {
        size_t next = (i + 1) % polygon.vertices.size();

        auto const& start = polygon.vertices[i];
        auto const& end = polygon.vertices[next];

        ShapePoint control = outlineMidpoint(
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

            contour.push_back(
                outlineQuadraticBezier(
                    start,
                    control,
                    end,
                    t
                )
            );
        }
    }

    return contour;
}

std::vector<std::vector<ShapePoint>> buildCurrentSourceContours() {
    std::vector<std::vector<ShapePoint>> contours;

    auto const& drawings = shapeEditorGetFillDrawings();

    if (!drawings.empty()) {
        for (auto const& drawing : drawings) {
            auto contour = buildSourceContour(drawing);

            if (contour.size() >= 3) {
                contours.push_back(std::move(contour));
            }
        }

        return contours;
    }

    auto contour = buildSourceContour(g_shapePolygon);

    if (contour.size() >= 3) {
        contours.push_back(std::move(contour));
    }

    return contours;
}

std::vector<std::vector<ShapePoint>> buildTriangleContours(
    std::vector<ShapeTriangle> const& triangles
) {
    std::vector<std::vector<ShapePoint>> contours;

    contours.reserve(triangles.size());

    for (auto const& triangle : triangles) {
        contours.push_back({
            triangle.points[0],
            triangle.points[1],
            triangle.points[2]
        });
    }

    return contours;
}

bool generateFromTriangles(
    std::vector<ShapeTriangle> const& triangles
) {
    std::vector<Segment> segments;

    buildFromTriangles(
        triangles,
        segments
    );

    return generateGeometry(segments);
}

bool generateFromContours(
    std::vector<std::vector<ShapePoint>> const& contours
) {
    std::vector<Segment> segments;

    buildFromContours(
        contours,
        segments
    );

    return generateGeometry(segments);
}

// Новый отдельный путь для обводки всех треугольников.
bool generateFromTriangleContours(
    std::vector<std::vector<ShapePoint>> const& contours
) {
    std::vector<Segment> segments;

    buildFromTriangleContours(
        contours,
        segments
    );

    return generateGeometry(
        segments,
        true
    );
}

} // namespace

// ------------------------------------------------------------
// Настройки режима
// ------------------------------------------------------------

void loadShapeOutlineMode() {
    g_shapeOutlineSettings.polygonMode =
        Mod::get()->getSavedValue<bool>(
            "shape-outline-polygon-mode",
            false
        );

    g_shapeOutlineSettings.followPolygonContours =
        Mod::get()->getSavedValue<bool>(
            "shape-outline-follow-polygon-contours",
            false
        );
}

void saveShapeOutlineMode() {
    Mod::get()->setSavedValue(
        "shape-outline-polygon-mode",
        g_shapeOutlineSettings.polygonMode
    );

    Mod::get()->setSavedValue(
        "shape-outline-follow-polygon-contours",
        g_shapeOutlineSettings.followPolygonContours
    );
}

// ------------------------------------------------------------
// Публичные функции генерации
// ------------------------------------------------------------

bool shapeOutlineGenerateConfiguredFromTriangles(
    std::vector<ShapeTriangle> const& triangles
) {
    loadShapeOutlineMode();

    if (!g_shapeOutlineSettings.enabled) {
        return true;
    }

    if (g_shapeOutlineSettings.followPolygonContours) {
        auto triangleContours = buildTriangleContours(triangles);

        if (!g_shapeOutlineSettings.polygonMode) {
            return shapeOutlineGenerateFromContours(triangleContours);
        }

        return generateFromTriangleContours(triangleContours);
    }

    auto contours = buildCurrentSourceContours();

    if (contours.empty()) {
        log::warn(
            "Polygon Outline: original Shape Editor contour is unavailable"
        );

        return false;
    }

    if (!g_shapeOutlineSettings.polygonMode) {
        return shapeOutlineGenerateFromContours(contours);
    }

    return generateFromContours(contours);
}

bool shapeOutlineGenerateConfiguredFromContours(
    std::vector<std::vector<ShapePoint>> const& contours
) {
    loadShapeOutlineMode();

    if (!g_shapeOutlineSettings.enabled) {
        return true;
    }

    if (!g_shapeOutlineSettings.polygonMode) {
        return shapeOutlineGenerateFromContours(contours);
    }

    return generateFromContours(contours);
}

bool shapeOutlineGenerateConfiguredFromPolygon(
    std::vector<ShapePoint> const& polygon
) {
    if (polygon.size() < 3) {
        return false;
    }

    loadShapeOutlineMode();

    if (!g_shapeOutlineSettings.enabled) {
        return true;
    }

    if (g_shapeOutlineSettings.followPolygonContours) {
        auto triangles = shape_editor::triangulate(polygon);

        if (triangles.empty()) {
            return false;
        }

        auto triangleContours = buildTriangleContours(triangles);

        if (!g_shapeOutlineSettings.polygonMode) {
            return shapeOutlineGenerateFromContours(triangleContours);
        }

        return generateFromTriangleContours(triangleContours);
    }

    if (!g_shapeOutlineSettings.polygonMode) {
        return shapeOutlineGenerateFromContours({polygon});
    }

    return generateFromContours({polygon});
}
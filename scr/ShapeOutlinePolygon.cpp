
#include "ShapeOutlineGenerator.hpp"
#include "ArtStudioCore.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <vector>

using namespace geode::prelude;

namespace {

constexpr double PI = 3.14159265358979323846;
constexpr double EPSILON = 0.001;
constexpr double SQUARE_SIZE = 30.0;
constexpr double CIRCLE_SIZE = 9.0;

// Декоративные объекты, используемые кистью Allium.
constexpr int SQUARE_OBJECT_ID = 211;
constexpr int CIRCLE_OBJECT_ID = 725;

struct Vec2 {
    double x = 0.0;
    double y = 0.0;
};

struct Segment {
    Vec2 a;
    Vec2 b;
    Vec2 normal;
};

struct Join {
    Vec2 point;
    Vec2 normalSum;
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

double length(Vec2 v) {
    return std::sqrt(v.x * v.x + v.y * v.y);
}

Vec2 normalize(Vec2 v) {
    double len = length(v);

    if (len < EPSILON) {
        return {};
    }

    return mul(v, 1.0 / len);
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

std::array<long long, 2> pointKey(Vec2 point) {
    return {
        static_cast<long long>(
            std::llround(point.x * 1000.0)
        ),
        static_cast<long long>(
            std::llround(point.y * 1000.0)
        )
    };
}

std::array<long long, 4> edgeKey(
    Vec2 a,
    Vec2 b
) {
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

void addJoin(
    std::map<std::array<long long, 2>, Join>& joins,
    Vec2 point,
    Vec2 normal
) {
    auto key = pointKey(point);

    auto found = joins.find(key);

    if (found == joins.end()) {
        joins.emplace(
            key,
            Join{point, normal}
        );
    }
    else {
        found->second.normalSum = add(
            found->second.normalSum,
            normal
        );
    }
}

void addSegment(
    std::vector<Segment>& segments,
    std::map<std::array<long long, 2>, Join>& joins,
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

    segments.push_back({
        a,
        b,
        normal
    });

    addJoin(joins, a, normal);
    addJoin(joins, b, normal);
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

    double cross =
        direction.x * (opposite.y - a.y) -
        direction.y * (opposite.x - a.x);

    if (cross > 0.0) {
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

// Получаем только внешние рёбра триангуляции.
// Внутренние рёбра не должны превращаться в обводку.
void buildFromTriangles(
    std::vector<ShapeTriangle> const& triangles,
    std::vector<Segment>& segments,
    std::map<std::array<long long, 2>, Join>& joins
) {
    struct EdgeData {
        Vec2 a;
        Vec2 b;
        Vec2 opposite;
        int count = 0;
    };

    std::map<
        std::array<long long, 4>,
        EdgeData
    > edges;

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
                    EdgeData{
                        va,
                        vb,
                        vc,
                        1
                    }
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
            joins,
            edge.a,
            edge.b,
            normal
        );
    }
}

// Обработка контуров, включая отверстия.
// Используется в том числе Text Studio.
void buildFromContours(
    std::vector<std::vector<ShapePoint>> const& contours,
    std::vector<Segment>& segments,
    std::map<std::array<long long, 2>, Join>& joins
) {
    for (
        size_t ringIndex = 0;
        ringIndex < contours.size();
        ringIndex++
    ) {
        auto const& ring = contours[ringIndex];

        if (ring.size() < 3) {
            continue;
        }

        double area = ringArea(ring);

        if (std::abs(area) < EPSILON) {
            continue;
        }

        int depth = 0;

        for (
            size_t other = 0;
            other < contours.size();
            other++
        ) {
            if (other == ringIndex) {
                continue;
            }

            if (
                std::abs(ringArea(contours[other])) >
                    std::abs(area) &&
                pointInsideRing(
                    ring.front(),
                    contours[other]
                )
            ) {
                depth++;
            }
        }

        bool isHole = (depth % 2) != 0;

        double orientation =
            area > 0.0 ? 1.0 : -1.0;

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
                joins,
                va,
                vb,
                normal
            );
        }
    }
}

double positiveDegrees(double radians) {
    double degrees = radians * 180.0 / PI;

    degrees = std::fmod(degrees, 360.0);

    if (degrees < 0.0) {
        degrees += 360.0;
    }

    return degrees;
}

// Преобразование параллелограмма в декоративный
// квадратный объект по принципу Allium.
GameObject* createAlliumParallelogram(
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

    if (
        iLength < 0.001 ||
        jLength < 0.001
    ) {
        return nullptr;
    }

    double rotationY =
        -std::atan2(i.y, i.x);

    double rotationX =
        PI * 0.5 - std::atan2(j.y, j.x);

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
        static_cast<float>(
            positiveDegrees(rotationX)
        )
    );

    object->setRotationY(
        static_cast<float>(
            positiveDegrees(rotationY)
        )
    );

    object->updateCustomScaleX(
        static_cast<float>(iLength)
    );

    object->updateCustomScaleY(
        static_cast<float>(jLength)
    );

    // Белый цвет, как у стандартной кисти Allium.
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

// Круглые соединения между сегментами.
// Они закрывают углы и не дают появляться щелям.
GameObject* createAlliumCircle(
    LevelEditorLayer* editor,
    Vec2 center,
    double radius,
    cocos2d::CCArray* output
) {
    if (
        !editor ||
        !output ||
        radius < EPSILON
    ) {
        return nullptr;
    }

    auto object = editor->createObject(
        CIRCLE_OBJECT_ID,
        cocos2d::CCPoint(
            static_cast<float>(center.x),
            static_cast<float>(center.y)
        ),
        false
    );

    if (!object) {
        return nullptr;
    }

    float scale = static_cast<float>(
        (radius * 2.0) / CIRCLE_SIZE
    );

    object->updateCustomScaleX(scale);
    object->updateCustomScaleY(scale);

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

bool generateGeometry(
    std::vector<Segment> const& segments,
    std::map<std::array<long long, 2>, Join> const& joins
) {
    auto editor = LevelEditorLayer::get();
    auto ui = EditorUI::get();

    if (
        !editor ||
        !editor->m_objectLayer ||
        !ui ||
        segments.empty()
    ) {
        return false;
    }

    auto objects = cocos2d::CCArray::create();

    if (!objects) {
        return false;
    }

    // SIZE задаёт реальную ширину полосы.
    double width = std::max(
        1.0,
        static_cast<double>(
            g_shapeOutlineSettings.scale * SQUARE_SIZE
        )
    );

    double halfWidth = width * 0.5;
    double offset = g_shapeOutlineSettings.offset;

    // Один непрерывный параллелограмм на каждое ребро.
    for (auto const& segment : segments) {
        Vec2 shift = mul(segment.normal, offset);

        Vec2 a = add(segment.a, shift);
        Vec2 b = add(segment.b, shift);

        Vec2 side = mul(
            segment.normal,
            halfWidth
        );

        createAlliumParallelogram(
            editor,
            add(a, side),
            add(b, side),
            sub(a, side),
            objects
        );
    }

    // Заполняем стыки кругами.
    for (auto const& entry : joins) {
        auto const& join = entry.second;

        Vec2 normal = normalize(join.normalSum);

        if (length(normal) < EPSILON) {
            normal = {0.0, 1.0};
        }

        Vec2 center = add(
            join.point,
            mul(normal, offset)
        );

        createAlliumCircle(
            editor,
            center,
            halfWidth,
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
        "Polygon Outline: generated {} Allium geometry objects",
        objects->count()
    );

    return true;
}

bool generateFromTriangles(
    std::vector<ShapeTriangle> const& triangles
) {
    std::vector<Segment> segments;

    std::map<
        std::array<long long, 2>,
        Join
    > joins;

    buildFromTriangles(
        triangles,
        segments,
        joins
    );

    return generateGeometry(
        segments,
        joins
    );
}

bool generateFromContours(
    std::vector<std::vector<ShapePoint>> const& contours
) {
    std::vector<Segment> segments;

    std::map<
        std::array<long long, 2>,
        Join
    > joins;

    buildFromContours(
        contours,
        segments,
        joins
    );

    return generateGeometry(
        segments,
        joins
    );
}

} // namespace

void loadShapeOutlineMode() {
    g_shapeOutlineSettings.polygonMode =
        Mod::get()->getSavedValue<bool>(
            "shape-outline-polygon-mode",
            false
        );
}

void saveShapeOutlineMode() {
    Mod::get()->setSavedValue(
        "shape-outline-polygon-mode",
        g_shapeOutlineSettings.polygonMode
    );
}

bool shapeOutlineGenerateConfiguredFromTriangles(
    std::vector<ShapeTriangle> const& triangles
) {
    loadShapeOutlineMode();

    if (!g_shapeOutlineSettings.enabled) {
        return true;
    }

    if (!g_shapeOutlineSettings.polygonMode) {
        return shapeOutlineGenerateFromTriangles(
            triangles
        );
    }

    return generateFromTriangles(
        triangles
    );
}

bool shapeOutlineGenerateConfiguredFromContours(
    std::vector<std::vector<ShapePoint>> const& contours
) {
    loadShapeOutlineMode();

    if (!g_shapeOutlineSettings.enabled) {
        return true;
    }

    if (!g_shapeOutlineSettings.polygonMode) {
        return shapeOutlineGenerateFromContours(
            contours
        );
    }

    return generateFromContours(
        contours
    );
}

bool shapeOutlineGenerateConfiguredFromPolygon(
    std::vector<ShapePoint> const& polygon
) {
    if (polygon.size() < 3) {
        return false;
    }

    return shapeOutlineGenerateConfiguredFromContours({
        polygon
    });
}

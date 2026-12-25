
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
constexpr double OBJECT_SIZE = 30.0;

struct Vec2 {
    double x = 0.0;
    double y = 0.0;
};

struct BoundaryEdge {
    ShapePoint a;
    ShapePoint b;
    ShapePoint opposite;
    int count = 0;
};

struct Stamp {
    Vec2 a;
    Vec2 b;
    Vec2 normal;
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

double length(Vec2 value) {
    return std::sqrt(
        value.x * value.x +
        value.y * value.y
    );
}

Vec2 normalize(Vec2 value) {
    double len = length(value);

    if (len < EPSILON) {
        return {};
    }

    return mul(value, 1.0 / len);
}

double ringArea(
    std::vector<ShapePoint> const& ring
) {
    double result = 0.0;

    for (size_t i = 0; i < ring.size(); i++) {
        auto const& a = ring[i];
        auto const& b = ring[(i + 1) % ring.size()];

        result += a.x * b.y - b.x * a.y;
    }

    return result * 0.5;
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

std::array<long long, 4> makeEdgeKey(
    ShapePoint const& a,
    ShapePoint const& b
) {
    auto quantize = [](double value) {
        return static_cast<long long>(
            std::llround(value * 1000.0)
        );
    };

    std::array<long long, 2> first{
        quantize(a.x),
        quantize(a.y)
    };

    std::array<long long, 2> second{
        quantize(b.x),
        quantize(b.y)
    };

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

std::vector<BoundaryEdge> getBoundaryEdges(
    std::vector<ShapeTriangle> const& triangles
) {
    std::map<
        std::array<long long, 4>,
        BoundaryEdge
    > edges;

    for (auto const& triangle : triangles) {
        for (int i = 0; i < 3; i++) {
            auto const& a = triangle.points[i];
            auto const& b = triangle.points[(i + 1) % 3];
            auto const& opposite = triangle.points[(i + 2) % 3];

            auto key = makeEdgeKey(a, b);

            auto found = edges.find(key);

            if (found == edges.end()) {
                edges[key] = BoundaryEdge{
                    a,
                    b,
                    opposite,
                    1
                };
            }
            else {
                found->second.count++;
            }
        }
    }

    std::vector<BoundaryEdge> result;

    for (auto const& entry : edges) {
        if (entry.second.count == 1) {
            result.push_back(entry.second);
        }
    }

    return result;
}

Vec2 getTriangleEdgeNormal(
    BoundaryEdge const& edge
) {
    Vec2 a{
        edge.a.x,
        edge.a.y
    };

    Vec2 b{
        edge.b.x,
        edge.b.y
    };

    Vec2 opposite{
        edge.opposite.x,
        edge.opposite.y
    };

    Vec2 direction = sub(b, a);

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

void appendSegmentStamps(
    std::vector<Stamp>& output,
    Vec2 a,
    Vec2 b,
    Vec2 normal,
    double spacing
) {
    Vec2 direction = sub(b, a);
    double len = length(direction);

    if (len < EPSILON) {
        return;
    }

    size_t count = std::max<size_t>(
        1,
        static_cast<size_t>(
            std::ceil(len / spacing)
        )
    );

    for (size_t i = 0; i < count; i++) {
        double t0 =
            static_cast<double>(i) / count;

        double t1 =
            static_cast<double>(i + 1) / count;

        Vec2 start = add(
            a,
            mul(direction, t0)
        );

        Vec2 end = add(
            a,
            mul(direction, t1)
        );

        output.push_back({
            start,
            end,
            normal
        });
    }
}

Vec2 pointAtDistance(
    std::vector<ShapePoint> const& ring,
    std::vector<double> const& cumulative,
    double distance
) {
    size_t count = ring.size();

    if (count < 2) {
        return {};
    }

    double perimeter = cumulative.back();

    if (perimeter < EPSILON) {
        return {};
    }

    distance = std::fmod(distance, perimeter);

    if (distance < 0.0) {
        distance += perimeter;
    }

    for (size_t i = 0; i < count; i++) {
        double startDistance = cumulative[i];
        double endDistance = cumulative[i + 1];

        if (distance > endDistance) {
            continue;
        }

        double segmentLength =
            endDistance - startDistance;

        if (segmentLength < EPSILON) {
            continue;
        }

        double t =
            (distance - startDistance) /
            segmentLength;

        Vec2 a{
            ring[i].x,
            ring[i].y
        };

        Vec2 b{
            ring[(i + 1) % count].x,
            ring[(i + 1) % count].y
        };

        return add(
            a,
            mul(sub(b, a), t)
        );
    }

    return {
        ring.front().x,
        ring.front().y
    };
}

// Равномерно распределяем квадратики по всему контуру.
// Благодаря этому короткие сегменты кривых не создают
// отдельный объект каждый раз.
void appendContourStamps(
    std::vector<Stamp>& output,
    std::vector<ShapePoint> const& ring,
    double spacing,
    bool isHole
) {
    if (ring.size() < 3) {
        return;
    }

    std::vector<double> cumulative;
    cumulative.reserve(ring.size() + 1);

    cumulative.push_back(0.0);

    for (size_t i = 0; i < ring.size(); i++) {
        Vec2 a{
            ring[i].x,
            ring[i].y
        };

        Vec2 b{
            ring[(i + 1) % ring.size()].x,
            ring[(i + 1) % ring.size()].y
        };

        cumulative.push_back(
            cumulative.back() + length(sub(b, a))
        );
    }

    double perimeter = cumulative.back();

    if (perimeter < EPSILON) {
        return;
    }

    double signedArea = ringArea(ring);

    if (std::abs(signedArea) < EPSILON) {
        return;
    }

    double orientation =
        signedArea > 0.0 ? 1.0 : -1.0;

    if (isHole) {
        orientation *= -1.0;
    }

    size_t count = std::max<size_t>(
        1,
        static_cast<size_t>(
            std::ceil(perimeter / spacing)
        )
    );

    double actualSpacing =
        perimeter / static_cast<double>(count);

    for (size_t i = 0; i < count; i++) {
        double startDistance =
            i * actualSpacing;

        double endDistance =
            (i + 1) * actualSpacing;

        Vec2 a = pointAtDistance(
            ring,
            cumulative,
            startDistance
        );

        Vec2 b = pointAtDistance(
            ring,
            cumulative,
            endDistance
        );

        Vec2 direction = normalize(sub(b, a));

        if (length(direction) < EPSILON) {
            continue;
        }

        Vec2 normal{
            direction.y * orientation,
            -direction.x * orientation
        };

        output.push_back({
            a,
            b,
            normal
        });
    }
}

std::vector<Stamp> buildContourStamps(
    std::vector<std::vector<ShapePoint>> const& contours
) {
    std::vector<Stamp> result;

    double spacing = std::max(
        4.0,
        static_cast<double>(
            g_shapeOutlineSettings.spacing
        )
    );

    for (size_t ringIndex = 0;
         ringIndex < contours.size();
         ringIndex++) {

        auto const& ring = contours[ringIndex];

        if (ring.size() < 3) {
            continue;
        }

        double area = std::abs(ringArea(ring));

        if (area < EPSILON) {
            continue;
        }

        int depth = 0;

        for (size_t other = 0;
             other < contours.size();
             other++) {

            if (other == ringIndex) {
                continue;
            }

            if (
                std::abs(ringArea(contours[other])) > area &&
                pointInsideRing(
                    ring.front(),
                    contours[other]
                )
            ) {
                depth++;
            }
        }

        bool isHole = (depth % 2) != 0;

        appendContourStamps(
            result,
            ring,
            spacing,
            isHole
        );
    }

    return result;
}

std::vector<Stamp> buildTriangleStamps(
    std::vector<ShapeTriangle> const& triangles
) {
    std::vector<Stamp> result;

    double spacing = std::max(
        4.0,
        static_cast<double>(
            g_shapeOutlineSettings.spacing
        )
    );

    auto edges = getBoundaryEdges(triangles);

    for (auto const& edge : edges) {
        Vec2 a{
            edge.a.x,
            edge.a.y
        };

        Vec2 b{
            edge.b.x,
            edge.b.y
        };

        Vec2 normal = getTriangleEdgeNormal(edge);

        appendSegmentStamps(
            result,
            a,
            b,
            normal,
            spacing
        );
    }

    return result;
}

bool createSquareStamp(
    Stamp const& stamp,
    cocos2d::CCArray* objects,
    int colorID
) {
    auto editor = LevelEditorLayer::get();

    if (!editor || !objects) {
        return false;
    }

    Vec2 direction = sub(stamp.b, stamp.a);
    double segmentLength = length(direction);

    if (segmentLength < EPSILON) {
        return false;
    }

    Vec2 tangent = normalize(direction);

    double width = std::max(
        1.0,
        static_cast<double>(
            g_shapeOutlineSettings.scale * OBJECT_SIZE
        )
    );

    // Небольшое перекрытие соседних квадратиков
    // помогает избежать щелей на стыках.
    double overlap = std::min(
        width * 0.25,
        segmentLength * 0.25
    );

    double finalLength =
        segmentLength + overlap * 2.0;

    Vec2 center = mul(
        add(stamp.a, stamp.b),
        0.5
    );

    center = add(
        center,
        mul(
            normalize(stamp.normal),
            g_shapeOutlineSettings.offset
        )
    );

    float angle = static_cast<float>(
        -std::atan2(tangent.y, tangent.x) *
        180.0 / PI
    );

    cocos2d::CCPoint position(
        static_cast<float>(center.x),
        static_cast<float>(center.y)
    );

    // ID 1 — обычный квадратный блок GD.
    auto object = editor->createObject(
        1,
        position,
        false
    );

    if (!object) {
        return false;
    }

    object->setRotation(angle);

    object->updateCustomScaleX(
        static_cast<float>(
            finalLength / OBJECT_SIZE
        )
    );

    object->updateCustomScaleY(
        static_cast<float>(
            width / OBJECT_SIZE
        )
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

    return true;
}

bool generatePolygonGeometry(
    std::vector<Stamp> const& stamps
) {
    auto editor = LevelEditorLayer::get();
    auto ui = EditorUI::get();

    if (
        !editor ||
        !editor->m_objectLayer ||
        !ui
    ) {
        return false;
    }

    if (stamps.empty()) {
        return false;
    }

    auto objects = cocos2d::CCArray::create();

    if (!objects) {
        return false;
    }

    int colorID = 0;

    if (
        ui->m_selectedObject &&
        ui->m_selectedObject->m_baseColor
    ) {
        colorID =
            ui->m_selectedObject->m_baseColor->m_colorID;
    }

    for (auto const& stamp : stamps) {
        createSquareStamp(
            stamp,
            objects,
            colorID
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
        "Polygon Outline: generated {} stretched squares",
        objects->count()
    );

    return true;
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
        return shapeOutlineGenerateFromTriangles(triangles);
    }

    auto stamps = buildTriangleStamps(triangles);

    return generatePolygonGeometry(stamps);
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

    auto stamps = buildContourStamps(contours);

    return generatePolygonGeometry(stamps);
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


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
constexpr double OBJECT_SCALE = 30.0;

struct Vec2 {
    double x = 0.0;
    double y = 0.0;
};

Vec2 add(Vec2 a, Vec2 b) {
    return {a.x + b.x, a.y + b.y};
}

Vec2 sub(Vec2 a, Vec2 b) {
    return {a.x - b.x, a.y - b.y};
}

Vec2 mul(Vec2 a, double s) {
    return {a.x * s, a.y * s};
}

double dot(Vec2 a, Vec2 b) {
    return a.x * b.x + a.y * b.y;
}

double length(Vec2 a) {
    return std::sqrt(dot(a, a));
}

Vec2 normalize(Vec2 a) {
    double l = length(a);

    if (l < EPSILON) {
        return {};
    }

    return mul(a, 1.0 / l);
}

double area(std::vector<ShapePoint> const& ring) {
    double result = 0.0;

    for (size_t i = 0; i < ring.size(); i++) {
        auto const& a = ring[i];
        auto const& b = ring[(i + 1) % ring.size()];

        result += a.x * b.y - b.x * a.y;
    }

    return result * 0.5;
}

using TrianglePoints = std::array<ShapePoint, 3>;

void addTriangle(
    std::vector<TrianglePoints>& output,
    Vec2 a,
    Vec2 b,
    Vec2 c
) {
    double ab = length(sub(b, a));
    double ac = length(sub(c, a));

    if (ab < EPSILON || ac < EPSILON) {
        return;
    }

    double cross =
        (b.x - a.x) * (c.y - a.y) -
        (b.y - a.y) * (c.x - a.x);

    if (std::abs(cross) < EPSILON) {
        return;
    }

    output.push_back({
        ShapePoint{a.x, a.y},
        ShapePoint{b.x, b.y},
        ShapePoint{c.x, c.y}
    });
}

std::vector<TrianglePoints> buildContourTriangles(
    std::vector<std::vector<ShapePoint>> const& contours
) {
    std::vector<TrianglePoints> result;

    double halfWidth =
        std::max(0.5, static_cast<double>(
            g_shapeOutlineSettings.scale * 15.f
        ));

    double offset =
        static_cast<double>(g_shapeOutlineSettings.offset);

    for (auto const& ring : contours) {
        size_t count = ring.size();

        if (count < 3) {
            continue;
        }

        double signedArea = area(ring);

        if (std::abs(signedArea) < EPSILON) {
            continue;
        }

        // Для CCW-контура внешняя нормаль направлена вправо.
        double orientation = signedArea > 0.0 ? 1.0 : -1.0;

        std::vector<Vec2> normals(count);

        for (size_t i = 0; i < count; i++) {
            Vec2 a{ring[i].x, ring[i].y};
            Vec2 b{
                ring[(i + 1) % count].x,
                ring[(i + 1) % count].y
            };

            Vec2 direction = normalize(sub(b, a));

            normals[i] = {
                direction.y * orientation,
                -direction.x * orientation
            };
        }

        // Рассчитываем соединения на вершинах,
        // чтобы полосы не расходились на углах.
        std::vector<Vec2> outer(count);
        std::vector<Vec2> inner(count);

        for (size_t i = 0; i < count; i++) {
            Vec2 previous = normals[
                (i + count - 1) % count
            ];

            Vec2 next = normals[i];

            Vec2 average = normalize(add(previous, next));

            double denominator = dot(average, next);

            double miterLength = halfWidth;

            if (std::abs(denominator) > 0.15) {
                miterLength =
                    halfWidth / denominator;
            }

            // Ограничиваем острые углы.
            miterLength = std::clamp(
                miterLength,
                -halfWidth * 4.0,
                halfWidth * 4.0
            );

            Vec2 center{
                ring[i].x,
                ring[i].y
            };

            Vec2 miter = mul(average, miterLength);

            Vec2 offsetNormal = mul(
                average,
                offset / std::max(
                    0.15,
                    std::abs(denominator)
                )
            );

            outer[i] = add(
                add(center, offsetNormal),
                miter
            );

            inner[i] = add(
                add(center, offsetNormal),
                mul(miter, -1.0)
            );
        }

        for (size_t i = 0; i < count; i++) {
            size_t next = (i + 1) % count;

            // Один четырёхугольник на сегмент,
            // разделённый на два треугольника.
            addTriangle(
                result,
                outer[i],
                outer[next],
                inner[next]
            );

            addTriangle(
                result,
                outer[i],
                inner[next],
                inner[i]
            );
        }
    }

    return result;
}

bool createTriangleObject(
    ShapeTriangle const& triangle,
    cocos2d::CCArray* objects,
    int colorID
) {
    auto editor = LevelEditorLayer::get();

    if (!editor || !objects) {
        return false;
    }

    auto const& p1 = triangle.points[0];
    auto const& p2 = triangle.points[1];
    auto const& p3 = triangle.points[2];

    double ix = (p1.x - p3.x) / OBJECT_SCALE;
    double iy = (p1.y - p3.y) / OBJECT_SCALE;

    double jx = (p2.x - p1.x) / OBJECT_SCALE;
    double jy = (p2.y - p1.y) / OBJECT_SCALE;

    double scaleX = std::sqrt(ix * ix + iy * iy);
    double scaleY = std::sqrt(jx * jx + jy * jy);

    if (scaleX < EPSILON || scaleY < EPSILON) {
        return false;
    }

    double rotationY = std::atan2(-iy, ix);
    double rotationX = std::atan2(jx, jy);

    cocos2d::CCPoint position(
        static_cast<float>((p2.x + p3.x) * 0.5),
        static_cast<float>((p2.y + p3.y) * 0.5)
    );

    auto object = editor->createObject(
        693,
        position,
        false
    );

    if (!object) {
        return false;
    }

    object->setRotationX(
        static_cast<float>(rotationX * 180.0 / PI)
    );

    object->setRotationY(
        static_cast<float>(rotationY * 180.0 / PI)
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

    return true;
}

bool generatePolygonGeometry(
    std::vector<std::vector<ShapePoint>> const& contours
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

    auto triangles = buildContourTriangles(contours);

    if (triangles.empty()) {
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

    for (auto const& triangle : triangles) {
        ShapeTriangle shapeTriangle;
        shapeTriangle.points = triangle;

        createTriangleObject(
            shapeTriangle,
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
        "Polygon Outline: generated {} triangles",
        objects->count()
    );

    return true;
}

std::vector<std::vector<ShapePoint>> contoursFromTriangles(
    std::vector<ShapeTriangle> const& triangles
) {
    struct Edge {
        ShapePoint a;
        ShapePoint b;
        int count = 0;
    };

    auto key = [](ShapePoint const& a, ShapePoint const& b) {
        auto q = [](double value) {
            return static_cast<long long>(
                std::llround(value * 1000.0)
            );
        };

        std::array<long long, 2> first{
            q(a.x), q(a.y)
        };

        std::array<long long, 2> second{
            q(b.x), q(b.y)
        };

        if (second < first) {
            std::swap(first, second);
        }

        return std::array<long long, 4>{
            first[0], first[1],
            second[0], second[1]
        };
    };

    std::map<
        std::array<long long, 4>,
        Edge
    > edges;

    for (auto const& triangle : triangles) {
        for (int i = 0; i < 3; i++) {
            auto const& a = triangle.points[i];
            auto const& b = triangle.points[(i + 1) % 3];

            auto k = key(a, b);

            auto found = edges.find(k);

            if (found == edges.end()) {
                edges[k] = Edge{a, b, 1};
            }
            else {
                found->second.count++;
            }
        }
    }

    // Для полигонального режима строим полосы
    // непосредственно по внешним рёбрам треугольной заливки.
    // Каждое ребро будет отдельным замкнутым контуром-полосой.
    std::vector<std::vector<ShapePoint>> result;

    for (auto const& entry : edges) {
        auto const& edge = entry.second;

        if (edge.count != 1) {
            continue;
        }

        result.push_back({
            edge.a,
            edge.b,
            ShapePoint{
                edge.b.x + 0.0001,
                edge.b.y + 0.0001
            }
        });
    }

    return result;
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

    // В этом случае используем рёбра границы заливки.
    // Передаём их как отдельные контуры генератору полос.
    auto contours = contoursFromTriangles(triangles);

    if (contours.empty()) {
        return false;
    }

    return generatePolygonGeometry(contours);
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

    return generatePolygonGeometry(contours);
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

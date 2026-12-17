
#pragma once

#include <array>
#include <cstddef>
#include <vector>

// Точка фигуры
struct ShapePoint {
    double x = 0.0;
    double y = 0.0;

    bool operator==(ShapePoint const& other) const {
        return x == other.x && y == other.y;
    }
};

// Треугольник, полученный при разбиении фигуры
struct ShapeTriangle {
    std::array<ShapePoint, 3> points;
};

// Данные многоугольника
struct ShapePolygon {
    std::vector<ShapePoint> vertices;
    bool closed = false;
};

namespace shape_editor {

    // Площадь многоугольника со знаком
    double signedArea(
        std::vector<ShapePoint> const& points
    );

    // Квадрат расстояния между точками
    double distanceSquared(
        ShapePoint const& a,
        ShapePoint const& b
    );

    // Проверка корректности фигуры
    bool isValidPolygon(
        std::vector<ShapePoint> const& points
    );

    // Разбиение многоугольника на треугольники
    std::vector<ShapeTriangle> triangulate(
        std::vector<ShapePoint> points
    );
}

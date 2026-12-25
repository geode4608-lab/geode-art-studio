#include "FillTool.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "ShapeEditorCore.hpp"

using namespace geode::prelude;

namespace {

    constexpr int GRID_SIZE = 1024;
    constexpr double CELL_SIZES[] = {
        0.5,
        1.0,
        2.0,
        3.0
    };

    constexpr int MAX_CLOSE_RADIUS = 3;

    bool g_fillActive = false;
    CCSprite* g_fillButtonBackground = nullptr;
    LevelEditorLayer* g_lastEditor = nullptr;

    enum class ObjectShape {
        Quad,
        Triangle,
        Circle
    };

    struct Vec2 {
        double x = 0.0;
        double y = 0.0;
    };

    struct ObjectQuad {
        std::array<Vec2, 4> corners;

        Vec2 min;
        Vec2 max;

        ObjectShape shape = ObjectShape::Quad;
    };

    struct BoundaryEdge {
        int ax;
        int ay;
        int bx;
        int by;
    };

    enum class FillStatus {
        Success,
        Leak,
        NoSeed,
        TooSmall
    };

    struct FillOutcome {
        FillStatus status = FillStatus::NoSeed;
        double cellSize = 1.0;

        std::vector<std::uint8_t> region;
        std::vector<int> cells;
    };


    // --------------------------------------------------------
    // BASIC HELPERS
    // --------------------------------------------------------

    std::uint64_t vertexKey(int x, int y) {
        return
            (static_cast<std::uint64_t>(
                static_cast<std::uint32_t>(x)
            ) << 32) |
            static_cast<std::uint32_t>(y);
    }


    void showFillError(char const* message) {
        FLAlertLayer::create(
            "FILL TOOL",
            message,
            "OK"
        )->show();
    }


    double cross(
        Vec2 const& a,
        Vec2 const& b
    ) {
        return a.x * b.y - a.y * b.x;
    }


    Vec2 subtract(
        Vec2 const& a,
        Vec2 const& b
    ) {
        return {
            a.x - b.x,
            a.y - b.y
        };
    }


    // --------------------------------------------------------
    // EXACT OBJECT BOUNDS
    // --------------------------------------------------------

    bool computeObjectQuad(
        GameObject* object,
        LevelEditorLayer* editor,
        ObjectQuad& output
    ) {
        if (!object || !editor || !editor->m_objectLayer) {
            return false;
        }

        auto size = object->getContentSize();

        double width = size.width;
        double height = size.height;

        if (width <= 0.01 || height <= 0.01) {
            return false;
        }

        auto transform = object->nodeToWorldTransform();

        float localX[4] = {
            0.f,
            static_cast<float>(width),
            static_cast<float>(width),
            0.f
        };

        float localY[4] = {
            0.f,
            0.f,
            static_cast<float>(height),
            static_cast<float>(height)
        };

        if (object->m_objectID == 693) {
            output.shape = ObjectShape::Triangle;
        }
        else if (object->m_objectID == 725) {
            output.shape = ObjectShape::Circle;
        }
        else {
            output.shape = ObjectShape::Quad;
        }

        output.min = {
            std::numeric_limits<double>::max(),
            std::numeric_limits<double>::max()
        };

        output.max = {
            std::numeric_limits<double>::lowest(),
            std::numeric_limits<double>::lowest()
        };

        for (int i = 0; i < 4; ++i) {
            auto world = cocos2d::CCPointApplyAffineTransform(
                cocos2d::CCPoint{
                    localX[i],
                    localY[i]
                },
                transform
            );

            auto local =
                editor->m_objectLayer->convertToNodeSpace(world);

            output.corners[i] = {
                local.x,
                local.y
            };

            output.min.x = std::min(
                output.min.x,
                output.corners[i].x
            );

            output.min.y = std::min(
                output.min.y,
                output.corners[i].y
            );

            output.max.x = std::max(
                output.max.x,
                output.corners[i].x
            );

            output.max.y = std::max(
                output.max.y,
                output.corners[i].y
            );
        }

        return true;
    }


    bool pointInObjectShape(
        Vec2 const& point,
        ObjectQuad const& quad
    ) {
        Vec2 origin = quad.corners[0];

        Vec2 axisX = subtract(
            quad.corners[1],
            origin
        );

        Vec2 axisY = subtract(
            quad.corners[3],
            origin
        );

        Vec2 delta = subtract(
            point,
            origin
        );

        double determinant = cross(
            axisX,
            axisY
        );

        if (std::abs(determinant) < 1e-9) {
            return false;
        }

        double u = cross(
            delta,
            axisY
        ) / determinant;

        double v = cross(
            axisX,
            delta
        ) / determinant;

        constexpr double epsilon = 1e-6;

        if (
            u < -epsilon ||
            u > 1.0 + epsilon ||
            v < -epsilon ||
            v > 1.0 + epsilon
        ) {
            return false;
        }

        if (quad.shape == ObjectShape::Triangle) {
            return u + epsilon >= v;
        }

        if (quad.shape == ObjectShape::Circle) {
            double dx = u - 0.5;
            double dy = v - 0.5;

            return
                dx * dx + dy * dy <=
                0.25 + epsilon;
        }

        return true;
    }


    std::vector<ObjectQuad> collectObjects(
        LevelEditorLayer* editor,
        Vec2 const& point
    ) {
        std::vector<ObjectQuad> objects;

        if (!editor || !editor->m_objects) {
            return objects;
        }

        double maximumHalf =
            GRID_SIZE *
            CELL_SIZES[std::size(CELL_SIZES) - 1] *
            0.5;

        objects.reserve(editor->m_objects->count());

        for (
            unsigned int i = 0;
            i < editor->m_objects->count();
            ++i
        ) {
            auto object = static_cast<GameObject*>(
                editor->m_objects->objectAtIndex(i)
            );

            if (!object || !object->isVisible()) {
                continue;
            }

            ObjectQuad quad;

            if (!computeObjectQuad(
                object,
                editor,
                quad
            )) {
                continue;
            }

            // Не обрабатываем объекты,
            // которые заведомо далеко от области поиска.

            if (
                quad.max.x < point.x - maximumHalf ||
                quad.min.x > point.x + maximumHalf ||
                quad.max.y < point.y - maximumHalf ||
                quad.min.y > point.y + maximumHalf
            ) {
                continue;
            }

            objects.push_back(quad);
        }

        return objects;
    }


    // --------------------------------------------------------
    // RASTERIZE OBJECTS
    // --------------------------------------------------------

    void rasterizeObjects(
        std::vector<ObjectQuad> const& objects,
        Vec2 const& point,
        double cellSize,
        std::vector<std::uint8_t>& blocked
    ) {
        double half =
            GRID_SIZE * cellSize * 0.5;

        double left = point.x - half;
        double top = point.y + half;

        blocked.assign(
            static_cast<std::size_t>(GRID_SIZE) * GRID_SIZE,
            0
        );

        for (auto const& quad : objects) {
            if (
                quad.max.x < left ||
                quad.min.x > left + GRID_SIZE * cellSize ||
                quad.max.y < top - GRID_SIZE * cellSize ||
                quad.min.y > top
            ) {
                continue;
            }

            int x0 = std::clamp(
                static_cast<int>(
                    std::floor((quad.min.x - left) / cellSize)
                ),
                0,
                GRID_SIZE - 1
            );

            int x1 = std::clamp(
                static_cast<int>(
                    std::ceil((quad.max.x - left) / cellSize)
                ),
                0,
                GRID_SIZE - 1
            );

            int y0 = std::clamp(
                static_cast<int>(
                    std::floor((top - quad.max.y) / cellSize)
                ),
                0,
                GRID_SIZE - 1
            );

            int y1 = std::clamp(
                static_cast<int>(
                    std::ceil((top - quad.min.y) / cellSize)
                ),
                0,
                GRID_SIZE - 1
            );

            for (int y = y0; y <= y1; ++y) {
                double worldY =
                    top - (y + 0.5) * cellSize;

                std::size_t row =
                    static_cast<std::size_t>(y) * GRID_SIZE;

                for (int x = x0; x <= x1; ++x) {
                    double worldX =
                        left + (x + 0.5) * cellSize;

                    if (pointInObjectShape(
                        { worldX, worldY },
                        quad
                    )) {
                        blocked[row + x] = 1;
                    }
                }
            }
        }
    }


    // --------------------------------------------------------
    // CLOSE SMALL GAPS
    // --------------------------------------------------------

    void dilateMask(
        std::vector<std::uint8_t>& mask
    ) {
        std::vector<std::uint8_t> expanded = mask;

        for (int y = 0; y < GRID_SIZE; ++y) {
            std::size_t row =
                static_cast<std::size_t>(y) * GRID_SIZE;

            for (int x = 0; x < GRID_SIZE; ++x) {
                if (!mask[row + x]) {
                    continue;
                }

                for (int dy = -1; dy <= 1; ++dy) {
                    int ny = y + dy;

                    if (ny < 0 || ny >= GRID_SIZE) {
                        continue;
                    }

                    for (int dx = -1; dx <= 1; ++dx) {
                        int nx = x + dx;

                        if (nx < 0 || nx >= GRID_SIZE) {
                            continue;
                        }

                        expanded[
                            static_cast<std::size_t>(ny) *
                            GRID_SIZE + nx
                        ] = 1;
                    }
                }
            }
        }

        mask.swap(expanded);
    }


    int findOpenSeed(
        std::vector<std::uint8_t> const& barrier,
        int seedX,
        int seedY,
        int searchRadius
    ) {
        for (
            int radius = 0;
            radius <= searchRadius;
            ++radius
        ) {
            for (
                int dy = -radius;
                dy <= radius;
                ++dy
            ) {
                for (
                    int dx = -radius;
                    dx <= radius;
                    ++dx
                ) {
                    if (
                        std::max(
                            std::abs(dx),
                            std::abs(dy)
                        ) != radius
                    ) {
                        continue;
                    }

                    int x = seedX + dx;
                    int y = seedY + dy;

                    if (
                        x < 0 ||
                        y < 0 ||
                        x >= GRID_SIZE ||
                        y >= GRID_SIZE
                    ) {
                        continue;
                    }

                    int index = y * GRID_SIZE + x;

                    if (!barrier[index]) {
                        return index;
                    }
                }
            }
        }

        return -1;
    }


    // --------------------------------------------------------
    // FLOOD FILL
    // --------------------------------------------------------

    FillOutcome floodFillRegion(
        std::vector<std::uint8_t> const& blocked,
        Vec2 const& point,
        double cellSize
    ) {
        FillOutcome outcome;
        outcome.cellSize = cellSize;

        double half =
            GRID_SIZE * cellSize * 0.5;

        double left = point.x - half;
        double top = point.y + half;

        int seedX = std::clamp(
            static_cast<int>(
                std::floor((point.x - left) / cellSize)
            ),
            0,
            GRID_SIZE - 1
        );

        int seedY = std::clamp(
            static_cast<int>(
                std::floor((top - point.y) / cellSize)
            ),
            0,
            GRID_SIZE - 1
        );

        for (
            int closeRadius = 0;
            closeRadius <= MAX_CLOSE_RADIUS;
            ++closeRadius
        ) {
            std::vector<std::uint8_t> barrier = blocked;

            for (int step = 0; step < closeRadius; ++step) {
                dilateMask(barrier);
            }

            int seed = findOpenSeed(
                barrier,
                seedX,
                seedY,
                closeRadius + 3
            );

            if (seed < 0) {
                outcome.status = FillStatus::NoSeed;
                return outcome;
            }

            std::vector<std::uint8_t> region(
                static_cast<std::size_t>(GRID_SIZE) *
                GRID_SIZE,
                0
            );

            std::vector<int> queue;

            queue.reserve(
                static_cast<std::size_t>(GRID_SIZE) *
                GRID_SIZE / 4
            );

            region[seed] = 1;
            queue.push_back(seed);

            constexpr int DX[4] = {
                1, -1, 0, 0
            };

            constexpr int DY[4] = {
                0, 0, 1, -1
            };

            bool leaked = false;

            for (
                std::size_t head = 0;
                head < queue.size();
                ++head
            ) {
                int current = queue[head];

                int x = current % GRID_SIZE;
                int y = current / GRID_SIZE;

                // Если область дошла до края сетки,
                // значит граница не закрыта.

                if (
                    x == 0 ||
                    y == 0 ||
                    x == GRID_SIZE - 1 ||
                    y == GRID_SIZE - 1
                ) {
                    leaked = true;
                    break;
                }

                for (int d = 0; d < 4; ++d) {
                    int nx = x + DX[d];
                    int ny = y + DY[d];

                    int next =
                        ny * GRID_SIZE + nx;

                    if (
                        barrier[next] ||
                        region[next]
                    ) {
                        continue;
                    }

                    region[next] = 1;
                    queue.push_back(next);
                }
            }

            if (leaked) {
                outcome.status = FillStatus::Leak;

                if (closeRadius == MAX_CLOSE_RADIUS) {
                    return outcome;
                }

                continue;
            }

            if (queue.size() < 4) {
                outcome.status = FillStatus::TooSmall;
                return outcome;
            }

            outcome.status = FillStatus::Success;
            outcome.region = std::move(region);
            outcome.cells = std::move(queue);

            return outcome;
        }

        outcome.status = FillStatus::Leak;
        return outcome;
    }


    // --------------------------------------------------------
    // CONTOUR EXTRACTION
    // --------------------------------------------------------

    double polygonArea(
        std::vector<ShapePoint> const& points
    ) {
        if (points.size() < 3) {
            return 0.0;
        }

        double area = 0.0;

        for (
            std::size_t i = 0;
            i < points.size();
            ++i
        ) {
            auto const& a = points[i];
            auto const& b =
                points[(i + 1) % points.size()];

            area +=
                a.x * b.y -
                b.x * a.y;
        }

        return area * 0.5;
    }


    std::vector<ShapePoint> removeCollinearPoints(
        std::vector<ShapePoint> points
    ) {
        if (points.size() < 3) {
            return points;
        }

        bool changed = true;

        while (changed && points.size() >= 3) {
            changed = false;

            std::vector<ShapePoint> cleaned;
            cleaned.reserve(points.size());

            for (
                std::size_t i = 0;
                i < points.size();
                ++i
            ) {
                auto const& previous =
                    points[
                        (i + points.size() - 1) %
                        points.size()
                    ];

                auto const& current = points[i];

                auto const& next =
                    points[(i + 1) % points.size()];

                double ax = current.x - previous.x;
                double ay = current.y - previous.y;

                double bx = next.x - current.x;
                double by = next.y - current.y;

                double value = ax * by - ay * bx;

                if (std::abs(value) < 0.0001) {
                    changed = true;
                    continue;
                }

                cleaned.push_back(current);
            }

            if (cleaned.size() < 3) {
                break;
            }

            points = std::move(cleaned);
        }

        return points;
    }


    std::vector<ShapePoint> traceLargestBoundary(
        FillOutcome const& outcome,
        Vec2 const& point
    ) {
        auto const& region = outcome.region;
        auto const& cells = outcome.cells;

        std::vector<BoundaryEdge> edges;
        edges.reserve(cells.size());

        auto isInside = [&](int x, int y) {
            if (
                x < 0 ||
                y < 0 ||
                x >= GRID_SIZE ||
                y >= GRID_SIZE
            ) {
                return false;
            }

            return region[
                static_cast<std::size_t>(y) *
                GRID_SIZE + x
            ] != 0;
        };

        auto addEdge = [&](int ax, int ay, int bx, int by) {
            edges.push_back({
                ax, ay, bx, by
            });
        };

        // Строим контур именно по маске найденной области.
        // Не пытаемся угадывать его по прямоугольникам объектов.

        for (int index : cells) {
            int x = index % GRID_SIZE;
            int y = index / GRID_SIZE;

            if (!isInside(x, y - 1)) {
                addEdge(
                    x, y,
                    x + 1, y
                );
            }

            if (!isInside(x + 1, y)) {
                addEdge(
                    x + 1, y,
                    x + 1, y + 1
                );
            }

            if (!isInside(x, y + 1)) {
                addEdge(
                    x + 1, y + 1,
                    x, y + 1
                );
            }

            if (!isInside(x - 1, y)) {
                addEdge(
                    x, y + 1,
                    x, y
                );
            }
        }

        if (edges.size() < 4) {
            return {};
        }

        std::unordered_map<
            std::uint64_t,
            std::vector<std::size_t>
        > outgoing;

        outgoing.reserve(edges.size());

        for (
            std::size_t i = 0;
            i < edges.size();
            ++i
        ) {
            outgoing[
                vertexKey(
                    edges[i].ax,
                    edges[i].ay
                )
            ].push_back(i);
        }

        std::vector<bool> used(
            edges.size(),
            false
        );

        std::vector<ShapePoint> largestLoop;
        double largestArea = 0.0;

        for (
            std::size_t first = 0;
            first < edges.size();
            ++first
        ) {
            if (used[first]) {
                continue;
            }

            std::vector<ShapePoint> loop;

            int startX = edges[first].ax;
            int startY = edges[first].ay;

            std::size_t currentEdge = first;

            bool closed = false;

            for (
                std::size_t step = 0;
                step <= edges.size();
                ++step
            ) {
                if (used[currentEdge]) {
                    break;
                }

                auto const& edge = edges[currentEdge];

                used[currentEdge] = true;

                loop.push_back({
                    static_cast<double>(edge.ax),
                    static_cast<double>(edge.ay)
                });

                int endX = edge.bx;
                int endY = edge.by;

                if (
                    endX == startX &&
                    endY == startY
                ) {
                    closed = true;
                    break;
                }

                auto found = outgoing.find(
                    vertexKey(endX, endY)
                );

                if (found == outgoing.end()) {
                    break;
                }

                int incomingX = edge.bx - edge.ax;
                int incomingY = edge.by - edge.ay;

                double bestTurn =
                    -std::numeric_limits<double>::max();

                std::size_t nextEdge = edges.size();

                for (std::size_t candidate : found->second) {
                    if (used[candidate]) {
                        continue;
                    }

                    auto const& next = edges[candidate];

                    int outgoingX =
                        next.bx - next.ax;

                    int outgoingY =
                        next.by - next.ay;

                    double turn = std::atan2(
                        incomingX * outgoingY -
                        incomingY * outgoingX,

                        incomingX * outgoingX +
                        incomingY * outgoingY
                    );

                    // Предпочитаем правый поворот.
                    // Это помогает обходить углы маски.

                    if (turn > bestTurn) {
                        bestTurn = turn;
                        nextEdge = candidate;
                    }
                }

                if (nextEdge == edges.size()) {
                    break;
                }

                currentEdge = nextEdge;
            }

            if (!closed || loop.size() < 4) {
                continue;
            }

            loop = removeCollinearPoints(
                std::move(loop)
            );

            if (loop.size() < 3) {
                continue;
            }

            double area = std::abs(
                polygonArea(loop)
            );

            if (area > largestArea) {
                largestArea = area;
                largestLoop = std::move(loop);
            }
        }

        if (largestLoop.size() < 3) {
            return {};
        }

        // Перевод координат сетки обратно
        // в координаты objectLayer.

        double half =
            GRID_SIZE *
            outcome.cellSize *
            0.5;

        double left = point.x - half;
        double top = point.y + half;

        for (auto& vertex : largestLoop) {
            double pixelX = vertex.x;
            double pixelY = vertex.y;

            vertex.x =
                left + pixelX * outcome.cellSize;

            vertex.y =
                top - pixelY * outcome.cellSize;
        }

        return largestLoop;
    }


    // --------------------------------------------------------
    // CONTOUR SIMPLIFICATION
    // --------------------------------------------------------

    double pointLineDistanceSquared(
        ShapePoint const& point,
        ShapePoint const& start,
        ShapePoint const& end
    ) {
        double dx = end.x - start.x;
        double dy = end.y - start.y;
        double lengthSquared = dx * dx + dy * dy;

        if (lengthSquared <= 1e-12) {
            return shape_editor::distanceSquared(point, start);
        }

        double t = std::clamp(
            ((point.x - start.x) * dx + (point.y - start.y) * dy) /
                lengthSquared,
            0.0,
            1.0
        );

        ShapePoint projection{
            start.x + t * dx,
            start.y + t * dy
        };

        return shape_editor::distanceSquared(point, projection);
    }

    std::vector<ShapePoint> simplifyOpenContour(
        std::vector<ShapePoint> const& points,
        double tolerance
    ) {
        if (points.size() <= 2) return points;

        std::vector<bool> keep(points.size(), false);
        keep.front() = true;
        keep.back() = true;

        std::vector<std::pair<std::size_t, std::size_t>> stack;
        stack.push_back({0, points.size() - 1});

        double toleranceSquared = tolerance * tolerance;

        while (!stack.empty()) {
            auto range = stack.back();
            stack.pop_back();

            std::size_t first = range.first;
            std::size_t last = range.second;
            if (last <= first + 1) continue;

            double maximumDistance = toleranceSquared;
            std::size_t farthest = first;

            for (std::size_t i = first + 1; i < last; ++i) {
                double distance = pointLineDistanceSquared(
                    points[i],
                    points[first],
                    points[last]
                );

                if (distance > maximumDistance) {
                    maximumDistance = distance;
                    farthest = i;
                }
            }

            if (farthest != first) {
                keep[farthest] = true;
                stack.push_back({first, farthest});
                stack.push_back({farthest, last});
            }
        }

        std::vector<ShapePoint> result;
        result.reserve(points.size());

        for (std::size_t i = 0; i < points.size(); ++i) {
            if (keep[i]) result.push_back(points[i]);
        }

        return result;
    }

    std::vector<ShapePoint> simplifyClosedContour(
        std::vector<ShapePoint> const& polygon,
        double tolerance
    ) {
        if (polygon.size() <= 3) return polygon;

        // Разрезаем замкнутый контур на две открытые цепочки.
        // Затем упрощаем обе алгоритмом Ramer-Douglas-Peucker.
        std::size_t first = 0;
        std::size_t opposite = 1;
        double farthestDistance = 0.0;

        for (std::size_t i = 1; i < polygon.size(); ++i) {
            double distance = shape_editor::distanceSquared(polygon[first], polygon[i]);
            if (distance > farthestDistance) {
                farthestDistance = distance;
                opposite = i;
            }
        }

        first = opposite;
        farthestDistance = 0.0;
        opposite = (first + 1) % polygon.size();

        for (std::size_t i = 0; i < polygon.size(); ++i) {
            double distance = shape_editor::distanceSquared(polygon[first], polygon[i]);
            if (distance > farthestDistance) {
                farthestDistance = distance;
                opposite = i;
            }
        }

        std::vector<ShapePoint> firstArc;
        for (std::size_t i = first;; i = (i + 1) % polygon.size()) {
            firstArc.push_back(polygon[i]);
            if (i == opposite) break;
        }

        std::vector<ShapePoint> secondArc;
        for (std::size_t i = opposite;; i = (i + 1) % polygon.size()) {
            secondArc.push_back(polygon[i]);
            if (i == first) break;
        }

        auto simplifiedFirst = simplifyOpenContour(firstArc, tolerance);
        auto simplifiedSecond = simplifyOpenContour(secondArc, tolerance);

        std::vector<ShapePoint> result;
        result.reserve(simplifiedFirst.size() + simplifiedSecond.size());
        result.insert(result.end(), simplifiedFirst.begin(), simplifiedFirst.end());

        // Концы второй дуги уже есть в первой, добавляем только внутренние точки.
        for (std::size_t i = 1; i + 1 < simplifiedSecond.size(); ++i) {
            result.push_back(simplifiedSecond[i]);
        }

        return result.size() >= 3 ? result : polygon;
    }


    // --------------------------------------------------------
    // SHAPE EDITOR
    // --------------------------------------------------------

    void applyPolygon(
        std::vector<ShapePoint> const& polygon
    ) {
        // Уменьшаем число редактируемых вершин, сохраняя исходный контур,
        // если упрощённый вариант вдруг окажется некорректным.
        auto simplified = simplifyClosedContour(polygon, 2.5);

        if (
            simplified.size() < 3 ||
            !shape_editor::isValidPolygon(simplified)
        ) {
            simplified = polygon;
        }

        shapeEditorAddFillDrawing(simplified);
    }

}


// ------------------------------------------------------------
// PUBLIC API
// ------------------------------------------------------------

namespace fill_tool {

    void setActive(bool active) {
        g_fillActive = active;
        updateButtonVisual();
    }


    bool isActive() {
        return g_fillActive;
    }


    void setButtonBackground(CCSprite* background) {
        g_fillButtonBackground = background;
        updateButtonVisual();
    }


    void updateButtonVisual() {
        if (!g_fillButtonBackground) {
            return;
        }

        g_fillButtonBackground->setColor(
            g_fillActive
                ? ccc3(75, 75, 75)
                : ccc3(155, 220, 255)
        );
    }


    bool generateAt(ShapePoint point) {
        auto editor = LevelEditorLayer::get();

        if (
            !editor ||
            !editor->m_objectLayer ||
            !editor->m_objects
        ) {
            showFillError(
                "EDITOR IS NOT READY."
            );

            return false;
        }

        // Чертежи относятся к конкретному открытому уровню.
        // При переходе в другой LevelEditorLayer не переносим их туда.
        if (g_lastEditor && g_lastEditor != editor) {
            shapeEditorClearFillDrawings();
        }
        g_lastEditor = editor;

        // Получаем реальные контуры объектов уровня.

        auto objects = collectObjects(
            editor,
            {
                point.x,
                point.y
            }
        );

        if (objects.empty()) {
            showFillError(
                "NO LEVEL OBJECTS FOUND NEAR THIS AREA."
            );

            return false;
        }

        FillOutcome outcome;

        bool found = false;

        FillStatus lastStatus = FillStatus::NoSeed;

        // Несколько разрешений, как в Harpy Editor.
        // Если мелкая сетка не справилась, пробуем более крупную.

        for (double cellSize : CELL_SIZES) {
            std::vector<std::uint8_t> blocked;

            rasterizeObjects(
                objects,
                {
                    point.x,
                    point.y
                },
                cellSize,
                blocked
            );

            FillOutcome attempt = floodFillRegion(
                blocked,
                {
                    point.x,
                    point.y
                },
                cellSize
            );

            lastStatus = attempt.status;

            if (attempt.status == FillStatus::Success) {
                outcome = std::move(attempt);
                found = true;
                break;
            }
        }

        if (!found) {
            if (
                lastStatus == FillStatus::NoSeed ||
                lastStatus == FillStatus::TooSmall
            ) {
                showFillError(
                    "THAT SPOT IS BLOCKED. TAP AN EMPTY AREA INSIDE THE SHAPE."
                );
            }
            else {
                showFillError(
                    "NO CLOSED AREA FOUND. CHECK THE BORDER FOR GAPS."
                );
            }

            return false;
        }

        auto polygon = traceLargestBoundary(
            outcome,
            {
                point.x,
                point.y
            }
        );

        if (
            polygon.size() < 3 ||
            !shape_editor::isValidPolygon(polygon)
        ) {
            showFillError(
                "COULD NOT TRACE THE AREA. TRY ANOTHER RESOLUTION OR CHECK THE BORDER."
            );

            return false;
        }

        applyPolygon(polygon);

        log::info(
            "Allium Plus Fill Tool: created editable contour with {} cells and {} points",
            outcome.cells.size(),
            polygon.size()
        );

        return true;
    }

}

#include "FillTool.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <queue>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "ShapeEditorCore.hpp"

using namespace geode::prelude;

namespace {

    constexpr std::size_t MAX_REGION_CELLS = 150000;

    bool g_fillActive = false;
    CCSprite* g_fillButtonBackground = nullptr;

    struct GridCell {
        int x;
        int y;
    };

    struct BoundaryEdge {
        int ax;
        int ay;
        int bx;
        int by;
    };

    // Безопасная упаковка координат в ключ.
    std::uint64_t cellKey(int x, int y) {
        return
            (static_cast<std::uint64_t>(
                static_cast<std::uint32_t>(x)
            ) << 32) |
            static_cast<std::uint32_t>(y);
    }

    bool isBlocked(
        int x,
        int y,
        std::unordered_set<std::uint64_t> const& blocked
    ) {
        return blocked.find(cellKey(x, y)) != blocked.end();
    }

    void showFillError(char const* message) {
        FLAlertLayer::create(
            "FILL TOOL",
            message,
            "OK"
        )->show();
    }

    void addBlockedRectangle(
        cocos2d::CCRect const& rect,
        double cellSize,
        std::unordered_set<std::uint64_t>& blocked
    ) {
        if (rect.size.width <= 0.f || rect.size.height <= 0.f) {
            return;
        }

        // Небольшое расширение помогает закрывать микроскопические
        // щели между соседними объектами.
        double padding = cellSize * 0.08;

        double left = rect.origin.x - padding;
        double right = rect.origin.x + rect.size.width + padding;
        double bottom = rect.origin.y - padding;
        double top = rect.origin.y + rect.size.height + padding;

        int minX = static_cast<int>(std::floor(left / cellSize));
        int maxX = static_cast<int>(std::ceil(right / cellSize)) - 1;
        int minY = static_cast<int>(std::floor(bottom / cellSize));
        int maxY = static_cast<int>(std::ceil(top / cellSize)) - 1;

        for (int x = minX; x <= maxX; ++x) {
            for (int y = minY; y <= maxY; ++y) {
                blocked.insert(cellKey(x, y));
            }
        }
    }

    std::vector<GridCell> floodRegion(
        GridCell start,
        std::unordered_set<std::uint64_t> const& blocked,
        bool& exceededLimit
    ) {
        std::vector<GridCell> region;
        std::queue<GridCell> pending;
        std::unordered_set<std::uint64_t> visited;

        exceededLimit = false;

        if (isBlocked(start.x, start.y, blocked)) {
            return region;
        }

        pending.push(start);
        visited.insert(cellKey(start.x, start.y));

        constexpr int DX[4] = { 1, -1, 0, 0 };
        constexpr int DY[4] = { 0, 0, 1, -1 };

        while (!pending.empty()) {
            GridCell current = pending.front();
            pending.pop();

            region.push_back(current);

            if (region.size() >= MAX_REGION_CELLS) {
                exceededLimit = true;
                return {};
            }

            for (int direction = 0; direction < 4; ++direction) {
                int nextX = current.x + DX[direction];
                int nextY = current.y + DY[direction];

                std::uint64_t key = cellKey(nextX, nextY);

                if (visited.find(key) != visited.end()) {
                    continue;
                }

                if (isBlocked(nextX, nextY, blocked)) {
                    continue;
                }

                visited.insert(key);
                pending.push({ nextX, nextY });
            }
        }

        return region;
    }

    double polygonArea(std::vector<ShapePoint> const& points) {
        if (points.size() < 3) return 0.0;

        double area = 0.0;

        for (std::size_t i = 0; i < points.size(); ++i) {
            auto const& a = points[i];
            auto const& b = points[(i + 1) % points.size()];

            area += a.x * b.y - b.x * a.y;
        }

        return area * 0.5;
    }

    std::vector<ShapePoint> removeCollinearPoints(
        std::vector<ShapePoint> points
    ) {
        if (points.size() < 3) return points;

        bool changed = true;

        while (changed && points.size() >= 3) {
            changed = false;

            std::vector<ShapePoint> cleaned;
            cleaned.reserve(points.size());

            for (std::size_t i = 0; i < points.size(); ++i) {
                auto const& previous =
                    points[(i + points.size() - 1) % points.size()];

                auto const& current = points[i];

                auto const& next =
                    points[(i + 1) % points.size()];

                double ax = current.x - previous.x;
                double ay = current.y - previous.y;
                double bx = next.x - current.x;
                double by = next.y - current.y;

                double cross = ax * by - ay * bx;

                if (std::abs(cross) < 0.0001) {
                    changed = true;
                    continue;
                }

                cleaned.push_back(current);
            }

            if (cleaned.size() < 3) break;

            points = std::move(cleaned);
        }

        return points;
    }

    std::vector<ShapePoint> traceLargestBoundary(
        std::vector<GridCell> const& region,
        std::unordered_set<std::uint64_t> const& blocked,
        double cellSize
    ) {
        std::vector<BoundaryEdge> edges;
        edges.reserve(region.size() * 2);

        auto addEdge = [&](int ax, int ay, int bx, int by) {
            edges.push_back({ ax, ay, bx, by });
        };

        for (auto const& cell : region) {
            int x = cell.x;
            int y = cell.y;

            if (isBlocked(x, y - 1, blocked)) {
                addEdge(x, y, x + 1, y);
            }

            if (isBlocked(x + 1, y, blocked)) {
                addEdge(x + 1, y, x + 1, y + 1);
            }

            if (isBlocked(x, y + 1, blocked)) {
                addEdge(x + 1, y + 1, x, y + 1);
            }

            if (isBlocked(x - 1, y, blocked)) {
                addEdge(x, y + 1, x, y);
            }
        }

        if (edges.size() < 4) return {};

        std::unordered_map<
            std::uint64_t,
            std::vector<std::size_t>
        > outgoing;

        for (std::size_t i = 0; i < edges.size(); ++i) {
            outgoing[cellKey(edges[i].ax, edges[i].ay)].push_back(i);
        }

        std::vector<bool> used(edges.size(), false);
        std::vector<ShapePoint> largestLoop;
        double largestArea = 0.0;

        for (std::size_t first = 0; first < edges.size(); ++first) {
            if (used[first]) continue;

            std::vector<ShapePoint> loop;

            int startX = edges[first].ax;
            int startY = edges[first].ay;

            std::size_t currentEdge = first;
            bool closed = false;

            for (std::size_t step = 0; step <= edges.size(); ++step) {
                if (used[currentEdge]) break;

                auto const& edge = edges[currentEdge];
                used[currentEdge] = true;

                loop.push_back({
                    static_cast<double>(edge.ax) * cellSize,
                    static_cast<double>(edge.ay) * cellSize
                });

                int endX = edge.bx;
                int endY = edge.by;

                if (endX == startX && endY == startY) {
                    closed = true;
                    break;
                }

                auto found = outgoing.find(cellKey(endX, endY));

                if (found == outgoing.end()) {
                    break;
                }

                int incomingX = edge.bx - edge.ax;
                int incomingY = edge.by - edge.ay;

                double bestTurn = 1000.0;
                std::size_t nextEdge = edges.size();

                for (std::size_t candidate : found->second) {
                    if (used[candidate]) continue;

                    auto const& next = edges[candidate];

                    int outgoingX = next.bx - next.ax;
                    int outgoingY = next.by - next.ay;

                    double cross =
                        incomingX * outgoingY -
                        incomingY * outgoingX;

                    double dot =
                        incomingX * outgoingX +
                        incomingY * outgoingY;

                    double turn = std::atan2(cross, dot);

                    if (turn < bestTurn) {
                        bestTurn = turn;
                        nextEdge = candidate;
                    }
                }

                if (nextEdge == edges.size()) break;

                currentEdge = nextEdge;
            }

            if (!closed || loop.size() < 4) continue;

            loop = removeCollinearPoints(std::move(loop));

            if (loop.size() < 3) continue;

            double area = std::abs(polygonArea(loop));

            if (area > largestArea) {
                largestArea = area;
                largestLoop = std::move(loop);
            }
        }

        return largestLoop;
    }

    bool collectBlockedCells(
        LevelEditorLayer* editor,
        double cellSize,
        std::unordered_set<std::uint64_t>& blocked
    ) {
        if (!editor || !editor->m_objectLayer) {
            return false;
        }

        auto children = editor->m_objectLayer->getChildren();

        if (!children) return false;

        for (int i = 0; i < children->count(); ++i) {
            auto node = children->objectAtIndex(i);

            // Учитываем только настоящие игровые объекты.
            auto object = typeinfo_cast<GameObject*>(node);

            if (!object || !object->isVisible()) {
                continue;
            }

            // ВАЖНО:
            // Используем прямоугольник, рассчитанный самим редактором.
            // Он находится в координатах objectLayer и учитывает
            // поворот, размер и смещение объекта.
            auto rect = editor->getObjectRect(
                object,
                false,
                false
            );

            addBlockedRectangle(
                rect,
                cellSize,
                blocked
            );
        }

        return true;
    }

    void applyPolygon(std::vector<ShapePoint> const& polygon) {
        shapeEditorReset();

        g_shapePolygon.vertices = polygon;
        g_shapePolygon.edgeControls.clear();
        g_shapePolygon.edgeControls.reserve(polygon.size());

        for (std::size_t i = 0; i < polygon.size(); ++i) {
            auto const& a = polygon[i];
            auto const& b = polygon[(i + 1) % polygon.size()];

            g_shapePolygon.edgeControls.push_back({
                (a.x + b.x) * 0.5,
                (a.y + b.y) * 0.5
            });
        }

        g_shapePolygon.closed = true;
        g_shapeEditorActive = false;
        g_shapeEditorEditing = true;
        g_shapeEditSelectionType = 0;
        g_shapeEditSelectionIndex = 0;

        updateShapeEditorPreview();
    }
}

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
        if (!g_fillButtonBackground) return;

        g_fillButtonBackground->setColor(
            g_fillActive
                ? ccc3(75, 75, 75)
                : ccc3(155, 220, 255)
        );
    }

    bool generateAt(ShapePoint point) {
        auto editor = LevelEditorLayer::get();

        if (!editor || !editor->m_objectLayer ||
            !editor->m_drawGridLayer) {
            showFillError("EDITOR IS NOT READY.");
            return false;
        }

        float gridSize = editor->m_drawGridLayer->m_gridSize;

        if (gridSize <= 0.f) {
            showFillError("INVALID EDITOR GRID.");
            return false;
        }

        double cellSize = std::max(
            4.0,
            static_cast<double>(gridSize) * 0.5
        );

        std::unordered_set<std::uint64_t> blocked;

        if (!collectBlockedCells(editor, cellSize, blocked)) {
            showFillError("COULD NOT READ LEVEL OBJECTS.");
            return false;
        }

        GridCell start{
            static_cast<int>(std::floor(point.x / cellSize)),
            static_cast<int>(std::floor(point.y / cellSize))
        };

        if (isBlocked(start.x, start.y, blocked)) {
            showFillError("TAP AN EMPTY AREA, NOT A BORDER OBJECT.");
            return false;
        }

        bool exceededLimit = false;

        auto region = floodRegion(
            start,
            blocked,
            exceededLimit
        );

        if (exceededLimit) {
            showFillError(
                "AREA IS TOO LARGE OR NOT CLOSED. CHECK THE BORDER FOR GAPS."
            );
            return false;
        }

        if (region.empty()) {
            showFillError("NO EMPTY AREA FOUND.");
            return false;
        }

        auto polygon = traceLargestBoundary(
            region,
            blocked,
            cellSize
        );

        if (polygon.size() < 3 ||
            !shape_editor::isValidPolygon(polygon)) {
            showFillError(
                "COULD NOT FIND A CLOSED BORDER. CHECK FOR GAPS."
            );
            return false;
        }

        applyPolygon(polygon);

        log::info(
            "Allium Plus Fill Tool: created region with {} cells and {} points",
            region.size(),
            polygon.size()
        );

        return true;
    }
}

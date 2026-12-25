#include "ShapeEditorCore.hpp"

#include "third_party/earcut.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <set>
#include <utility>
#include <vector>

ShapePolygon g_shapePolygon;

bool g_shapeEditorActive = false;
bool g_shapeEditorEditing = false;

cocos2d::CCDrawNode* g_shapePreviewNode = nullptr;

int g_shapeEditSelectionType = 0;
std::size_t g_shapeEditSelectionIndex = 0;

namespace {
    constexpr double EPSILON = 1e-8;
    constexpr double EDIT_RADIUS = 20.0;
    constexpr int CURVE_SEGMENTS = 12;

    std::vector<ShapePolygon> s_fillDrawings;
    std::size_t s_activeFillDrawing = std::numeric_limits<std::size_t>::max();

    void syncActiveFillDrawing() {
        if (s_activeFillDrawing < s_fillDrawings.size()) {
            s_fillDrawings[s_activeFillDrawing] = g_shapePolygon;
        }
    }

    struct SegmentSplit {
        double t = 0.0;
    };

    struct GraphHalfEdge {
        int from = -1;
        int to = -1;
        int twin = -1;
        int next = -1;
        bool visited = false;
    };

    ShapePoint midpoint(ShapePoint const& a, ShapePoint const& b) {
        return {(a.x + b.x) * 0.5, (a.y + b.y) * 0.5};
    }

    double cross(ShapePoint const& a, ShapePoint const& b, ShapePoint const& c) {
        return (b.x - a.x) * (c.y - a.y) -
               (b.y - a.y) * (c.x - a.x);
    }

    double vectorCross(double ax, double ay, double bx, double by) {
        return ax * by - ay * bx;
    }

    bool samePoint(ShapePoint const& a, ShapePoint const& b, double epsilon = EPSILON) {
        double dx = a.x - b.x;
        double dy = a.y - b.y;
        return dx * dx + dy * dy <= epsilon * epsilon;
    }

    std::vector<ShapePoint> cleanPolygon(std::vector<ShapePoint> points) {
        std::vector<ShapePoint> clean;
        clean.reserve(points.size());

        for (auto const& point : points) {
            if (clean.empty() || !samePoint(clean.back(), point)) {
                clean.push_back(point);
            }
        }

        if (clean.size() > 1 && samePoint(clean.front(), clean.back())) {
            clean.pop_back();
        }

        // Удаляем только промежуточные точки на прямой, не удаляя
        // вершины, в которых контур меняет направление.
        bool changed = true;
        while (changed && clean.size() >= 3) {
            changed = false;
            for (std::size_t i = 0; i < clean.size(); ++i) {
                auto const& previous = clean[(i + clean.size() - 1) % clean.size()];
                auto const& current = clean[i];
                auto const& next = clean[(i + 1) % clean.size()];

                double scale = std::sqrt(
                    shape_editor::distanceSquared(previous, current) *
                    shape_editor::distanceSquared(current, next)
                );

                if (std::abs(cross(previous, current, next)) <= EPSILON * std::max(1.0, scale) &&
                    (current.x - previous.x) * (current.x - next.x) +
                    (current.y - previous.y) * (current.y - next.y) <= EPSILON) {
                    clean.erase(clean.begin() + static_cast<std::ptrdiff_t>(i));
                    changed = true;
                    break;
                }
            }
        }

        return clean;
    }

    double parameterOnSegment(ShapePoint const& point, ShapePoint const& a, ShapePoint const& b) {
        double dx = b.x - a.x;
        double dy = b.y - a.y;
        double lengthSquared = dx * dx + dy * dy;
        if (lengthSquared <= EPSILON * EPSILON) return 0.0;
        return ((point.x - a.x) * dx + (point.y - a.y) * dy) / lengthSquared;
    }

    void addSplit(std::vector<SegmentSplit>& splits, double t) {
        if (t < -1e-8 || t > 1.0 + 1e-8) return;
        splits.push_back({std::clamp(t, 0.0, 1.0)});
    }

    void splitAtIntersections(
        ShapePoint const& a,
        ShapePoint const& b,
        ShapePoint const& c,
        ShapePoint const& d,
        std::vector<SegmentSplit>& first,
        std::vector<SegmentSplit>& second,
        double epsilon
    ) {
        double rx = b.x - a.x;
        double ry = b.y - a.y;
        double sx = d.x - c.x;
        double sy = d.y - c.y;
        double qpx = c.x - a.x;
        double qpy = c.y - a.y;
        double denominator = vectorCross(rx, ry, sx, sy);
        double scale = std::max(1.0, std::sqrt((rx * rx + ry * ry) * (sx * sx + sy * sy)));

        if (std::abs(denominator) > epsilon * scale) {
            double t = vectorCross(qpx, qpy, sx, sy) / denominator;
            double u = vectorCross(qpx, qpy, rx, ry) / denominator;
            if (t >= -1e-8 && t <= 1.0 + 1e-8 && u >= -1e-8 && u <= 1.0 + 1e-8) {
                addSplit(first, t);
                addSplit(second, u);
            }
            return;
        }

        // Параллельные, но не лежащие на одной прямой отрезки не пересекаются.
        if (std::abs(vectorCross(qpx, qpy, rx, ry)) > epsilon * std::max(1.0, rx * rx + ry * ry)) {
            return;
        }

        // Коллинеарные наложения: добавляем концы каждого отрезка
        // в разбиение другого. Дубликаты рёбер удалятся позже.
        double tc = parameterOnSegment(c, a, b);
        double td = parameterOnSegment(d, a, b);
        if (tc >= -1e-8 && tc <= 1.0 + 1e-8) addSplit(first, tc);
        if (td >= -1e-8 && td <= 1.0 + 1e-8) addSplit(first, td);

        double ta = parameterOnSegment(a, c, d);
        double tb = parameterOnSegment(b, c, d);
        if (ta >= -1e-8 && ta <= 1.0 + 1e-8) addSplit(second, ta);
        if (tb >= -1e-8 && tb <= 1.0 + 1e-8) addSplit(second, tb);
    }

    bool pointInsideEvenOdd(ShapePoint const& point, std::vector<ShapePoint> const& polygon) {
        bool inside = false;
        if (polygon.size() < 3) return false;

        for (std::size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++) {
            auto const& a = polygon[i];
            auto const& b = polygon[j];
            bool crosses = ((a.y > point.y) != (b.y > point.y)) &&
                (point.x < (b.x - a.x) * (point.y - a.y) /
                    ((b.y - a.y) == 0.0 ? 1e-15 : (b.y - a.y)) + a.x);
            if (crosses) inside = !inside;
        }
        return inside;
    }

    double ringArea(std::vector<ShapePoint> const& points) {
        if (points.size() < 3) return 0.0;
        double area = 0.0;
        for (std::size_t i = 0; i < points.size(); ++i) {
            auto const& a = points[i];
            auto const& b = points[(i + 1) % points.size()];
            area += a.x * b.y - b.x * a.y;
        }
        return area * 0.5;
    }

    int getNode(
        ShapePoint const& point,
        std::vector<ShapePoint>& nodes,
        std::map<std::pair<long long, long long>, int>& lookup,
        double snap
    ) {
        long long qx = static_cast<long long>(std::llround(point.x / snap));
        long long qy = static_cast<long long>(std::llround(point.y / snap));
        auto key = std::make_pair(qx, qy);
        auto found = lookup.find(key);
        if (found != lookup.end()) return found->second;

        int index = static_cast<int>(nodes.size());
        nodes.push_back(point);
        lookup.emplace(key, index);
        return index;
    }

    bool triangulateSimpleFace(
        std::vector<ShapePoint> ring,
        std::vector<ShapeTriangle>& output
    ) {
        ring = cleanPolygon(std::move(ring));
        if (ring.size() < 3 || std::abs(ringArea(ring)) <= EPSILON) return false;
        if (ringArea(ring) < 0.0) std::reverse(ring.begin(), ring.end());

        using EarPoint = std::array<double, 2>;
        std::vector<std::vector<EarPoint>> polygon(1);
        polygon[0].reserve(ring.size());
        for (auto const& point : ring) polygon[0].push_back({point.x, point.y});

        auto indices = mapbox::earcut<std::uint32_t>(polygon);
        if (indices.size() < 3) return false;

        std::size_t before = output.size();
        for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
            auto ia = static_cast<std::size_t>(indices[i]);
            auto ib = static_cast<std::size_t>(indices[i + 1]);
            auto ic = static_cast<std::size_t>(indices[i + 2]);
            if (ia >= ring.size() || ib >= ring.size() || ic >= ring.size()) continue;

            auto const& a = ring[ia];
            auto const& b = ring[ib];
            auto const& c = ring[ic];
            double area2 = std::abs(cross(a, b, c));
            if (area2 <= EPSILON) continue;
            output.push_back({{a, b, c}});
        }
        return output.size() > before;
    }

    std::vector<ShapeTriangle> triangulateArrangement(std::vector<ShapePoint> const& source) {
        std::vector<ShapeTriangle> triangles;
        auto points = cleanPolygon(source);
        const std::size_t count = points.size();
        if (count < 3) return triangles;

        double minX = points.front().x, maxX = points.front().x;
        double minY = points.front().y, maxY = points.front().y;
        for (auto const& p : points) {
            minX = std::min(minX, p.x); maxX = std::max(maxX, p.x);
            minY = std::min(minY, p.y); maxY = std::max(maxY, p.y);
        }
        double diagonal = std::hypot(maxX - minX, maxY - minY);
        if (diagonal <= EPSILON) return triangles;

        const double snap = std::max(1e-7, diagonal * 1e-9);
        const double intersectionEpsilon = std::max(1e-10, diagonal * 1e-10);

        std::vector<std::vector<SegmentSplit>> splits(count);
        for (auto& list : splits) {
            list.push_back({0.0});
            list.push_back({1.0});
        }

        for (std::size_t i = 0; i < count; ++i) {
            ShapePoint const& a = points[i];
            ShapePoint const& b = points[(i + 1) % count];
            if (samePoint(a, b, snap)) continue;

            for (std::size_t j = i + 1; j < count; ++j) {
                // Проверяем и соседние стороны тоже: обычно они касаются
                // только общей вершиной, но иногда пользователь проводит
                // одну сторону обратно по другой (коллинеарное наложение).
                ShapePoint const& c = points[j];
                ShapePoint const& d = points[(j + 1) % count];
                splitAtIntersections(a, b, c, d, splits[i], splits[j], intersectionEpsilon);
            }
        }

        std::vector<ShapePoint> nodes;
        std::map<std::pair<long long, long long>, int> nodeLookup;
        std::set<std::pair<int, int>> uniqueEdges;

        for (std::size_t i = 0; i < count; ++i) {
            auto& list = splits[i];
            std::sort(list.begin(), list.end(), [](auto const& a, auto const& b) {
                return a.t < b.t;
            });

            std::vector<double> uniqueT;
            for (auto const& split : list) {
                if (uniqueT.empty() || std::abs(uniqueT.back() - split.t) > 1e-8) {
                    uniqueT.push_back(split.t);
                }
            }

            auto const& a = points[i];
            auto const& b = points[(i + 1) % count];
            for (std::size_t k = 0; k + 1 < uniqueT.size(); ++k) {
                double t0 = uniqueT[k];
                double t1 = uniqueT[k + 1];
                if (t1 - t0 <= 1e-9) continue;

                ShapePoint p0{a.x + (b.x - a.x) * t0, a.y + (b.y - a.y) * t0};
                ShapePoint p1{a.x + (b.x - a.x) * t1, a.y + (b.y - a.y) * t1};
                int n0 = getNode(p0, nodes, nodeLookup, snap);
                int n1 = getNode(p1, nodes, nodeLookup, snap);
                if (n0 == n1) continue;
                auto edge = std::minmax(n0, n1);
                uniqueEdges.emplace(edge.first, edge.second);
            }
        }

        if (uniqueEdges.empty()) return triangles;

        std::vector<GraphHalfEdge> halfEdges;
        halfEdges.reserve(uniqueEdges.size() * 2);
        std::vector<std::vector<int>> outgoing(nodes.size());

        for (auto const& edge : uniqueEdges) {
            int first = static_cast<int>(halfEdges.size());
            halfEdges.push_back({edge.first, edge.second, first + 1, -1, false});
            halfEdges.push_back({edge.second, edge.first, first, -1, false});
            outgoing[static_cast<std::size_t>(edge.first)].push_back(first);
            outgoing[static_cast<std::size_t>(edge.second)].push_back(first + 1);
        }

        for (std::size_t node = 0; node < outgoing.size(); ++node) {
            auto& edges = outgoing[node];
            std::sort(edges.begin(), edges.end(), [&](int lhs, int rhs) {
                auto const& a = nodes[static_cast<std::size_t>(halfEdges[static_cast<std::size_t>(lhs)].to)];
                auto const& b = nodes[static_cast<std::size_t>(halfEdges[static_cast<std::size_t>(rhs)].to)];
                auto const& origin = nodes[node];
                double angleA = std::atan2(a.y - origin.y, a.x - origin.x);
                double angleB = std::atan2(b.y - origin.y, b.x - origin.x);
                return angleA < angleB;
            });
        }

        // Для каждой направленной стороны выбираем на следующей вершине
        // ближайшее по часовой стрелке ребро от обратного направления.
        for (std::size_t h = 0; h < halfEdges.size(); ++h) {
            auto const& edge = halfEdges[h];
            auto const& around = outgoing[static_cast<std::size_t>(edge.to)];
            auto reverseIt = std::find(around.begin(), around.end(), edge.twin);
            if (reverseIt == around.end() || around.empty()) continue;
            std::size_t position = static_cast<std::size_t>(reverseIt - around.begin());
            std::size_t nextPosition = (position + around.size() - 1) % around.size();
            halfEdges[h].next = around[nextPosition];
        }

        const double sampleOffset = std::max(1e-6, diagonal * 1e-7);
        const std::size_t maxFaceSteps = halfEdges.size() + 1;

        for (std::size_t start = 0; start < halfEdges.size(); ++start) {
            if (halfEdges[start].visited) continue;

            std::vector<int> faceEdges;
            int current = static_cast<int>(start);
            bool closed = false;

            for (std::size_t step = 0; step < maxFaceSteps; ++step) {
                if (current < 0 || static_cast<std::size_t>(current) >= halfEdges.size()) break;
                if (halfEdges[static_cast<std::size_t>(current)].visited) {
                    closed = current == static_cast<int>(start);
                    break;
                }

                halfEdges[static_cast<std::size_t>(current)].visited = true;
                faceEdges.push_back(current);
                current = halfEdges[static_cast<std::size_t>(current)].next;
                if (current == static_cast<int>(start)) {
                    closed = true;
                    break;
                }
            }

            if (!closed || faceEdges.size() < 3) continue;

            std::vector<ShapePoint> face;
            face.reserve(faceEdges.size());
            for (int h : faceEdges) {
                face.push_back(nodes[static_cast<std::size_t>(halfEdges[static_cast<std::size_t>(h)].from)]);
            }
            face = cleanPolygon(std::move(face));
            if (face.size() < 3) continue;

            double area = ringArea(face);
            // Внешняя грань обходится по часовой стрелке.
            if (area <= EPSILON) continue;

            // Берём точку чуть левее первого ребра — она гарантированно
            // находится внутри рассматриваемой грани, если ребро ненулевое.
            ShapePoint sample = midpoint(face[0], face[1]);
            double dx = face[1].x - face[0].x;
            double dy = face[1].y - face[0].y;
            double length = std::hypot(dx, dy);
            if (length <= EPSILON) continue;
            sample.x += (-dy / length) * sampleOffset;
            sample.y += (dx / length) * sampleOffset;

            if (!pointInsideEvenOdd(sample, points)) continue;
            triangulateSimpleFace(std::move(face), triangles);
        }

        return triangles;
    }

    ShapePoint quadraticBezier(
        ShapePoint const& start,
        ShapePoint const& control,
        ShapePoint const& end,
        double t
    ) {
        double oneMinusT = 1.0 - t;
        double a = oneMinusT * oneMinusT;
        double b = 2.0 * oneMinusT * t;
        double c = t * t;
        return {
            a * start.x + b * control.x + c * end.x,
            a * start.y + b * control.y + c * end.y
        };
    }
}

namespace shape_editor {

    double signedArea(std::vector<ShapePoint> const& points) {
        return ringArea(points);
    }

    double distanceSquared(ShapePoint const& a, ShapePoint const& b) {
        double dx = a.x - b.x;
        double dy = a.y - b.y;
        return dx * dx + dy * dy;
    }

    double filledArea(std::vector<ShapePoint> const& points) {
        auto triangles = triangulateArrangement(points);
        double area = 0.0;
        for (auto const& triangle : triangles) {
            area += std::abs(cross(
                triangle.points[0],
                triangle.points[1],
                triangle.points[2]
            )) * 0.5;
        }
        return area;
    }

    bool isValidPolygon(std::vector<ShapePoint> const& points) {
        return filledArea(points) > EPSILON;
    }

    std::vector<ShapeTriangle> triangulate(std::vector<ShapePoint> points) {
        return triangulateArrangement(points);
    }
}

// ============================================================
// BUILD CURVED OUTLINE
// ============================================================

std::vector<ShapePoint> shapeEditorBuildOutline() {
    std::vector<ShapePoint> outline;
    auto const& vertices = g_shapePolygon.vertices;

    if (vertices.empty()) return outline;
    if (vertices.size() == 1) {
        outline.push_back(vertices.front());
        return outline;
    }

    std::size_t edgeCount = g_shapePolygon.closed
        ? vertices.size()
        : vertices.size() - 1;

    outline.push_back(vertices.front());

    for (std::size_t i = 0; i < edgeCount; ++i) {
        std::size_t next = (i + 1) % vertices.size();
        auto const& start = vertices[i];
        auto const& end = vertices[next];

        ShapePoint control = midpoint(start, end);
        if (i < g_shapePolygon.edgeControls.size()) {
            control = g_shapePolygon.edgeControls[i];
        }

        for (int step = 1; step <= CURVE_SEGMENTS; ++step) {
            double t = static_cast<double>(step) / static_cast<double>(CURVE_SEGMENTS);
            outline.push_back(quadraticBezier(start, control, end, t));
        }
    }

    return outline;
}

// ============================================================
// SHAPE OPERATIONS
// ============================================================

void shapeEditorAddFillDrawing(std::vector<ShapePoint> const& polygon) {
    if (polygon.size() < 3) return;

    // Сохраняем изменения предыдущего активного чертежа перед переключением.
    syncActiveFillDrawing();

    ShapePolygon drawing;
    drawing.vertices = polygon;
    drawing.closed = true;
    drawing.edgeControls.reserve(polygon.size());

    for (std::size_t i = 0; i < polygon.size(); ++i) {
        auto const& a = polygon[i];
        auto const& b = polygon[(i + 1) % polygon.size()];
        drawing.edgeControls.push_back(midpoint(a, b));
    }

    s_fillDrawings.push_back(std::move(drawing));
    s_activeFillDrawing = s_fillDrawings.size() - 1;
    g_shapePolygon = s_fillDrawings[s_activeFillDrawing];

    g_shapeEditorActive = false;
    g_shapeEditorEditing = true;
    g_shapeEditSelectionType = 0;
    g_shapeEditSelectionIndex = 0;
    updateShapeEditorPreview();
}

std::vector<ShapePolygon> const& shapeEditorGetFillDrawings() {
    return s_fillDrawings;
}

std::size_t shapeEditorGetActiveFillDrawingIndex() {
    return s_activeFillDrawing;
}

void shapeEditorClearFillDrawings() {
    s_fillDrawings.clear();
    s_activeFillDrawing = std::numeric_limits<std::size_t>::max();
    g_shapePolygon = {};
    g_shapeEditorActive = false;
    g_shapeEditorEditing = false;
    g_shapeEditSelectionType = 0;
    g_shapeEditSelectionIndex = 0;
    updateShapeEditorPreview();
}

void shapeEditorReset() {
    // Reset вызывают также Lasso и обычный Shape Editor.
    // Сначала сохраняем Fill-чертёж, но не удаляем его из коллекции.
    syncActiveFillDrawing();
    s_activeFillDrawing = std::numeric_limits<std::size_t>::max();

    g_shapePolygon.vertices.clear();
    g_shapePolygon.edgeControls.clear();
    g_shapePolygon.closed = false;
    g_shapeEditorEditing = false;
    g_shapeEditSelectionType = 0;
    g_shapeEditSelectionIndex = 0;
    updateShapeEditorPreview();
}

void shapeEditorUndo() {
    if (g_shapePolygon.vertices.empty()) return;

    if (g_shapePolygon.closed) {
        g_shapePolygon.closed = false;
        if (!g_shapePolygon.edgeControls.empty()) {
            g_shapePolygon.edgeControls.pop_back();
        }
    }

    g_shapeEditorEditing = false;
    g_shapePolygon.vertices.pop_back();
    if (!g_shapePolygon.edgeControls.empty()) {
        g_shapePolygon.edgeControls.pop_back();
    }
    syncActiveFillDrawing();
    updateShapeEditorPreview();
}

void shapeEditorAddPoint(ShapePoint point) {
    if (g_shapePolygon.closed) return;

    if (!g_shapePolygon.vertices.empty()) {
        auto const& last = g_shapePolygon.vertices.back();
        if (shape_editor::distanceSquared(last, point) < 1.0) return;
        g_shapePolygon.edgeControls.push_back(midpoint(last, point));
    }

    g_shapePolygon.vertices.push_back(point);
    updateShapeEditorPreview();
}

bool shapeEditorFinish() {
    if (g_shapePolygon.vertices.size() < 3) return false;

    if (g_shapePolygon.edgeControls.size() < g_shapePolygon.vertices.size()) {
        g_shapePolygon.edgeControls.push_back(midpoint(
            g_shapePolygon.vertices.back(),
            g_shapePolygon.vertices.front()
        ));
    }

    g_shapePolygon.closed = true;
    auto outline = shapeEditorBuildOutline();

    if (!shape_editor::isValidPolygon(outline)) {
        g_shapePolygon.closed = false;
        if (g_shapePolygon.edgeControls.size() > g_shapePolygon.vertices.size() - 1) {
            g_shapePolygon.edgeControls.pop_back();
        }
        updateShapeEditorPreview();
        return false;
    }

    g_shapeEditorActive = false;
    g_shapeEditorEditing = true;
    g_shapeEditSelectionType = 0;
    syncActiveFillDrawing();
    updateShapeEditorPreview();
    return true;
}

// ============================================================
// EDITING AND DRAGGING
// ============================================================

bool shapeEditorBeginEdit(ShapePoint point) {
    if (!g_shapeEditorEditing && s_fillDrawings.empty()) return false;

    // Ищем ближайший handle сразу во всех Fill-чертежах.
    // Благодаря этому можно выбирать не только последний созданный контур.
    double bestDistance = EDIT_RADIUS * EDIT_RADIUS;
    int bestType = 0;
    std::size_t bestIndex = 0;
    std::size_t bestDrawing = std::numeric_limits<std::size_t>::max();

    for (std::size_t drawingIndex = 0; drawingIndex < s_fillDrawings.size(); ++drawingIndex) {
        auto const& drawing = s_fillDrawings[drawingIndex];
        if (!drawing.closed) continue;

        for (std::size_t i = 0; i < drawing.vertices.size(); ++i) {
            double distance = shape_editor::distanceSquared(point, drawing.vertices[i]);
            if (distance <= bestDistance) {
                bestDistance = distance;
                bestType = 1;
                bestIndex = i;
                bestDrawing = drawingIndex;
            }
        }

        for (std::size_t i = 0; i < drawing.edgeControls.size(); ++i) {
            double distance = shape_editor::distanceSquared(point, drawing.edgeControls[i]);
            if (distance < bestDistance) {
                bestDistance = distance;
                bestType = 2;
                bestIndex = i;
                bestDrawing = drawingIndex;
            }
        }
    }

    if (bestType != 0 && bestDrawing < s_fillDrawings.size()) {
        syncActiveFillDrawing();
        s_activeFillDrawing = bestDrawing;
        g_shapePolygon = s_fillDrawings[bestDrawing];
        g_shapeEditorEditing = true;
        g_shapeEditSelectionType = bestType;
        g_shapeEditSelectionIndex = bestIndex;
        updateShapeEditorPreview();
        return true;
    }

    // Если активен обычный Lasso/Shape Editor-контур, сохраняем старое поведение.
    if (!g_shapeEditorEditing) return false;

    if (s_activeFillDrawing != std::numeric_limits<std::size_t>::max()) {
        syncActiveFillDrawing();
        s_activeFillDrawing = std::numeric_limits<std::size_t>::max();
    }

    if (!g_shapePolygon.closed) return false;

    bestDistance = EDIT_RADIUS * EDIT_RADIUS;
    bestType = 0;
    bestIndex = 0;

    for (std::size_t i = 0; i < g_shapePolygon.vertices.size(); ++i) {
        double distance = shape_editor::distanceSquared(point, g_shapePolygon.vertices[i]);
        if (distance <= bestDistance) {
            bestDistance = distance;
            bestType = 1;
            bestIndex = i;
        }
    }

    for (std::size_t i = 0; i < g_shapePolygon.edgeControls.size(); ++i) {
        double distance = shape_editor::distanceSquared(point, g_shapePolygon.edgeControls[i]);
        if (distance < bestDistance) {
            bestDistance = distance;
            bestType = 2;
            bestIndex = i;
        }
    }

    if (bestType == 0) return false;
    g_shapeEditSelectionType = bestType;
    g_shapeEditSelectionIndex = bestIndex;
    return true;
}

void shapeEditorMoveEdit(ShapePoint point) {
    if (g_shapeEditSelectionType == 1) {
        if (g_shapeEditSelectionIndex < g_shapePolygon.vertices.size()) {
            g_shapePolygon.vertices[g_shapeEditSelectionIndex] = point;
        }
    }
    else if (g_shapeEditSelectionType == 2) {
        if (g_shapeEditSelectionIndex < g_shapePolygon.edgeControls.size()) {
            g_shapePolygon.edgeControls[g_shapeEditSelectionIndex] = point;
        }
    }
    else {
        return;
    }

    syncActiveFillDrawing();
    updateShapeEditorPreview();
}

void shapeEditorEndEdit() {
    syncActiveFillDrawing();
    g_shapeEditSelectionType = 0;
}
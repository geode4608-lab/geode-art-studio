#include "ShapeOutlineGenerator.hpp"
#include "ArtStudioCore.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace geode::prelude;

ShapeOutlineSettings g_shapeOutlineSettings;

namespace {

constexpr double PI = 3.14159265358979323846;
constexpr double POINT_PRECISION = 1000.0;
constexpr size_t MAX_PLACEMENTS = 5000;

struct StoredSet {
    std::vector<std::string> objects;
    std::vector<BrushBounds> bounds;
    std::vector<int> links;
    std::vector<std::vector<size_t>> groups;
};

struct Placement {
    cocos2d::CCPoint position;
    float angle = 0.f;
};

struct EdgeInfo {
    ShapePoint a;
    ShapePoint b;
    double normalX = 0.0;
    double normalY = 0.0;
    int count = 0;
};

std::mt19937 g_outlineRandom{
    std::random_device{}()
};

long long quantize(double value) {
    return static_cast<long long>(
        std::llround(value * POINT_PRECISION)
    );
}

std::array<long long, 4> makeEdgeKey(
    ShapePoint const& a,
    ShapePoint const& b
) {
    std::array<long long, 2> first = {
        quantize(a.x),
        quantize(a.y)
    };

    std::array<long long, 2> second = {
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

void addTriangleEdge(
    std::map<std::array<long long, 4>, EdgeInfo>& edges,
    ShapePoint const& a,
    ShapePoint const& b,
    ShapePoint const& opposite
) {
    double dx = b.x - a.x;
    double dy = b.y - a.y;

    double length = std::sqrt(dx * dx + dy * dy);

    if (length < 0.001) {
        return;
    }

    double cross =
        dx * (opposite.y - a.y) -
        dy * (opposite.x - a.x);

    // Определяем внешнюю нормаль по положению
    // третьей точки треугольника.
    double nx;
    double ny;

    if (cross > 0.0) {
        nx = dy / length;
        ny = -dx / length;
    }
    else {
        nx = -dy / length;
        ny = dx / length;
    }

    auto key = makeEdgeKey(a, b);

    auto found = edges.find(key);

    if (found == edges.end()) {
        edges[key] = EdgeInfo{
            a,
            b,
            nx,
            ny,
            1
        };
    }
    else {
        found->second.count++;
    }
}

std::vector<EdgeInfo> getBoundaryEdges(
    std::vector<ShapeTriangle> const& triangles
) {
    std::map<std::array<long long, 4>, EdgeInfo> edges;

    for (auto const& triangle : triangles) {
        auto const& a = triangle.points[0];
        auto const& b = triangle.points[1];
        auto const& c = triangle.points[2];

        addTriangleEdge(edges, a, b, c);
        addTriangleEdge(edges, b, c, a);
        addTriangleEdge(edges, c, a, b);
    }

    std::vector<EdgeInfo> result;

    for (auto const& entry : edges) {
        if (entry.second.count == 1) {
            result.push_back(entry.second);
        }
    }

    return result;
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
                ((b.y - a.y) == 0.0 ? 1e-12 : b.y - a.y)
                + a.x
            );

        if (crosses) {
            inside = !inside;
        }
    }

    return inside;
}

std::vector<EdgeInfo> getContourEdges(
    std::vector<std::vector<ShapePoint>> const& contours
) {
    std::vector<EdgeInfo> result;

    for (size_t ringIndex = 0; ringIndex < contours.size(); ringIndex++) {
        auto const& ring = contours[ringIndex];

        if (ring.size() < 3) {
            continue;
        }

        double area = ringArea(ring);

        if (std::abs(area) < 0.001) {
            continue;
        }

        // Определяем, является ли контур отверстием.
        int depth = 0;

        for (size_t other = 0; other < contours.size(); other++) {
            if (other == ringIndex) {
                continue;
            }

            if (
                std::abs(ringArea(contours[other])) >
                    std::abs(area) &&
                pointInsideRing(ring.front(), contours[other])
            ) {
                depth++;
            }
        }

        bool isHole = (depth % 2) != 0;
        bool ccw = area > 0.0;

        for (size_t i = 0; i < ring.size(); i++) {
            auto const& a = ring[i];
            auto const& b = ring[(i + 1) % ring.size()];

            double dx = b.x - a.x;
            double dy = b.y - a.y;

            double length = std::sqrt(dx * dx + dy * dy);

            if (length < 0.001) {
                continue;
            }

            // Для внешнего контура нормаль направлена наружу.
            // Для отверстия — внутрь отверстия.
            double nx = dy / length;
            double ny = -dx / length;

            if (!ccw) {
                nx = -nx;
                ny = -ny;
            }

            if (isHole) {
                nx = -nx;
                ny = -ny;
            }

            result.push_back({
                a,
                b,
                nx,
                ny,
                1
            });
        }
    }

    return result;
}

bool loadStoredSet(
    int index,
    StoredSet& result
) {
    auto names =
        Mod::get()->getSavedValue<std::vector<std::string>>(
            "brush-set-names",
            {}
        );

    if (
        index < 0 ||
        index >= static_cast<int>(names.size())
    ) {
        return false;
    }

    result.objects =
        Mod::get()->getSavedValue<std::vector<std::string>>(
            fmt::format("brush-set-data-{}", index),
            {}
        );

    auto savedBounds =
        Mod::get()->getSavedValue<std::vector<std::string>>(
            fmt::format("brush-set-bounds-{}", index),
            {}
        );

    auto savedLinks =
        Mod::get()->getSavedValue<std::vector<std::string>>(
            fmt::format("brush-set-links-{}", index),
            {}
        );

    result.bounds.clear();
    result.links.clear();
    result.groups.clear();

    for (auto const& saved : savedBounds) {
        BrushBounds bounds;

        std::stringstream stream(saved);
        std::string part;
        std::vector<float> values;

        while (std::getline(stream, part, ',')) {
            try {
                values.push_back(std::stof(part));
            }
            catch (...) {
                values.push_back(0.f);
            }
        }

        if (values.size() >= 4) {
            bounds.width = std::max(1.f, values[0]);
            bounds.height = std::max(1.f, values[1]);
            bounds.offsetX = values[2];
            bounds.offsetY = values[3];
        }

        if (values.size() >= 6) {
            bounds.relativeX = values[4];
            bounds.relativeY = values[5];
        }

        result.bounds.push_back(bounds);
    }

    for (auto const& saved : savedLinks) {
        try {
            result.links.push_back(std::stoi(saved));
        }
        catch (...) {
            result.links.push_back(0);
        }
    }

    while (result.bounds.size() < result.objects.size()) {
        result.bounds.push_back(BrushBounds{});
    }

    while (result.links.size() < result.objects.size()) {
        result.links.push_back(0);
    }

    std::map<int, size_t> linkedGroups;

    for (size_t i = 0; i < result.objects.size(); i++) {
        int link = result.links[i];

        if (link <= 0) {
            result.groups.push_back({i});
            continue;
        }

        auto found = linkedGroups.find(link);

        if (found == linkedGroups.end()) {
            size_t groupIndex = result.groups.size();

            result.groups.push_back({i});
            linkedGroups[link] = groupIndex;
        }
        else {
            result.groups[found->second].push_back(i);
        }
    }

    return !result.objects.empty() && !result.groups.empty();
}

std::string changeObjectValues(
    std::string const& source,
    cocos2d::CCPoint position,
    float angle,
    float scale
) {
    std::vector<std::string> parts;

    std::stringstream stream(source);
    std::string part;

    while (std::getline(stream, part, ',')) {
        parts.push_back(part);
    }

    bool hasRotation = false;
    bool hasScale = false;

    for (size_t i = 0; i + 1 < parts.size(); i += 2) {
        try {
            if (parts[i] == "2") {
                parts[i + 1] =
                    fmt::format("{:.3f}", position.x);
            }
            else if (parts[i] == "3") {
                parts[i + 1] =
                    fmt::format("{:.3f}", position.y);
            }
            else if (parts[i] == "6") {
                hasRotation = true;

                float old = std::stof(parts[i + 1]);

                parts[i + 1] =
                    fmt::format("{:.3f}", old + angle);
            }
            else if (parts[i] == "32") {
                hasScale = true;

                float old = std::stof(parts[i + 1]);

                parts[i + 1] =
                    fmt::format("{:.4f}", old * scale);
            }
        }
        catch (...) {
        }
    }

    std::string result;

    for (size_t i = 0; i < parts.size(); i++) {
        if (i) {
            result += ",";
        }

        result += parts[i];
    }

    if (!hasRotation && std::abs(angle) > 0.001f) {
        result += fmt::format(",6,{:.3f}", angle);
    }

    if (!hasScale && std::abs(scale - 1.f) > 0.0001f) {
        result += fmt::format(",32,{:.4f}", scale);
    }

    return result;
}

std::string buildStamp(
    StoredSet const& set,
    size_t groupIndex,
    Placement const& placement,
    float scale
) {
    if (groupIndex >= set.groups.size()) {
        return {};
    }

    auto const& group = set.groups[groupIndex];

    if (group.empty()) {
        return {};
    }

    size_t firstIndex = group.front();

    if (firstIndex >= set.bounds.size()) {
        return {};
    }

    float baseX = set.bounds[firstIndex].relativeX;
    float baseY = set.bounds[firstIndex].relativeY;

    float radians =
        placement.angle * static_cast<float>(PI / 180.0);

    float cosine = std::cos(radians);
    float sine = std::sin(radians);

    std::string data;

    for (auto objectIndex : group) {
        if (objectIndex >= set.objects.size()) {
            continue;
        }

        if (objectIndex >= set.bounds.size()) {
            continue;
        }

        auto const& bounds = set.bounds[objectIndex];

        float localX = bounds.relativeX - baseX;
        float localY = bounds.relativeY - baseY;

        float rotatedX =
            localX * cosine - localY * sine;

        float rotatedY =
            localX * sine + localY * cosine;

        float offsetX =
            bounds.offsetX * cosine -
            bounds.offsetY * sine;

        float offsetY =
            bounds.offsetX * sine +
            bounds.offsetY * cosine;

        float finalX =
            placement.position.x +
            rotatedX * scale -
            offsetX * scale;

        float finalY =
            placement.position.y +
            rotatedY * scale -
            offsetY * scale;

        data += changeObjectValues(
            set.objects[objectIndex],
            ccp(finalX, finalY),
            placement.angle,
            scale
        );

        data += ";";
    }

    return data;
}

std::vector<Placement> makePlacements(
    std::vector<EdgeInfo> const& edges,
    float spacing,
    float offset
) {
    std::vector<Placement> result;

    spacing = std::max(4.f, spacing);

    for (auto const& edge : edges) {
        if (result.size() >= MAX_PLACEMENTS) {
            break;
        }

        double dx = edge.b.x - edge.a.x;
        double dy = edge.b.y - edge.a.y;

        double length = std::sqrt(dx * dx + dy * dy);

        if (length < 0.001) {
            continue;
        }

        size_t count = std::max<size_t>(
            1,
            static_cast<size_t>(
                std::ceil(length / spacing)
            )
        );

        double actualSpacing =
            length / static_cast<double>(count);

        float angle = static_cast<float>(
            -std::atan2(dy, dx) * 180.0 / PI
        );

        for (size_t i = 0; i < count; i++) {
            if (result.size() >= MAX_PLACEMENTS) {
                break;
            }

            double distance =
                (static_cast<double>(i) + 0.5) *
                actualSpacing;

            double t = distance / length;

            double x = edge.a.x + dx * t;
            double y = edge.a.y + dy * t;

            x += edge.normalX * offset;
            y += edge.normalY * offset;

            result.push_back({
                ccp(
                    static_cast<float>(x),
                    static_cast<float>(y)
                ),
                angle
            });
        }
    }

    return result;
}

bool generateFromEdges(
    std::vector<EdgeInfo> const& edges
) {
    loadShapeOutlineSettings();

    if (!g_shapeOutlineSettings.enabled) {
        return true;
    }

    if (edges.empty()) {
        return false;
    }

    auto ui = EditorUI::get();
    auto editor = LevelEditorLayer::get();

    if (
        !ui ||
        !editor ||
        !editor->m_objectLayer ||
        !editor->m_drawGridLayer
    ) {
        return false;
    }

    StoredSet set;

    if (!loadStoredSet(g_shapeOutlineSettings.brushSet, set)) {
        log::warn(
            "Polygon Outline: selected Brush Set is unavailable"
        );

        return false;
    }

    auto placements = makePlacements(
        edges,
        g_shapeOutlineSettings.spacing,
        g_shapeOutlineSettings.offset
    );

    if (placements.empty()) {
        return false;
    }

    float gridSize =
        editor->m_drawGridLayer->m_gridSize;

    if (gridSize <= 0.f) {
        return false;
    }

    std::string allObjectData;
    size_t generatedCount = 0;

    float scale = std::clamp(
        g_shapeOutlineSettings.scale,
        0.05f,
        10.f
    );

    for (auto const& placement : placements) {
        if (set.groups.empty()) {
            continue;
        }

        std::uniform_int_distribution<size_t> randomGroup(
            0,
            set.groups.size() - 1
        );

        size_t groupIndex = randomGroup(g_outlineRandom);

        Placement finalPlacement = placement;

        // Сохраняем существующую поправку Shape Brush.
        finalPlacement.position.y -= gridSize * 3.f;

        allObjectData += buildStamp(
            set,
            groupIndex,
            finalPlacement,
            scale
        );

        generatedCount++;
    }

    if (allObjectData.empty()) {
        return false;
    }

    ui->deselectAll();

    ui->pasteObjects(
        allObjectData,
        false,
        false
    );

    if (
        ui->m_selectedObjects &&
        ui->m_selectedObjects->count() > 1
    ) {
        ui->onGroupSticky(nullptr);
    }

    ui->deselectAll();

    log::info(
        "Polygon Outline: generated {} stamps from {} edges",
        generatedCount,
        edges.size()
    );

    return true;
}

} // namespace

void loadShapeOutlineSettings() {
    g_shapeOutlineSettings.enabled =
        Mod::get()->getSavedValue<bool>(
            "shape-outline-enabled",
            false
        );

    g_shapeOutlineSettings.brushSet =
        Mod::get()->getSavedValue<int>(
            "shape-outline-set",
            -1
        );

    g_shapeOutlineSettings.spacing =
        Mod::get()->getSavedValue<float>(
            "shape-outline-spacing",
            24.f
        );

    g_shapeOutlineSettings.scale =
        Mod::get()->getSavedValue<float>(
            "shape-outline-scale",
            1.f
        );

    g_shapeOutlineSettings.offset =
        Mod::get()->getSavedValue<float>(
            "shape-outline-offset",
            0.f
        );

    auto names =
        Mod::get()->getSavedValue<std::vector<std::string>>(
            "brush-set-names",
            {}
        );

    if (names.empty()) {
        g_shapeOutlineSettings.brushSet = -1;
    }
    else if (
        g_shapeOutlineSettings.brushSet < 0 ||
        g_shapeOutlineSettings.brushSet >=
            static_cast<int>(names.size())
    ) {
        g_shapeOutlineSettings.brushSet = 0;
    }

    g_shapeOutlineSettings.spacing = std::clamp(
        g_shapeOutlineSettings.spacing,
        4.f,
        200.f
    );

    g_shapeOutlineSettings.scale = std::clamp(
        g_shapeOutlineSettings.scale,
        0.05f,
        10.f
    );

    g_shapeOutlineSettings.offset = std::clamp(
        g_shapeOutlineSettings.offset,
        -200.f,
        200.f
    );
}

void saveShapeOutlineSettings() {
    Mod::get()->setSavedValue(
        "shape-outline-enabled",
        g_shapeOutlineSettings.enabled
    );

    Mod::get()->setSavedValue(
        "shape-outline-set",
        g_shapeOutlineSettings.brushSet
    );

    Mod::get()->setSavedValue(
        "shape-outline-spacing",
        g_shapeOutlineSettings.spacing
    );

    Mod::get()->setSavedValue(
        "shape-outline-scale",
        g_shapeOutlineSettings.scale
    );

    Mod::get()->setSavedValue(
        "shape-outline-offset",
        g_shapeOutlineSettings.offset
    );
}

bool shapeOutlineGenerateFromTriangles(
    std::vector<ShapeTriangle> const& triangles
) {
    return generateFromEdges(
        getBoundaryEdges(triangles)
    );
}

bool shapeOutlineGenerateFromContours(
    std::vector<std::vector<ShapePoint>> const& contours
) {
    return generateFromEdges(
        getContourEdges(contours)
    );
}

bool shapeOutlineGenerateFromPolygon(
    std::vector<ShapePoint> const& polygon
) {
    if (polygon.size() < 3) {
        return false;
    }

    auto triangles = shape_editor::triangulate(polygon);

    if (triangles.empty()) {
        return false;
    }

    return shapeOutlineGenerateFromTriangles(triangles);
}
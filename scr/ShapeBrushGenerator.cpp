
#include "ShapeBrushGenerator.hpp"
#include "ArtStudioCore.hpp"
#include "ShapeEditorCore.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace geode::prelude;

ShapeBrushSettings g_shapeBrushSettings;
std::vector<int> g_shapeBrushSelectedSets;

namespace {

constexpr double PI = 3.14159265358979323846;
constexpr size_t MAX_PLACEMENTS = 2500;

struct StoredBrushSet {
    std::vector<std::string> objects;
    std::vector<BrushBounds> bounds;
    std::vector<int> links;
    std::vector<std::vector<size_t>> groups;
};

struct Placement {
    cocos2d::CCPoint position;
    float angle = 0.f;
    float normalX = 0.f;
    float normalY = 0.f;
    bool alignToEdge = false;
};

std::mt19937 s_random{std::random_device{}()};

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

    for (size_t i = 0; i + 1 < parts.size(); i += 2) {
        try {
            if (parts[i] == "2") {
                parts[i + 1] = fmt::format("{:.3f}", position.x);
            }
            else if (parts[i] == "3") {
                parts[i + 1] = fmt::format("{:.3f}", position.y);
            }
            else if (parts[i] == "6") {
                hasRotation = true;
                float old = std::stof(parts[i + 1]);
                parts[i + 1] = fmt::format("{:.3f}", old + angle);
            }
            else if (parts[i] == "32") {
                float old = std::stof(parts[i + 1]);
                parts[i + 1] = fmt::format("{:.4f}", old * scale);
            }
        }
        catch (...) {
        }
    }

    std::string result;

    for (size_t i = 0; i < parts.size(); i++) {
        if (i) result += ",";
        result += parts[i];
    }

    if (!hasRotation && std::abs(angle) > 0.001f) {
        result += fmt::format(",6,{:.3f}", angle);
    }

    return result;
}

bool pointInsidePolygon(
    ShapePoint const& point,
    std::vector<ShapePoint> const& polygon
) {
    bool inside = false;

    if (polygon.size() < 3) return false;

    size_t j = polygon.size() - 1;

    for (size_t i = 0; i < polygon.size(); i++) {
        auto const& a = polygon[i];
        auto const& b = polygon[j];

        bool crosses =
            ((a.y > point.y) != (b.y > point.y)) &&
            (point.x <
                (b.x - a.x) * (point.y - a.y) /
                ((b.y - a.y) == 0.0 ? 0.000001 : b.y - a.y) +
                a.x);

        if (crosses) inside = !inside;
        j = i;
    }

    return inside;
}

std::vector<ShapePoint> getPolygon() {
    return shapeEditorBuildOutline();
}

bool loadStoredSet(int index, StoredBrushSet& result) {
    auto names = Mod::get()->getSavedValue<std::vector<std::string>>(
        "brush-set-names",
        {}
    );

    if (index < 0 || index >= static_cast<int>(names.size())) {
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

float nearestTangentAngle(
    ShapePoint const& point,
    std::vector<ShapePoint> const& polygon
) {
    double bestDistance = 1e100;
    float bestAngle = 0.f;

    for (size_t i = 0; i < polygon.size(); ++i) {
        auto const& a = polygon[i];
        auto const& b = polygon[(i + 1) % polygon.size()];

        double dx = b.x - a.x;
        double dy = b.y - a.y;
        double lengthSquared = dx * dx + dy * dy;

        if (lengthSquared < 0.000001) continue;

        double t = (
            (point.x - a.x) * dx +
            (point.y - a.y) * dy
        ) / lengthSquared;

        t = std::clamp(t, 0.0, 1.0);

        double closestX = a.x + dx * t;
        double closestY = a.y + dy * t;
        double distanceX = point.x - closestX;
        double distanceY = point.y - closestY;

        double distanceSquared =
            distanceX * distanceX + distanceY * distanceY;

        if (distanceSquared < bestDistance) {
            bestDistance = distanceSquared;
            bestAngle = static_cast<float>(
                std::atan2(dy, dx) * 180.0 / PI
            );
        }
    }

    return bestAngle;
}

std::vector<Placement> makeInsidePlacements(
    std::vector<ShapePoint> const& polygon,
    float spacing
) {
    std::vector<Placement> result;

    if (polygon.size() < 3) return result;

    double minX = polygon[0].x;
    double maxX = polygon[0].x;
    double minY = polygon[0].y;
    double maxY = polygon[0].y;

    for (auto const& point : polygon) {
        minX = std::min(minX, point.x);
        maxX = std::max(maxX, point.x);
        minY = std::min(minY, point.y);
        maxY = std::max(maxY, point.y);
    }

    spacing = std::max(8.f, spacing);

    size_t row = 0;

    for (double y = minY + spacing * 0.5;
         y <= maxY;
         y += spacing, row++) {

        double rowOffset = (row % 2) ? spacing * 0.5 : 0.0;

        for (double x = minX + spacing * 0.5 + rowOffset;
             x <= maxX;
             x += spacing) {

            if (result.size() >= MAX_PLACEMENTS) {
                return result;
            }

            ShapePoint point{x, y};

            if (pointInsidePolygon(point, polygon)) {
                result.push_back({
                    ccp(
                        static_cast<float>(x),
                        static_cast<float>(y)
                    ),
                    nearestTangentAngle(point, polygon)
                });
            }
        }
    }

    return result;
}

std::vector<Placement> makeOutsidePlacements(
    std::vector<ShapePoint> const& polygon,
    float spacing,
    float offset
) {
    std::vector<Placement> result;

    if (polygon.size() < 3) return result;

    spacing = std::max(8.f, spacing);

    double area = shape_editor::signedArea(polygon);
    double normalDirection = area >= 0.0 ? -1.0 : 1.0;

    for (size_t i = 0; i < polygon.size(); i++) {
        auto const& a = polygon[i];
        auto const& b = polygon[(i + 1) % polygon.size()];

        double dx = b.x - a.x;
        double dy = b.y - a.y;
        double length = std::sqrt(dx * dx + dy * dy);

        if (length < 0.001) continue;

        double tangentX = dx / length;
        double tangentY = dy / length;

        double normalX = -tangentY * normalDirection;
        double normalY = tangentX * normalDirection;

        float angle = static_cast<float>(
            std::atan2(dy, dx) * 180.0 / PI
        );

        size_t steps = std::max<size_t>(
            1,
            static_cast<size_t>(std::ceil(length / spacing))
        );

        for (size_t step = 0; step < steps; step++) {
            if (result.size() >= MAX_PLACEMENTS) {
                return result;
            }

            double t = static_cast<double>(step) /
                static_cast<double>(steps);

            double x = a.x + dx * t + normalX * offset;
            double y = a.y + dy * t + normalY * offset;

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

// PATH: ставим объекты вдоль контура.
// Центр каждого объекта смещается на его реальную
// половину толщины в направлении внешней нормали.
std::vector<Placement> makePathPlacements(
    std::vector<ShapePoint> const& polygon,
    float spacing,
    float offset
) {
    std::vector<Placement> result;

    if (polygon.size() < 2) return result;

    spacing = std::max(8.f, spacing);

    double area = shape_editor::signedArea(polygon);
    double normalDirection = area >= 0.0 ? -1.0 : 1.0;

    for (size_t i = 0; i < polygon.size(); i++) {
        auto const& a = polygon[i];
        auto const& b = polygon[(i + 1) % polygon.size()];

        double dx = b.x - a.x;
        double dy = b.y - a.y;
        double length = std::sqrt(dx * dx + dy * dy);

        if (length < 0.001) continue;

        double tangentX = dx / length;
        double tangentY = dy / length;

        double normalX = -tangentY * normalDirection;
        double normalY = tangentX * normalDirection;

        // В Geometry Dash знак поворота противоположен
        // математическому углу atan2.
        float angle = static_cast<float>(
            -std::atan2(dy, dx) * 180.0 / PI
        );

        size_t count = std::max<size_t>(
            1,
            static_cast<size_t>(std::ceil(length / spacing))
        );

        double actualSpacing = length / count;

        for (size_t step = 0; step < count; step++) {
            if (result.size() >= MAX_PLACEMENTS) {
                return result;
            }

            double distance = (step + 0.5) * actualSpacing;
            double t = distance / length;

            double x = a.x + dx * t;
            double y = a.y + dy * t;

            result.push_back({
                ccp(
                    static_cast<float>(x + normalX * offset),
                    static_cast<float>(y + normalY * offset)
                ),
                angle,
                static_cast<float>(normalX),
                static_cast<float>(normalY),
                true
            });
        }
    }

    return result;
}

// Рассчитываем смещение от центра объекта до его внешней грани.
// Учитываем обе стороны прямоугольника, а не только height.
float getPathHalfThickness(
    BrushBounds const& bounds,
    float angle,
    float scale
) {
    float radians = angle * static_cast<float>(PI / 180.0);

    float halfWidth = std::max(1.f, bounds.width) * 0.5f;
    float halfHeight = std::max(1.f, bounds.height) * 0.5f;

    float projected =
        std::abs(std::sin(radians)) * halfWidth +
        std::abs(std::cos(radians)) * halfHeight;

    return projected * scale;
}

std::string buildStamp(
    StoredBrushSet const& set,
    size_t groupIndex,
    Placement const& placement,
    float scale
) {
    if (groupIndex >= set.groups.size()) return {};

    auto const& group = set.groups[groupIndex];
    if (group.empty()) return {};

    size_t firstIndex = group.front();

    if (firstIndex >= set.bounds.size()) return {};

    float baseX = set.bounds[firstIndex].relativeX;
    float baseY = set.bounds[firstIndex].relativeY;

    float radians = placement.angle *
        static_cast<float>(PI / 180.0);

    float cosine = std::cos(radians);
    float sine = std::sin(radians);

    std::string data;

    for (auto objectIndex : group) {
        if (objectIndex >= set.objects.size()) continue;
        if (objectIndex >= set.bounds.size()) continue;

        auto const& bounds = set.bounds[objectIndex];

        float localX = bounds.relativeX - baseX;
        float localY = bounds.relativeY - baseY;

        float rotatedX = localX * cosine - localY * sine;
        float rotatedY = localX * sine + localY * cosine;

        float offsetX =
            bounds.offsetX * cosine - bounds.offsetY * sine;

        float offsetY =
            bounds.offsetX * sine + bounds.offsetY * cosine;

        float finalX =
            placement.position.x + rotatedX * scale - offsetX * scale;

        float finalY =
            placement.position.y + rotatedY * scale - offsetY * scale;

        if (placement.alignToEdge) {
            float halfThickness = getPathHalfThickness(
                bounds,
                placement.angle,
                scale
            );

            finalX += placement.normalX * halfThickness;
            finalY += placement.normalY * halfThickness;
        }

        auto position = ccp(finalX, finalY);

        data += changeObjectValues(
            set.objects[objectIndex],
            position,
            placement.angle,
            scale
        );

        data += ";";
    }

    return data;
}

} // namespace

bool shapeBrushGenerate() {
    if (!g_shapePolygon.closed) {
        FLAlertLayer::create(
            "SHAPE BRUSH",
            "Finish a shape first.",
            "OK"
        )->show();

        return false;
    }

    auto ui = EditorUI::get();
    auto editor = LevelEditorLayer::get();

    if (!ui || !editor || !editor->m_objectLayer ||
        !editor->m_drawGridLayer) {
        return false;
    }

    float gridSize = editor->m_drawGridLayer->m_gridSize;
    if (gridSize <= 0.f) return false;

    if (g_shapeBrushSelectedSets.empty()) {
        FLAlertLayer::create(
            "SHAPE BRUSH",
            "Select at least one Brush Set.",
            "OK"
        )->show();

        return false;
    }

    auto polygon = getPolygon();

    if (polygon.size() < 3) return false;

    std::vector<StoredBrushSet> sets;

    for (int index : g_shapeBrushSelectedSets) {
        StoredBrushSet set;

        if (loadStoredSet(index, set)) {
            sets.push_back(std::move(set));
        }
    }

    if (sets.empty()) return false;

    std::vector<Placement> placements;

    if (g_shapeBrushSettings.mode == ShapeBrushMode::Inside) {
        placements = makeInsidePlacements(
            polygon,
            g_shapeBrushSettings.spacing
        );
    }
    else if (g_shapeBrushSettings.mode == ShapeBrushMode::Outside) {
        placements = makeOutsidePlacements(
            polygon,
            g_shapeBrushSettings.spacing,
            g_shapeBrushSettings.offset
        );
    }
    else {
        placements = makePathPlacements(
            polygon,
            g_shapeBrushSettings.spacing,
            g_shapeBrushSettings.offset
        );
    }

    if (placements.empty()) return false;

    std::string allObjectData;
    size_t generatedCount = 0;

    std::uniform_int_distribution<size_t> randomSet(
        0,
        sets.size() - 1
    );

    size_t sequentialSet = 0;

    for (auto const& placement : placements) {
        size_t setIndex = 0;

        if (g_shapeBrushSettings.distribution ==
            ShapeBrushDistribution::Random) {

            setIndex = randomSet(s_random);
        }
        else {
            setIndex = sequentialSet % sets.size();
            sequentialSet++;
        }

        auto const& set = sets[setIndex];

        if (set.groups.empty()) continue;

        size_t groupIndex = 0;

        if (g_shapeBrushSettings.distribution ==
            ShapeBrushDistribution::Random) {

            std::uniform_int_distribution<size_t> randomGroup(
                0,
                set.groups.size() - 1
            );

            groupIndex = randomGroup(s_random);
        }
        else {
            groupIndex = generatedCount % set.groups.size();
        }

        Placement finalPlacement = placement;

        // Та же вертикальная поправка, что используется
        // в обычном Object Brush.
        finalPlacement.position.y -= gridSize * 3.f;

        if (!g_shapeBrushSettings.rotateToPath) {
            finalPlacement.angle = 0.f;
        }

        allObjectData += buildStamp(
            set,
            groupIndex,
            finalPlacement,
            std::max(0.05f, g_shapeBrushSettings.scale)
        );

        generatedCount++;
    }

    if (allObjectData.empty()) return false;

    ui->pasteObjects(allObjectData, false, false);

    log::info(
        "Shape Brush: generated {} stamps from {} sets",
        generatedCount,
        sets.size()
    );

    return true;
}

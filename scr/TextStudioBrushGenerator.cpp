#include "TextStudioBrushGenerator.hpp"
#include "TextStudioShape.hpp"
#include "ArtStudioCore.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace geode::prelude;

TextStudioBrushSettings g_textStudioBrushSettings;
std::vector<int> g_textStudioBrushSelectedSets;

namespace {

constexpr double PI = 3.14159265358979323846;
constexpr size_t MAX_PLACEMENTS = 2500;

struct Ring {
    std::vector<TextStudioPoint> points;
    int parent = -1;
    int depth = 0;
    double area = 0.0;
};

struct StoredSet {
    std::vector<std::string> objects;
    std::vector<BrushBounds> bounds;
    std::vector<int> links;
    std::vector<std::vector<size_t>> groups;
};

struct Placement {
    CCPoint position;
    float angle = 0.f;
};

std::mt19937 rng{std::random_device{}()};

double ringArea(std::vector<TextStudioPoint> const& ring) {
    double area = 0.0;

    for (size_t i = 0; i < ring.size(); ++i) {
        auto const& a = ring[i];
        auto const& b = ring[(i + 1) % ring.size()];
        area += a.x * b.y - b.x * a.y;
    }

    return area * 0.5;
}

bool insideRing(
    TextStudioPoint const& p,
    std::vector<TextStudioPoint> const& ring
) {
    bool inside = false;
    if (ring.size() < 3) return false;

    for (size_t i = 0, j = ring.size() - 1;
         i < ring.size(); j = i++) {
        auto const& a = ring[i];
        auto const& b = ring[j];

        if (((a.y > p.y) != (b.y > p.y)) &&
            p.x < (b.x - a.x) * (p.y - a.y) /
            ((b.y - a.y) == 0.0 ? 1e-12 : b.y - a.y) + a.x) {
            inside = !inside;
        }
    }

    return inside;
}

float nearestTangentAngle(
    TextStudioPoint const& point,
    std::vector<Ring> const& rings
) {
    double bestDistance = 1e100;
    float bestAngle = 0.f;

    for (auto const& ring : rings) {
        auto const& points = ring.points;

        for (size_t i = 0; i < points.size(); ++i) {
            auto const& a = points[i];
            auto const& b = points[(i + 1) % points.size()];

            double dx = b.x - a.x;
            double dy = b.y - a.y;
            double len2 = dx * dx + dy * dy;

            if (len2 < 0.000001) continue;

            double t = std::clamp(
                ((point.x - a.x) * dx + (point.y - a.y) * dy) / len2,
                0.0, 1.0
            );

            double px = a.x + dx * t;
            double py = a.y + dy * t;
            double ex = point.x - px;
            double ey = point.y - py;
            double distance = ex * ex + ey * ey;

            if (distance < bestDistance) {
                bestDistance = distance;
                bestAngle = static_cast<float>(
                    std::atan2(dy, dx) * 180.0 / PI
                );
            }
        }
    }

    return bestAngle;
}

std::vector<TextStudioPoint> sampleContour(
    TextStudioContour const& contour
) {
    std::vector<TextStudioPoint> result;
    constexpr int steps = 8;

    size_t count = contour.vertices.size();

    if (count < 3 || contour.controls.size() != count) {
        return result;
    }

    for (size_t i = 0; i < count; ++i) {
        auto const& a = contour.vertices[i];
        auto const& b = contour.vertices[(i + 1) % count];
        auto const& c = contour.controls[i];

        bool curved = i < contour.curved.size() && contour.curved[i];

        for (int step = 0; step < steps; ++step) {
            double t = static_cast<double>(step) / steps;

            if (curved) {
                double u = 1.0 - t;
                result.push_back({
                    u*u*a.x + 2*u*t*c.x + t*t*b.x,
                    u*u*a.y + 2*u*t*c.y + t*t*b.y
                });
            }
            else {
                result.push_back({
                    a.x + (b.x-a.x)*t,
                    a.y + (b.y-a.y)*t
                });
            }
        }
    }

    return result;
}

std::vector<Ring> collectRings(
    std::vector<TextStudioGlyphShape> const& glyphs
) {
    std::vector<Ring> result;

    for (auto const& glyph : glyphs) {
        size_t start = result.size();

        for (auto const& contour : glyph.contours) {
            auto points = sampleContour(contour);
            if (points.size() < 3) continue;

            Ring ring;
            ring.area = std::abs(ringArea(points));
            ring.points = std::move(points);

            if (ring.area > 0.001) {
                result.push_back(std::move(ring));
            }
        }

        for (size_t i = start; i < result.size(); ++i) {
            double smallest = 1e100;

            for (size_t j = start; j < result.size(); ++j) {
                if (i == j || result[j].area <= result[i].area) continue;

                if (insideRing(
                    result[i].points.front(),
                    result[j].points
                ) && result[j].area < smallest) {
                    smallest = result[j].area;
                    result[i].parent = static_cast<int>(j);
                }
            }
        }

        for (size_t i = start; i < result.size(); ++i) {
            int p = result[i].parent;
            int guard = 0;

            while (p >= 0 && guard++ < 1000) {
                result[i].depth++;
                p = result[static_cast<size_t>(p)].parent;
            }
        }
    }

    return result;
}

bool insideGlyph(
    TextStudioPoint const& point,
    std::vector<Ring> const& rings
) {
    bool inside = false;

    for (auto const& ring : rings) {
        if (insideRing(point, ring.points)) inside = !inside;
    }

    return inside;
}

std::vector<Placement> makeInside(
    std::vector<Ring> const& rings,
    float spacing
) {
    std::vector<Placement> result;
    if (rings.empty()) return result;

    double minX = 1e100, minY = 1e100;
    double maxX = -1e100, maxY = -1e100;

    for (auto const& ring : rings) {
        for (auto const& p : ring.points) {
            minX = std::min(minX, p.x);
            minY = std::min(minY, p.y);
            maxX = std::max(maxX, p.x);
            maxY = std::max(maxY, p.y);
        }
    }

    spacing = std::max(8.f, spacing);
    size_t row = 0;

    for (double y = minY + spacing * 0.5;
         y <= maxY; y += spacing, ++row) {
        double shift = row % 2 ? spacing * 0.5 : 0.0;

        for (double x = minX + spacing * 0.5 + shift;
             x <= maxX; x += spacing) {
            if (result.size() >= MAX_PLACEMENTS) return result;

            TextStudioPoint point{x, y};

            if (insideGlyph(point, rings)) {
                result.push_back({
                    ccp(static_cast<float>(x), static_cast<float>(y)),
                    nearestTangentAngle(point, rings)
                });
            }
        }
    }

    return result;
}

std::vector<Placement> makeOutside(
    std::vector<Ring> const& rings,
    float spacing,
    float offset
) {
    std::vector<Placement> result;
    spacing = std::max(8.f, spacing);

    for (auto const& ring : rings) {
        if (ring.depth % 2 != 0) continue;

        auto const& points = ring.points;
        double direction = ringArea(points) >= 0.0 ? -1.0 : 1.0;

        for (size_t i = 0; i < points.size(); ++i) {
            auto const& a = points[i];
            auto const& b = points[(i + 1) % points.size()];

            double dx = b.x - a.x;
            double dy = b.y - a.y;
            double length = std::sqrt(dx*dx + dy*dy);

            if (length < 0.001) continue;

            double tx = dx / length;
            double ty = dy / length;
            double nx = -ty * direction;
            double ny = tx * direction;

            float angle = static_cast<float>(
                std::atan2(dy, dx) * 180.0 / PI
            );

            size_t steps = std::max<size_t>(
                1, static_cast<size_t>(std::ceil(length / spacing))
            );

            for (size_t step = 0; step < steps; ++step) {
                if (result.size() >= MAX_PLACEMENTS) return result;

                double t = static_cast<double>(step) / steps;

                result.push_back({
                    ccp(
                        static_cast<float>(a.x + dx*t + nx*offset),
                        static_cast<float>(a.y + dy*t + ny*offset)
                    ),
                    angle
                });
            }
        }
    }

    return result;
}

// PATH: размещение вдоль внешних контуров букв.
std::vector<Placement> makePath(
    std::vector<Ring> const& rings,
    float spacing
) {
    std::vector<Placement> result;
    spacing = std::max(8.f, spacing);

    for (auto const& ring : rings) {
        if (ring.depth % 2 != 0) continue;

        auto const& points = ring.points;
        if (points.size() < 2) continue;

        std::vector<double> lengths;
        double perimeter = 0.0;

        for (size_t i = 0; i < points.size(); ++i) {
            auto const& a = points[i];
            auto const& b = points[(i + 1) % points.size()];

            double dx = b.x - a.x;
            double dy = b.y - a.y;
            double length = std::sqrt(dx*dx + dy*dy);

            lengths.push_back(length);
            perimeter += length;
        }

        if (perimeter < 0.001) continue;

        size_t count = std::max<size_t>(
            1, static_cast<size_t>(std::floor(perimeter / spacing))
        );

        double actualSpacing = perimeter / count;

        for (size_t n = 0; n < count; ++n) {
            if (result.size() >= MAX_PLACEMENTS) return result;

            double distance = n * actualSpacing;
            double traversed = 0.0;

            for (size_t i = 0; i < points.size(); ++i) {
                double length = lengths[i];
                if (length < 0.001) continue;

                if (distance <= traversed + length ||
                    i + 1 == points.size()) {
                    auto const& a = points[i];
                    auto const& b = points[(i + 1) % points.size()];

                    double t = std::clamp(
                        (distance - traversed) / length, 0.0, 1.0
                    );

                    double x = a.x + (b.x-a.x)*t;
                    double y = a.y + (b.y-a.y)*t;

                    double tx = (b.x-a.x) / length;
                    double ty = (b.y-a.y) / length;

                    auto const& prev =
                        points[(i + points.size() - 1) % points.size()];
                    auto const& next =
                        points[(i + 2) % points.size()];

                    double px = a.x - prev.x;
                    double py = a.y - prev.y;
                    double nx = next.x - b.x;
                    double ny = next.y - b.y;

                    double pl = std::sqrt(px*px + py*py);
                    double nl = std::sqrt(nx*nx + ny*ny);

                    if (pl > 0.001) {
                        tx += px / pl;
                        ty += py / pl;
                    }

                    if (nl > 0.001) {
                        tx += nx / nl;
                        ty += ny / nl;
                    }

                    result.push_back({
                        ccp(static_cast<float>(x), static_cast<float>(y)),
                        static_cast<float>(std::atan2(ty, tx) * 180.0 / PI)
                    });

                    break;
                }

                traversed += length;
            }
        }
    }

    return result;
}

bool loadSet(int index, StoredSet& set) {
    auto names = Mod::get()->getSavedValue<std::vector<std::string>>(
        "brush-set-names", {}
    );

    if (index < 0 || index >= static_cast<int>(names.size())) {
        return false;
    }

    set.objects =
        Mod::get()->getSavedValue<std::vector<std::string>>(
            fmt::format("brush-set-data-{}", index), {}
        );

    auto savedBounds =
        Mod::get()->getSavedValue<std::vector<std::string>>(
            fmt::format("brush-set-bounds-{}", index), {}
        );

    auto savedLinks =
        Mod::get()->getSavedValue<std::vector<std::string>>(
            fmt::format("brush-set-links-{}", index), {}
        );

    for (auto const& saved : savedBounds) {
        BrushBounds b;
        std::stringstream stream(saved);
        std::string part;
        std::vector<float> values;

        while (std::getline(stream, part, ',')) {
            try { values.push_back(std::stof(part)); }
            catch (...) { values.push_back(0.f); }
        }

        if (values.size() >= 4) {
            b.width = std::max(1.f, values[0]);
            b.height = std::max(1.f, values[1]);
            b.offsetX = values[2];
            b.offsetY = values[3];
        }

        if (values.size() >= 6) {
            b.relativeX = values[4];
            b.relativeY = values[5];
        }

        set.bounds.push_back(b);
    }

    for (auto const& saved : savedLinks) {
        try { set.links.push_back(std::stoi(saved)); }
        catch (...) { set.links.push_back(0); }
    }

    while (set.bounds.size() < set.objects.size()) {
        set.bounds.push_back(BrushBounds{});
    }

    while (set.links.size() < set.objects.size()) {
        set.links.push_back(0);
    }

    std::map<int, size_t> groups;

    for (size_t i = 0; i < set.objects.size(); ++i) {
        int link = set.links[i];

        if (link <= 0) {
            set.groups.push_back({i});
            continue;
        }

        auto it = groups.find(link);

        if (it == groups.end()) {
            size_t group = set.groups.size();
            set.groups.push_back({i});
            groups[link] = group;
        }
        else {
            set.groups[it->second].push_back(i);
        }
    }

    return !set.objects.empty() && !set.groups.empty();
}

std::string changeValues(
    std::string const& source,
    CCPoint position,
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
                parts[i+1] = fmt::format("{:.3f}", position.x);
            }
            else if (parts[i] == "3") {
                parts[i+1] = fmt::format("{:.3f}", position.y);
            }
            else if (parts[i] == "6") {
                hasRotation = true;
                parts[i+1] = fmt::format(
                    "{:.3f}", std::stof(parts[i+1]) + angle
                );
            }
            else if (parts[i] == "32") {
                parts[i+1] = fmt::format(
                    "{:.4f}", std::stof(parts[i+1]) * scale
                );
            }
        }
        catch (...) {}
    }

    std::string result;

    for (size_t i = 0; i < parts.size(); ++i) {
        if (i) result += ",";
        result += parts[i];
    }

    if (!hasRotation && std::abs(angle) > 0.001f) {
        result += fmt::format(",6,{:.3f}", angle);
    }

    return result;
}

std::string buildStamp(
    StoredSet const& set,
    size_t groupIndex,
    CCPoint anchor,
    float angle,
    float scale
) {
    if (groupIndex >= set.groups.size()) return {};

    auto const& group = set.groups[groupIndex];
    if (group.empty()) return {};

    size_t first = group.front();
    float baseX = set.bounds[first].relativeX;
    float baseY = set.bounds[first].relativeY;

    float radians = angle * static_cast<float>(PI / 180.0);
    float cs = std::cos(radians);
    float sn = std::sin(radians);

    std::string data;

    for (auto index : group) {
        if (index >= set.objects.size()) continue;

        auto const& b = set.bounds[index];

        float localX = b.relativeX - baseX - b.offsetX;
        float localY = b.relativeY - baseY - b.offsetY;

        CCPoint position = ccp(
            anchor.x + (localX*cs - localY*sn)*scale,
            anchor.y + (localX*sn + localY*cs)*scale
        );

        data += changeValues(set.objects[index], position, angle, scale);
        data += ";";
    }

    return data;
}

} // namespace

bool textStudioBrushGenerate() {
    if (!textStudioIsActive()) return false;

    auto const& glyphs = textStudioGetGlyphs();

    if (glyphs.empty() || g_textStudioBrushSelectedSets.empty()) {
        FLAlertLayer::create(
            "TEXT STUDIO",
            "Select at least one Object Brush Set.",
            "OK"
        )->show();
        return false;
    }

    auto ui = EditorUI::get();
    auto editor = LevelEditorLayer::get();

    if (!ui || !editor || !editor->m_objectLayer) return false;

    auto rings = collectRings(glyphs);
    if (rings.empty()) return false;

    std::vector<StoredSet> sets;

    for (int index : g_textStudioBrushSelectedSets) {
        StoredSet set;
        if (loadSet(index, set)) {
            sets.push_back(std::move(set));
        }
    }

    if (sets.empty()) return false;

    std::vector<Placement> placements;

    if (g_textStudioBrushSettings.mode == TextStudioBrushMode::Inside) {
        placements = makeInside(rings, g_textStudioBrushSettings.spacing);
    }
    else if (g_textStudioBrushSettings.mode == TextStudioBrushMode::Outside) {
        placements = makeOutside(
            rings,
            g_textStudioBrushSettings.spacing,
            g_textStudioBrushSettings.offset
        );
    }
    else {
        placements = makePath(rings, g_textStudioBrushSettings.spacing);
    }

    if (placements.empty()) return false;

    std::uniform_int_distribution<size_t> randomSet(0, sets.size()-1);

    size_t sequential = 0;
    size_t generated = 0;
    std::string allData;

    for (auto const& placement : placements) {
        size_t setIndex =
            g_textStudioBrushSettings.distribution ==
                TextStudioBrushDistribution::Random
            ? randomSet(rng)
            : sequential++ % sets.size();

        auto const& set = sets[setIndex];
        if (set.groups.empty()) continue;

        size_t groupIndex = 0;

        if (g_textStudioBrushSettings.distribution ==
            TextStudioBrushDistribution::Random) {
            std::uniform_int_distribution<size_t> randomGroup(
                0, set.groups.size()-1
            );
            groupIndex = randomGroup(rng);
        }
        else {
            groupIndex = generated % set.groups.size();
        }

        float angle = g_textStudioBrushSettings.rotateToPath
            ? placement.angle : 0.f;

        allData += buildStamp(
            set,
            groupIndex,
            placement.position,
            angle,
            std::max(0.05f, g_textStudioBrushSettings.scale)
        );

        ++generated;
    }

    if (allData.empty()) return false;

    ui->pasteObjects(allData, false, false);

    log::info("Text Studio Brush: generated {} stamps", generated);

    textStudioCancel();
    return true;
}
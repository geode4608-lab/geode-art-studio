
#include "TextStudioShape.hpp"
#include "TextStudioCore.hpp"

#define TTF_FONT_PARSER_IMPLEMENTATION
#include "third_party/ttfParser.h"
#include "third_party/earcut.hpp"

#include <Geode/utils/file.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

using namespace geode::prelude;

namespace {
    constexpr double FONT_SCALE = 0.13;
    constexpr int CURVE_STEPS = 8;
    constexpr double BOX_HANDLE_RADIUS = 23.0;
    constexpr double BOX_PADDING = 10.0;
    constexpr double PI = 3.14159265358979323846;

    struct TextTriangle {
        std::array<TextStudioPoint, 3> points;
    };

    std::vector<TextStudioGlyphShape> g_glyphs;
    std::vector<TextStudioGlyphShape> g_baseGlyphs;
    CCDrawNode* g_preview = nullptr;
    bool g_active = false;

    double g_boxMinX = 0.0;
    double g_boxMinY = 0.0;
    double g_boxMaxX = 1.0;
    double g_boxMaxY = 1.0;

    std::array<TextStudioPoint, 8> g_box = {};
    int g_selectedCorner = -1;
    TextStudioPoint g_lastEditPoint {};

    TextStudioPoint midpoint(TextStudioPoint const& a, TextStudioPoint const& b) {
        return {(a.x + b.x) * 0.5, (a.y + b.y) * 0.5};
    }

    double distanceSquared(TextStudioPoint const& a, TextStudioPoint const& b) {
        double x = a.x - b.x;
        double y = a.y - b.y;
        return x * x + y * y;
    }

    TextStudioPoint bezier(
        TextStudioPoint const& a,
        TextStudioPoint const& c,
        TextStudioPoint const& b,
        double t
    ) {
        double u = 1.0 - t;
        return {
            u * u * a.x + 2.0 * u * t * c.x + t * t * b.x,
            u * u * a.y + 2.0 * u * t * c.y + t * t * b.y
        };
    }

    std::vector<TextStudioPoint> sampleContour(TextStudioContour const& contour) {
        std::vector<TextStudioPoint> out;
        auto count = contour.vertices.size();

        if (count < 3 || contour.controls.size() != count) return out;

        out.reserve(count * CURVE_STEPS);

        for (std::size_t i = 0; i < count; ++i) {
            auto const& a = contour.vertices[i];
            auto const& b = contour.vertices[(i + 1) % count];
            auto const& c = contour.controls[i];

            bool curved = i < contour.curved.size() && contour.curved[i];

            for (int step = 0; step < CURVE_STEPS; ++step) {
                double t = static_cast<double>(step) / CURVE_STEPS;

                out.push_back(
                    curved
                        ? bezier(a, c, b, t)
                        : TextStudioPoint{
                            a.x + (b.x - a.x) * t,
                            a.y + (b.y - a.y) * t
                        }
                );
            }
        }

        return out;
    }

    double ringArea(std::vector<TextStudioPoint> const& ring) {
        double area = 0.0;

        for (std::size_t i = 0; i < ring.size(); ++i) {
            auto const& a = ring[i];
            auto const& b = ring[(i + 1) % ring.size()];
            area += a.x * b.y - b.x * a.y;
        }

        return area * 0.5;
    }

    // Text contour simplification.
    constexpr double TEXT_SIMPLIFY_TOLERANCE = 0.30;

    double pointSegmentDistanceSquared(
        TextStudioPoint const& p,
        TextStudioPoint const& a,
        TextStudioPoint const& b
    ) {
        double dx = b.x - a.x;
        double dy = b.y - a.y;
        double lengthSq = dx * dx + dy * dy;

        if (lengthSq <= 1e-12) {
            return distanceSquared(p, a);
        }

        double t = std::clamp(
            ((p.x - a.x) * dx + (p.y - a.y) * dy) / lengthSq,
            0.0,
            1.0
        );

        double ex = p.x - (a.x + dx * t);
        double ey = p.y - (a.y + dy * t);

        return ex * ex + ey * ey;
    }

    void simplifyOpenChain(
        std::vector<TextStudioPoint> const& points,
        std::size_t first,
        std::size_t last,
        double toleranceSq,
        std::vector<bool>& keep
    ) {
        if (last <= first + 1) return;

        double greatest = toleranceSq;
        std::size_t index = first;

        for (std::size_t i = first + 1; i < last; ++i) {
            double distance = pointSegmentDistanceSquared(
                points[i],
                points[first],
                points[last]
            );

            if (distance > greatest) {
                greatest = distance;
                index = i;
            }
        }

        if (index != first) {
            keep[index] = true;

            simplifyOpenChain(
                points, first, index, toleranceSq, keep
            );

            simplifyOpenChain(
                points, index, last, toleranceSq, keep
            );
        }
    }

    std::vector<TextStudioPoint> simplifyClosedRing(
        std::vector<TextStudioPoint> const& ring,
        double tolerance
    ) {
        if (ring.size() <= 4 || tolerance <= 0.0) {
            return ring;
        }

        std::size_t split = 1;
        double farthest = 0.0;

        for (std::size_t i = 1; i < ring.size(); ++i) {
            double distance = distanceSquared(ring[0], ring[i]);

            if (distance > farthest) {
                farthest = distance;
                split = i;
            }
        }

        std::vector<TextStudioPoint> first(
            ring.begin(),
            ring.begin() + static_cast<std::ptrdiff_t>(split + 1)
        );

        std::vector<TextStudioPoint> second;
        second.reserve(ring.size() - split + 1);

        for (std::size_t i = split; i < ring.size(); ++i) {
            second.push_back(ring[i]);
        }

        second.push_back(ring[0]);

        std::vector<bool> keepFirst(first.size(), false);
        std::vector<bool> keepSecond(second.size(), false);

        keepFirst.front() = keepFirst.back() = true;
        keepSecond.front() = keepSecond.back() = true;

        double toleranceSq = tolerance * tolerance;

        simplifyOpenChain(
            first, 0, first.size() - 1, toleranceSq, keepFirst
        );

        simplifyOpenChain(
            second, 0, second.size() - 1, toleranceSq, keepSecond
        );

        std::vector<TextStudioPoint> result;
        result.reserve(ring.size());

        for (std::size_t i = 0; i + 1 < first.size(); ++i) {
            if (keepFirst[i]) {
                result.push_back(first[i]);
            }
        }

        for (std::size_t i = 0; i + 1 < second.size(); ++i) {
            if (keepSecond[i]) {
                result.push_back(second[i]);
            }
        }

        if (result.size() < 3) {
            return ring;
        }

        double oldArea = ringArea(ring);
        double newArea = ringArea(result);

        if (std::abs(newArea) < 0.001 || oldArea * newArea <= 0.0) {
            return ring;
        }

        return result;
    }

    bool pointInRing(
        TextStudioPoint const& p,
        std::vector<TextStudioPoint> const& ring
    ) {
        bool inside = false;

        if (ring.size() < 3) return false;

        for (std::size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
            auto const& a = ring[i];
            auto const& b = ring[j];

            bool crosses =
                ((a.y > p.y) != (b.y > p.y)) &&
                (
                    p.x <
                    (b.x - a.x) * (p.y - a.y) /
                    ((b.y - a.y) == 0.0 ? 1e-12 : (b.y - a.y))
                    + a.x
                );

            if (crosses) inside = !inside;
        }

        return inside;
    }

    std::vector<TextTriangle> triangulateGlyph(TextStudioGlyphShape const& glyph) {
        std::vector<TextTriangle> triangles;
        std::vector<std::vector<TextStudioPoint>> rings;

        rings.reserve(glyph.contours.size());

        for (auto const& contour : glyph.contours) {
            auto ring = sampleContour(contour);

            if (ring.size() >= 3 && std::abs(ringArea(ring)) > 0.001) {
                ring = simplifyClosedRing(
                    ring,
                    TEXT_SIMPLIFY_TOLERANCE
                );

                rings.push_back(std::move(ring));
            }
        }

        if (rings.empty()) return triangles;

        std::vector<int> parent(rings.size(), -1);
        std::vector<int> depth(rings.size(), 0);
        std::vector<double> areas(rings.size());

        for (std::size_t i = 0; i < rings.size(); ++i) {
            areas[i] = std::abs(ringArea(rings[i]));
        }

        for (std::size_t i = 0; i < rings.size(); ++i) {
            double smallest = std::numeric_limits<double>::max();
            auto probe = rings[i].front();

            for (std::size_t j = 0; j < rings.size(); ++j) {
                if (i == j || areas[j] <= areas[i]) continue;

                if (pointInRing(probe, rings[j]) && areas[j] < smallest) {
                    smallest = areas[j];
                    parent[i] = static_cast<int>(j);
                }
            }
        }

        for (std::size_t i = 0; i < rings.size(); ++i) {
            int p = parent[i];
            int guard = 0;

            while (p >= 0 && guard++ < static_cast<int>(rings.size())) {
                depth[i]++;
                p = parent[static_cast<std::size_t>(p)];
            }
        }

        for (std::size_t outer = 0; outer < rings.size(); ++outer) {
            if (depth[outer] % 2 != 0) continue;

            using EarPoint = std::array<double, 2>;

            std::vector<std::vector<EarPoint>> polygon;
            std::vector<TextStudioPoint> flattened;

            auto appendRing = [&](std::size_t index) {
                std::vector<EarPoint> earRing;
                earRing.reserve(rings[index].size());

                for (auto const& p : rings[index]) {
                    earRing.push_back({p.x, p.y});
                    flattened.push_back(p);
                }

                polygon.push_back(std::move(earRing));
            };

            appendRing(outer);

            for (std::size_t hole = 0; hole < rings.size(); ++hole) {
                if (
                    parent[hole] == static_cast<int>(outer) &&
                    depth[hole] == depth[outer] + 1
                ) {
                    appendRing(hole);
                }
            }

            auto indices = mapbox::earcut<std::uint32_t>(polygon);

            for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
                if (
                    indices[i] >= flattened.size() ||
                    indices[i + 1] >= flattened.size() ||
                    indices[i + 2] >= flattened.size()
                ) {
                    continue;
                }

                auto const& a = flattened[indices[i]];
                auto const& b = flattened[indices[i + 1]];
                auto const& c = flattened[indices[i + 2]];

                double twiceArea = std::abs(
                    (b.x - a.x) * (c.y - a.y) -
                    (b.y - a.y) * (c.x - a.x)
                );

                constexpr double MIN_TRIANGLE_AREA = 1.25;

                if (twiceArea * 0.5 < MIN_TRIANGLE_AREA) continue;

                triangles.push_back({{a, b, c}});
            }
        }

        return triangles;
    }

    std::vector<std::uint32_t> decodeUTF8(std::string const& text) {
        std::vector<std::uint32_t> out;

        for (std::size_t i = 0; i < text.size();) {
            unsigned char c = static_cast<unsigned char>(text[i]);

            std::uint32_t value = 0;
            std::size_t length = 1;

            if (c < 0x80) {
                value = c;
            }
            else if ((c & 0xE0) == 0xC0 && i + 1 < text.size()) {
                value = c & 0x1F;
                length = 2;
            }
            else if ((c & 0xF0) == 0xE0 && i + 2 < text.size()) {
                value = c & 0x0F;
                length = 3;
            }
            else if ((c & 0xF8) == 0xF0 && i + 3 < text.size()) {
                value = c & 0x07;
                length = 4;
            }
            else {
                out.push_back('?');
                ++i;
                continue;
            }

            bool valid = true;

            for (std::size_t j = 1; j < length; ++j) {
                unsigned char next = static_cast<unsigned char>(text[i + j]);

                if ((next & 0xC0) != 0x80) {
                    valid = false;
                    break;
                }

                value = (value << 6) | (next & 0x3F);
            }

            if (!valid) {
                out.push_back('?');
                ++i;
            }
            else {
                out.push_back(value);
                i += length;
            }
        }

        return out;
    }

    bool getEditorOrigin(TextStudioPoint& origin) {
        auto editor = LevelEditorLayer::get();
        auto ui = EditorUI::get();

        if (!editor || !editor->m_objectLayer || !ui) return false;

        auto size = ui->getContentSize();
        auto world = ui->convertToWorldSpace(
            ccp(size.width * 0.5f, size.height * 0.5f)
        );

        auto local = editor->m_objectLayer->convertToNodeSpace(world);
        origin = {local.x, local.y};

        return true;
    }

    bool buildGlyphShapes(
        TTFFontParser::FontData& font,
        std::string const& sourceText,
        TextStudioPoint origin
    ) {
        g_glyphs.clear();

        auto codepoints = decodeUTF8(sourceText);

        if (codepoints.empty() || font.meta_data.unitsPerEm == 0) return false;

        std::vector<std::vector<std::uint32_t>> lines(1);

        for (auto cp : codepoints) {
            if (cp == '\n') lines.emplace_back();
            else lines.back().push_back(cp);
        }

        std::vector<double> lineWidths(lines.size(), 0.0);

        for (std::size_t line = 0; line < lines.size(); ++line) {
            double cursor = 0.0;
            TTFFontParser::Glyph const* previous = nullptr;

            for (auto cp : lines[line]) {
                auto it = font.glyphs.find(cp);
                if (it == font.glyphs.end()) it = font.glyphs.find('?');
                if (it == font.glyphs.end()) continue;

                auto const& glyph = it->second;

                if (previous && font.has_kearning_table) {
                    cursor += TTFFontParser::get_kearning_offset(
                        &font,
                        static_cast<std::uint32_t>(previous->glyph_index),
                        static_cast<std::uint32_t>(glyph.glyph_index)
                    );
                }

                cursor += glyph.advance_width;
                previous = &glyph;
            }

            lineWidths[line] = cursor;
        }

        double lineHeight =
            font.meta_data.Ascender -
            font.meta_data.Descender +
            font.meta_data.LineGap;

        if (lineHeight <= 0.0) lineHeight = font.meta_data.unitsPerEm;

        double totalHeight = lineHeight * static_cast<double>(lines.size() - 1);

        for (std::size_t line = 0; line < lines.size(); ++line) {
            double cursor = -lineWidths[line] * 0.5;

            double baseline =
                totalHeight * 0.5 -
                static_cast<double>(line) * lineHeight;

            TTFFontParser::Glyph const* previous = nullptr;

            for (auto cp : lines[line]) {
                auto it = font.glyphs.find(cp);
                if (it == font.glyphs.end()) it = font.glyphs.find('?');
                if (it == font.glyphs.end()) continue;

                auto const& glyph = it->second;

                if (previous && font.has_kearning_table) {
                    cursor += TTFFontParser::get_kearning_offset(
                        &font,
                        static_cast<std::uint32_t>(previous->glyph_index),
                        static_cast<std::uint32_t>(glyph.glyph_index)
                    );
                }

                TextStudioGlyphShape shaped;

                for (auto const& path : glyph.path_list) {
                    TextStudioContour contour;

                    for (auto const& curve : path.geometry) {
                        TextStudioPoint a {
                            origin.x + (cursor + curve.p0.x) * FONT_SCALE,
                            origin.y + (baseline + curve.p0.y) * FONT_SCALE
                        };

                        TextStudioPoint b {
                            origin.x + (cursor + curve.p1.x) * FONT_SCALE,
                            origin.y + (baseline + curve.p1.y) * FONT_SCALE
                        };

                        TextStudioPoint c {
                            origin.x + (cursor + curve.c.x) * FONT_SCALE,
                            origin.y + (baseline + curve.c.y) * FONT_SCALE
                        };

                        contour.vertices.push_back(a);
                        contour.controls.push_back(
                            curve.is_curve ? c : midpoint(a, b)
                        );
                        contour.curved.push_back(curve.is_curve);
                    }

                    if (contour.vertices.size() >= 3) {
                        shaped.contours.push_back(std::move(contour));
                    }
                }

                if (!shaped.contours.empty()) {
                    g_glyphs.push_back(std::move(shaped));
                }

                cursor += glyph.advance_width;
                previous = &glyph;
            }
        }

        return !g_glyphs.empty();
    }

    void drawLine(
        CCDrawNode* node,
        TextStudioPoint const& a,
        TextStudioPoint const& b,
        ccColor4F color,
        float width = 1.5f
    ) {
        node->drawSegment(ccp(a.x, a.y), ccp(b.x, b.y), width, color);
    }

    void initializeTransformBox() {
        g_baseGlyphs = g_glyphs;

        double minX = std::numeric_limits<double>::max();
        double minY = std::numeric_limits<double>::max();
        double maxX = std::numeric_limits<double>::lowest();
        double maxY = std::numeric_limits<double>::lowest();

        for (auto const& glyph : g_baseGlyphs) {
            for (auto const& contour : glyph.contours) {
                for (auto const& p : contour.vertices) {
                    minX = std::min(minX, p.x);
                    minY = std::min(minY, p.y);
                    maxX = std::max(maxX, p.x);
                    maxY = std::max(maxY, p.y);
                }

                for (auto const& p : contour.controls) {
                    minX = std::min(minX, p.x);
                    minY = std::min(minY, p.y);
                    maxX = std::max(maxX, p.x);
                    maxY = std::max(maxY, p.y);
                }
            }
        }

        if (
            minX == std::numeric_limits<double>::max() ||
            minY == std::numeric_limits<double>::max()
        ) {
            minX = 0.0;
            minY = 0.0;
            maxX = 1.0;
            maxY = 1.0;
        }

        g_boxMinX = minX - BOX_PADDING;
        g_boxMinY = minY - BOX_PADDING;
        g_boxMaxX = std::max(maxX + BOX_PADDING, g_boxMinX + 1.0);
        g_boxMaxY = std::max(maxY + BOX_PADDING, g_boxMinY + 1.0);

        double midX = (g_boxMinX + g_boxMaxX) * 0.5;
        double midY = (g_boxMinY + g_boxMaxY) * 0.5;

        g_box = {{
            {g_boxMinX, g_boxMinY},
            {g_boxMaxX, g_boxMinY},
            {g_boxMaxX, g_boxMaxY},
            {g_boxMinX, g_boxMaxY},
            {midX, g_boxMinY},
            {g_boxMaxX, midY},
            {midX, g_boxMaxY},
            {g_boxMinX, midY}
        }};

        g_selectedCorner = -1;
    }

    TextStudioPoint transformPoint(TextStudioPoint const& point) {
        double width = std::max(1.0, g_boxMaxX - g_boxMinX);
        double height = std::max(1.0, g_boxMaxY - g_boxMinY);

        double u = std::clamp((point.x - g_boxMinX) / width, 0.0, 1.0);
        double v = std::clamp((point.y - g_boxMinY) / height, 0.0, 1.0);

        double w0 = (1.0 - u) * (1.0 - v);
        double w1 = u * (1.0 - v);
        double w2 = u * v;
        double w3 = (1.0 - u) * v;

        TextStudioPoint result {
            g_box[0].x * w0 + g_box[1].x * w1 +
                g_box[2].x * w2 + g_box[3].x * w3,
            g_box[0].y * w0 + g_box[1].y * w1 +
                g_box[2].y * w2 + g_box[3].y * w3
        };

        TextStudioPoint originalMidpoints[4] = {
            {(g_boxMinX + g_boxMaxX) * 0.5, g_boxMinY},
            {g_boxMaxX, (g_boxMinY + g_boxMaxY) * 0.5},
            {(g_boxMinX + g_boxMaxX) * 0.5, g_boxMaxY},
            {g_boxMinX, (g_boxMinY + g_boxMaxY) * 0.5}
        };

        double weights[4] = {
            2.0 * u * (1.0 - u) * (1.0 - v),
            2.0 * v * (1.0 - v) * u,
            2.0 * u * (1.0 - u) * v,
            2.0 * v * (1.0 - v) * (1.0 - u)
        };

        for (int i = 0; i < 4; ++i) {
            result.x += (g_box[i + 4].x - originalMidpoints[i].x) * weights[i];
            result.y += (g_box[i + 4].y - originalMidpoints[i].y) * weights[i];
        }

        return result;
    }

    void rebuildTransformedGlyphs() {
        g_glyphs = g_baseGlyphs;

        for (auto& glyph : g_glyphs) {
            for (auto& contour : glyph.contours) {
                for (auto& point : contour.vertices) point = transformPoint(point);
                for (auto& point : contour.controls) point = transformPoint(point);
            }
        }
    }

    TextStudioPoint getBoxCenter() {
        return {
            (g_box[0].x + g_box[1].x + g_box[2].x + g_box[3].x) * 0.25,
            (g_box[0].y + g_box[1].y + g_box[2].y + g_box[3].y) * 0.25
        };
    }

    void drawTransformBox(CCDrawNode* node) {
        if (!node) return;

        auto frameColor = ccc4f(0.25f, 0.9f, 1.f, 1.f);
        auto handleOuter = ccc4f(0.1f, 0.55f, 0.8f, 1.f);
        auto handleInner = ccc4f(1.f, 1.f, 1.f, 1.f);

        int order[8] = {0, 4, 1, 5, 2, 6, 3, 7};

        for (int i = 0; i < 8; ++i) {
            drawLine(
                node,
                g_box[order[i]],
                g_box[order[(i + 1) % 8]],
                frameColor,
                2.4f
            );
        }

        for (auto const& handle : g_box) {
            node->drawDot(ccp(handle.x, handle.y), 11.f, handleOuter);
            node->drawDot(ccp(handle.x, handle.y), 6.5f, handleInner);
        }

        auto center = getBoxCenter();
        node->drawDot(ccp(center.x, center.y), 15.f, ccc4f(0.05f, 0.35f, 0.65f, 1.f));
        node->drawDot(ccp(center.x, center.y), 9.f, ccc4f(1.f, 1.f, 1.f, 1.f));
        node->drawDot(ccp(center.x, center.y), 4.f, ccc4f(0.05f, 0.55f, 0.9f, 1.f));
    }
}

bool textStudioIsActive() {
    return g_active;
}

void textStudioUpdatePreview() {
    if (!g_preview) return;

    g_preview->clear();

    for (auto const& glyph : g_glyphs) {
        auto triangles = triangulateGlyph(glyph);

        for (auto const& triangle : triangles) {
            CCPoint points[3] = {
                ccp(triangle.points[0].x, triangle.points[0].y),
                ccp(triangle.points[1].x, triangle.points[1].y),
                ccp(triangle.points[2].x, triangle.points[2].y)
            };

            g_preview->drawPolygon(
                points,
                3,
                ccc4f(0.15f, 0.65f, 1.f, 0.28f),
                0.f,
                ccc4f(0.15f, 0.85f, 1.f, 0.f)
            );
        }

        for (auto const& contour : glyph.contours) {
            auto outline = sampleContour(contour);

            for (std::size_t i = 0; i < outline.size(); ++i) {
                drawLine(
                    g_preview,
                    outline[i],
                    outline[(i + 1) % outline.size()],
                    ccc4f(0.15f, 0.85f, 1.f, 1.f),
                    1.7f
                );
            }
        }
    }

    drawTransformBox(g_preview);
}

bool textStudioCreatePreview() {
    auto paths = text_studio::getFontPaths();
    int selected = text_studio::getSelectedFont();

    auto text = Mod::get()->getSavedValue<std::string>(
        "text-studio-text",
        ""
    );

    if (
        paths.empty() ||
        selected < 0 ||
        selected >= static_cast<int>(paths.size()) ||
        text.empty()
    ) {
        return false;
    }

    auto bytesResult = utils::file::readBinary(
        asp::fs::Path{paths[selected]}
    );

    if (!bytesResult) return false;

    auto bytes = std::move(bytesResult).unwrap();
    if (bytes.empty()) return false;

    TTFFontParser::FontData font;

    if (
        TTFFontParser::parse_data(
            reinterpret_cast<char const*>(bytes.data()),
            &font
        ) != 0
    ) {
        return false;
    }

    TextStudioPoint origin;
    if (!getEditorOrigin(origin)) return false;
    if (!buildGlyphShapes(font, text, origin)) return false;

    initializeTransformBox();

    auto editor = LevelEditorLayer::get();
    if (!editor || !editor->m_objectLayer) return false;

    if (g_preview) {
        g_preview->removeFromParentAndCleanup(true);
        g_preview = nullptr;
    }

    g_preview = CCDrawNode::create();
    if (!g_preview) return false;

    editor->m_objectLayer->addChild(g_preview, 1000002);

    g_active = true;
    g_selectedCorner = -1;

    textStudioUpdatePreview();
    return true;
}

void textStudioApply() {
    if (!g_active) return;

    auto editor = LevelEditorLayer::get();
    if (!editor || !editor->m_objectLayer) return;

    auto objects = CCArray::create();
    if (!objects) return;

    int colorID = 0;
    auto ui = EditorUI::get();

    if (ui && ui->m_selectedObject && ui->m_selectedObject->m_baseColor) {
        colorID = ui->m_selectedObject->m_baseColor->m_colorID;
    }

    for (auto const& glyph : g_glyphs) {
        auto triangles = triangulateGlyph(glyph);

        for (auto const& triangle : triangles) {
            auto const& p1 = triangle.points[0];
            auto const& p2 = triangle.points[1];
            auto const& p3 = triangle.points[2];

            double ix = (p1.x - p3.x) / 30.0;
            double iy = (p1.y - p3.y) / 30.0;

            double jx = (p2.x - p1.x) / 30.0;
            double jy = (p2.y - p1.y) / 30.0;

            double sx = std::sqrt(ix * ix + iy * iy);
            double sy = std::sqrt(jx * jx + jy * jy);

            if (sx < 0.001 || sy < 0.001) continue;

            auto position = ccp(
                static_cast<float>((p2.x + p3.x) * 0.5),
                static_cast<float>((p2.y + p3.y) * 0.5)
            );

            auto object = editor->createObject(693, position, false);
            if (!object) continue;

            object->setRotationX(
                static_cast<float>(std::atan2(jx, jy) * 180.0 / PI)
            );

            object->setRotationY(
                static_cast<float>(std::atan2(-iy, ix) * 180.0 / PI)
            );

            object->updateCustomScaleX(static_cast<float>(sx));
            object->updateCustomScaleY(static_cast<float>(sy));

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
        }
    }

    if (objects->count() > 0) {
        if (ui) {
            ui->deselectAll();
            ui->selectObjects(objects, false);
            ui->onGroupSticky(nullptr);
            ui->deselectAll();
        }

        if (editor->m_undoObjects) {
            editor->m_undoObjects->addObject(
                UndoObject::createWithArray(objects, UndoCommand::Paste)
            );
        }
    }

    textStudioCancel();
}

void textStudioCancel() {
    g_active = false;
    g_selectedCorner = -1;
    g_glyphs.clear();
    g_baseGlyphs.clear();

    if (g_preview) {
        g_preview->removeFromParentAndCleanup(true);
        g_preview = nullptr;
    }
}

bool textStudioBeginEdit(TextStudioPoint point) {
    if (!g_active) return false;

    auto center = getBoxCenter();
    double centerRadius = BOX_HANDLE_RADIUS * BOX_HANDLE_RADIUS * 1.8;

    if (distanceSquared(point, center) <= centerRadius) {
        g_selectedCorner = 8;
        g_lastEditPoint = point;
        return true;
    }

    double best = BOX_HANDLE_RADIUS * BOX_HANDLE_RADIUS;
    int bestHandle = -1;

    for (int i = 0; i < 8; ++i) {
        double d = distanceSquared(point, g_box[i]);

        if (d < best) {
            best = d;
            bestHandle = i;
        }
    }

    if (bestHandle < 0) return false;

    g_selectedCorner = bestHandle;
    g_lastEditPoint = point;
    return true;
}

void textStudioMoveEdit(TextStudioPoint point) {
    if (!g_active || g_selectedCorner < 0 || g_selectedCorner > 8) {
        return;
    }

    if (g_selectedCorner == 8) {
        double dx = point.x - g_lastEditPoint.x;
        double dy = point.y - g_lastEditPoint.y;

        for (auto& handle : g_box) {
            handle.x += dx;
            handle.y += dy;
        }

        g_lastEditPoint = point;
    }
    else {
        g_box[static_cast<std::size_t>(g_selectedCorner)] = point;
    }

    rebuildTransformedGlyphs();
    textStudioUpdatePreview();
}

void textStudioEndEdit() {
    g_selectedCorner = -1;
}

std::vector<TextStudioGlyphShape> const& textStudioGetGlyphs() {
    return g_glyphs;
}

#include "TextStudioOutlineAdapter.hpp"

#include "TextStudioShape.hpp"
#include "ShapeOutlineGenerator.hpp"

#include <algorithm>
#include <vector>

namespace {

constexpr int CURVE_STEPS = 8;

std::vector<std::vector<ShapePoint>> g_preparedContours;

TextStudioPoint sampleBezier(
    TextStudioPoint const& a,
    TextStudioPoint const& control,
    TextStudioPoint const& b,
    double t
) {
    double u = 1.0 - t;

    return {
        u * u * a.x +
            2.0 * u * t * control.x +
            t * t * b.x,

        u * u * a.y +
            2.0 * u * t * control.y +
            t * t * b.y
    };
}

std::vector<ShapePoint> sampleTextContour(
    TextStudioContour const& contour
) {
    std::vector<ShapePoint> result;

    size_t count = contour.vertices.size();

    if (
        count < 3 ||
        contour.controls.size() != count
    ) {
        return result;
    }

    result.reserve(count * CURVE_STEPS);

    for (size_t i = 0; i < count; i++) {
        auto const& a = contour.vertices[i];
        auto const& b = contour.vertices[(i + 1) % count];
        auto const& control = contour.controls[i];

        bool curved =
            i < contour.curved.size() &&
            contour.curved[i];

        for (int step = 0; step < CURVE_STEPS; step++) {
            double t =
                static_cast<double>(step) / CURVE_STEPS;

            TextStudioPoint point;

            if (curved) {
                point = sampleBezier(
                    a,
                    control,
                    b,
                    t
                );
            }
            else {
                point = {
                    a.x + (b.x - a.x) * t,
                    a.y + (b.y - a.y) * t
                };
            }

            result.push_back({
                point.x,
                point.y
            });
        }
    }

    return result;
}

} // namespace

void textStudioPrepareOutline() {
    g_preparedContours.clear();

    auto const& glyphs = textStudioGetGlyphs();

    for (auto const& glyph : glyphs) {
        for (auto const& contour : glyph.contours) {
            auto sampled = sampleTextContour(contour);

            if (sampled.size() >= 3) {
                g_preparedContours.push_back(
                    std::move(sampled)
                );
            }
        }
    }
}

void textStudioGeneratePreparedOutline() {
    if (g_preparedContours.empty()) {
        return;
    }

    shapeOutlineGenerateFromContours(
        g_preparedContours
    );

    g_preparedContours.clear();
}
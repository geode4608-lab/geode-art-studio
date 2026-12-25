#include "../ArtStudioCore.hpp"
#include "ShapeEditorUI.hpp"

#include <limits>

namespace {
    void drawFillDrawing(
        cocos2d::CCDrawNode* preview,
        ShapePolygon const& drawing,
        bool selected
    ) {
        auto const& vertices = drawing.vertices;
        if (vertices.size() < 3) return;

        auto triangles = shape_editor::triangulate(vertices);
        for (auto const& triangle : triangles) {
            CCPoint points[3] = {
                ccp(triangle.points[0].x, triangle.points[0].y),
                ccp(triangle.points[1].x, triangle.points[1].y),
                ccp(triangle.points[2].x, triangle.points[2].y)
            };

            preview->drawPolygon(
                points,
                3,
                selected
                    ? ccc4f(0.15f, 0.65f, 1.f, 0.30f)
                    : ccc4f(0.10f, 0.45f, 0.75f, 0.12f),
                selected ? 1.5f : 0.8f,
                selected
                    ? ccc4f(0.15f, 0.85f, 1.f, 1.f)
                    : ccc4f(0.10f, 0.55f, 0.85f, 0.45f)
            );
        }

        for (std::size_t i = 0; i < vertices.size(); ++i) {
            auto const& a = vertices[i];
            auto const& b = vertices[(i + 1) % vertices.size()];

            preview->drawSegment(
                ccp(a.x, a.y),
                ccp(b.x, b.y),
                selected ? 2.f : 1.f,
                selected
                    ? ccc4f(0.15f, 0.85f, 1.f, 1.f)
                    : ccc4f(0.10f, 0.55f, 0.85f, 0.5f)
            );

            if (selected) {
                preview->drawDot(
                    ccp(a.x, a.y),
                    5.f,
                    ccc4f(1.f, 1.f, 1.f, 1.f)
                );
            }
            else {
                preview->drawDot(
                    ccp(a.x, a.y),
                    2.5f,
                    ccc4f(0.65f, 0.85f, 1.f, 0.55f)
                );
            }
        }

        if (selected && g_shapeEditorEditing) {
            for (std::size_t i = 0; i < drawing.edgeControls.size(); ++i) {
                std::size_t next = (i + 1) % vertices.size();
                auto const& control = drawing.edgeControls[i];
                auto const& start = vertices[i];
                auto const& end = vertices[next];

                preview->drawSegment(
                    ccp(start.x, start.y),
                    ccp(control.x, control.y),
                    1.f,
                    ccc4f(1.f, 0.75f, 0.15f, 0.8f)
                );

                preview->drawSegment(
                    ccp(control.x, control.y),
                    ccp(end.x, end.y),
                    1.f,
                    ccc4f(1.f, 0.75f, 0.15f, 0.8f)
                );

                preview->drawDot(
                    ccp(control.x, control.y),
                    4.f,
                    ccc4f(1.f, 0.65f, 0.1f, 1.f)
                );
            }
        }
    }
}

void updateShapeEditorPreview() {
    auto preview = g_shapePreviewNode;
    if (!preview) return;

    preview->clear();

    auto const& fillDrawings = shapeEditorGetFillDrawings();
    std::size_t activeFill = shapeEditorGetActiveFillDrawingIndex();

    for (std::size_t i = 0; i < fillDrawings.size(); ++i) {
        drawFillDrawing(preview, fillDrawings[i], i == activeFill);
    }

    // Обычный Shape Editor / Lasso-контур рисуем отдельно.
    // Когда активен Fill-чертёж, g_shapePolygon уже является его копией,
    // поэтому второй раз его не отображаем.
    if (activeFill != std::numeric_limits<std::size_t>::max()) return;

    auto const& vertices = g_shapePolygon.vertices;
    if (vertices.empty()) return;

    auto outline = shapeEditorBuildOutline();

    if (g_shapePolygon.closed && outline.size() >= 3) {
        auto triangles = shape_editor::triangulate(outline);

        for (auto const& triangle : triangles) {
            CCPoint points[3] = {
                ccp(triangle.points[0].x, triangle.points[0].y),
                ccp(triangle.points[1].x, triangle.points[1].y),
                ccp(triangle.points[2].x, triangle.points[2].y)
            };

            preview->drawPolygon(
                points,
                3,
                ccc4f(0.15f, 0.65f, 1.f, 0.30f),
                1.5f,
                ccc4f(0.15f, 0.85f, 1.f, 1.f)
            );
        }
    }

    for (size_t i = 1; i < outline.size(); i++) {
        preview->drawSegment(
            ccp(outline[i - 1].x, outline[i - 1].y),
            ccp(outline[i].x, outline[i].y),
            2.f,
            ccc4f(0.15f, 0.85f, 1.f, 1.f)
        );
    }

    for (auto const& point : vertices) {
        preview->drawDot(
            ccp(point.x, point.y),
            5.f,
            ccc4f(1.f, 1.f, 1.f, 1.f)
        );
    }

    if (g_shapeEditorEditing && g_shapePolygon.closed) {
        for (size_t i = 0; i < g_shapePolygon.edgeControls.size(); i++) {
            size_t next = (i + 1) % vertices.size();

            auto const& control = g_shapePolygon.edgeControls[i];
            auto const& start = vertices[i];
            auto const& end = vertices[next];

            preview->drawSegment(
                ccp(start.x, start.y),
                ccp(control.x, control.y),
                1.f,
                ccc4f(1.f, 0.75f, 0.15f, 0.8f)
            );

            preview->drawSegment(
                ccp(control.x, control.y),
                ccp(end.x, end.y),
                1.f,
                ccc4f(1.f, 0.75f, 0.15f, 0.8f)
            );

            preview->drawDot(
                ccp(control.x, control.y),
                4.f,
                ccc4f(1.f, 0.65f, 0.1f, 1.f)
            );
        }
    }
}
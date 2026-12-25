#include "ShapeEditorCore.hpp"
#include "ShapeOutlineGenerator.hpp"

#include <cmath>
#include <vector>

using namespace geode::prelude;

bool shapeEditorGenerateTriangles() {
    if (!g_shapePolygon.closed) {
        return false;
    }

    auto editor = LevelEditorLayer::get();

    if (!editor || !editor->m_objectLayer) {
        return false;
    }

    auto triangles = shape_editor::triangulate(
        shapeEditorBuildOutline()
    );

    if (triangles.empty()) {
        return false;
    }

    auto objects = cocos2d::CCArray::create();

    if (!objects) {
        return false;
    }

    constexpr double OBJECT_SCALE = 30.0;
    constexpr double PI = 3.14159265358979323846;

    int colorID = 0;

    auto ui = EditorUI::get();

    if (ui && ui->m_selectedObject) {
        if (ui->m_selectedObject->m_baseColor) {
            colorID =
                ui->m_selectedObject->m_baseColor->m_colorID;
        }
    }

    for (auto const& triangle : triangles) {
        auto const& p1 = triangle.points[0];
        auto const& p2 = triangle.points[1];
        auto const& p3 = triangle.points[2];

        double ix = (p1.x - p3.x) / OBJECT_SCALE;
        double iy = (p1.y - p3.y) / OBJECT_SCALE;

        double jx = (p2.x - p1.x) / OBJECT_SCALE;
        double jy = (p2.y - p1.y) / OBJECT_SCALE;

        double scaleX = std::sqrt(ix * ix + iy * iy);
        double scaleY = std::sqrt(jx * jx + jy * jy);

        if (scaleX < 0.001 || scaleY < 0.001) {
            continue;
        }

        double rotationY = std::atan2(-iy, ix);
        double rotationX = std::atan2(jx, jy);

        cocos2d::CCPoint position(
            static_cast<float>((p2.x + p3.x) * 0.5),
            static_cast<float>((p2.y + p3.y) * 0.5)
        );

        auto object = editor->createObject(
            693,
            position,
            false
        );

        if (!object) {
            continue;
        }

        object->setRotationX(
            static_cast<float>(
                rotationX * 180.0 / PI
            )
        );

        object->setRotationY(
            static_cast<float>(
                rotationY * 180.0 / PI
            )
        );

        object->updateCustomScaleX(
            static_cast<float>(scaleX)
        );

        object->updateCustomScaleY(
            static_cast<float>(scaleY)
        );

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

    if (objects->count() == 0) {
        return false;
    }

    // Сначала создаём и связываем заливку.
    if (ui) {
        ui->deselectAll();
        ui->selectObjects(objects, false);
        ui->onGroupSticky(nullptr);
        ui->deselectAll();
    }

    if (editor->m_undoObjects) {
        editor->m_undoObjects->addObject(
            UndoObject::createWithArray(
                objects,
                UndoCommand::Paste
            )
        );
    }

    // Затем создаём обводку.
    // Она получает отдельную Link-группу.
    if (!shapeOutlineGenerateFromTriangles(triangles)) {
        log::warn(
            "Polygon was generated, but its outline could not be created"
        );
    }

    return true;
}
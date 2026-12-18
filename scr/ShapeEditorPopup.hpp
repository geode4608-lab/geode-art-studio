
#pragma once

#include "ArtStudioCore.hpp"
#include "ShapeEditorCore.hpp"
#include "ShapeBrushPopup.hpp"
#include "ShapePresets.hpp"
#include "LassoTool.hpp"

class ShapeEditorPopup : public geode::Popup {
protected:
    CCLabelBMFont* m_status = nullptr;

    void addButton(
        const char* text,
        float x,
        float y,
        std::function<void()> callback
    ) {
        auto menu = CCMenu::create();
        menu->setPosition({x, y});

        auto sprite = ButtonSprite::create(
            text,
            80,
            0,
            0.35f,
            false,
            "bigFont.fnt",
            "GJ_button_01.png",
            0.f
        );

        auto button = CCMenuItemExt::createSpriteExtra(
            sprite,
            [callback](CCMenuItemSpriteExtra*) {
                callback();
            }
        );

        menu->addChild(button);
        m_mainLayer->addChild(menu);
    }

    void updateStatus() {
        if (!m_status) return;

        if (shape_presets::isActive()) {
            if (shape_presets::hasShape()) {
                m_status->setString("PRESET READY - EDIT OR APPLY");
            }
            else {
                m_status->setString("DRAWING PRESET");
            }
        }
        else if (g_shapeEditorActive) {
            m_status->setString(
                fmt::format(
                    "DRAWING: {} POINTS",
                    g_shapePolygon.vertices.size()
                ).c_str()
            );
        }
        else if (g_shapeEditorEditing) {
            m_status->setString("EDITING SHAPE");
        }
        else if (g_shapePolygon.closed) {
            m_status->setString("SHAPE CLOSED");
        }
        else {
            m_status->setString(
                fmt::format(
                    "POINTS: {}",
                    g_shapePolygon.vertices.size()
                ).c_str()
            );
        }
    }

    bool init() {
        if (!Popup::init(300.f, 285.f)) {
            return false;
        }

        setTitle("SHAPE EDITOR");

        addButton("START", 80.f, 215.f, [this]() {
            shape_presets::setActive(false);

            if (g_shapePolygon.closed) {
                shapeEditorReset();
            }

            g_shapeEditorEditing = false;
            g_shapeEditorActive = true;

            updateStatus();
            this->onClose(nullptr);
        });

        addButton("UNDO", 220.f, 215.f, [this]() {
            shapeEditorUndo();
            updateStatus();
        });

        addButton("FINISH", 80.f, 165.f, [this]() {
            if (!shapeEditorFinish()) {
                m_status->setString("INVALID POLYGON");
                return;
            }

            updateStatus();
            this->onClose(nullptr);
        });

        addButton("CLEAR", 220.f, 165.f, [this]() {
            shape_presets::setActive(false);
            shape_presets::cancel();

            g_shapeEditorActive = false;
            g_shapeEditorEditing = false;

            shapeEditorReset();
            updateStatus();
        });

        addButton("TRIANGLES", 80.f, 115.f, [this]() {
            if (!shapeEditorGenerateTriangles()) {
                m_status->setString("GENERATION FAILED");
                return;
            }

            m_status->setString("GENERATED!");
        });

        addButton("SHAPE BRUSH", 220.f, 115.f, [this]() {
            auto popup = ShapeBrushPopup::create();

            if (popup) {
                popup->show();
            }
        });

        // Переключение между пресетами.
        addButton("NEXT PRESET", 50.f, 65.f, [this]() {
            using Preset = shape_presets::Preset;

            auto current = shape_presets::getPreset();

            int next = (
                static_cast<int>(current) + 1
            ) % 7;

            shape_presets::setPreset(
                static_cast<Preset>(next)
            );

            updateStatus();
        });

        // Включение инструмента рисования пресета.
        addButton("DRAW PRESET", 150.f, 65.f, [this]() {
            g_brushActive = false;
            clearGlobalBrushPreview();
            updateBrushButtonVisual();

            lasso_tool::setActive(false);

            g_shapeEditorActive = false;
            g_shapeEditorEditing = false;

            shape_presets::setActive(true);

            updateStatus();
            this->onClose(nullptr);
        });

        // Передача готовой фигуры в Shape Editor.
        addButton("APPLY", 250.f, 65.f, [this]() {
            if (!shape_presets::applyToShapeEditor()) {
                m_status->setString("INVALID PRESET");
                return;
            }

            updateStatus();
            this->onClose(nullptr);
        });

        m_status = CCLabelBMFont::create(
            "READY",
            "bigFont.fnt"
        );

        m_status->setScale(0.30f);
        m_status->setPosition({150.f, 25.f});

        m_mainLayer->addChild(m_status);

        updateStatus();

        return true;
    }

public:
    static ShapeEditorPopup* create() {
        auto ret = new ShapeEditorPopup();

        if (ret->init()) {
            ret->autorelease();
            return ret;
        }

        delete ret;
        return nullptr;
    }
};

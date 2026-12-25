
#pragma once

#include "ArtStudioCore.hpp"
#include "ShapeEditorCore.hpp"
#include "ShapeBrushPopup.hpp"
#include "ShapeOutlinePopup.hpp"
#include "ShapeOutlineGenerator.hpp"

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

        if (g_shapeEditorActive) {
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
        if (!Popup::init(300.f, 320.f)) {
            return false;
        }

        setTitle("SHAPE EDITOR");

        addButton("START", 80.f, 250.f, [this]() {
            if (g_shapePolygon.closed) {
                shapeEditorReset();
            }

            g_shapeEditorEditing = false;
            g_shapeEditorActive = true;

            updateStatus();
            this->onClose(nullptr);
        });

        addButton("UNDO", 220.f, 250.f, [this]() {
            shapeEditorUndo();
            updateStatus();
        });

        addButton("FINISH", 80.f, 200.f, [this]() {
            if (!shapeEditorFinish()) {
                m_status->setString("INVALID POLYGON");
                return;
            }

            updateStatus();
            this->onClose(nullptr);
        });

        addButton("CLEAR", 220.f, 200.f, [this]() {
            g_shapeEditorActive = false;
            g_shapeEditorEditing = false;

            shapeEditorReset();
            updateStatus();
        });

        addButton("TRIANGLES", 80.f, 150.f, [this]() {
            if (!shapeEditorGenerateTriangles()) {
                m_status->setString("GENERATION FAILED");
                return;
            }

            m_status->setString("GENERATED!");
        });

        addButton("SHAPE BRUSH", 220.f, 150.f, [this]() {
            auto popup = ShapeBrushPopup::create();

            if (popup) {
                popup->show();
            }
        });

        addButton("OUTLINE SETUP", 80.f, 90.f, [this]() {
            auto popup = ShapeOutlinePopup::create();

            if (popup) {
                popup->show();
            }
        });

        addButton("MAKE OUTLINE", 220.f, 90.f, [this]() {
            if (!g_shapePolygon.closed) {
                m_status->setString("FINISH SHAPE FIRST");
                return;
            }

            loadShapeOutlineSettings();
            loadShapeOutlineMode();

            if (!g_shapeOutlineSettings.enabled) {
                m_status->setString("ENABLE OUTLINE FIRST");
                return;
            }

            if (
                !shapeOutlineGenerateConfiguredFromPolygon(
                    shapeEditorBuildOutline()
                )
            ) {
                m_status->setString("OUTLINE FAILED");
                return;
            }

            m_status->setString("OUTLINE GENERATED!");
        });

        m_status = CCLabelBMFont::create(
            "READY",
            "bigFont.fnt"
        );

        m_status->setScale(0.30f);
        m_status->setPosition({150.f, 35.f});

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

#pragma once

#include "ArtStudioCore.hpp"

class LayoutBrushPopup : public geode::Popup {
protected:
    CCLabelBMFont* m_blockState = nullptr;
    CCLabelBMFont* m_slopeState = nullptr;
    CCLabelBMFont* m_status = nullptr;

    std::vector<GameObject*> getSelectedObjects() {
        std::vector<GameObject*> objects;
        auto editor = EditorUI::get();

        if (!editor) return objects;

        if (editor->m_selectedObjects &&
            editor->m_selectedObjects->count() > 0) {
            for (int i = 0; i < editor->m_selectedObjects->count(); i++) {
                auto object = static_cast<GameObject*>(
                    editor->m_selectedObjects->objectAtIndex(i)
                );

                if (object) objects.push_back(object);
            }
        }
        else if (editor->m_selectedObject) {
            objects.push_back(editor->m_selectedObject);
        }

        return objects;
    }

    void updateStates() {
        if (m_blockState) {
            m_blockState->setString(
                g_layoutBlockTemplate.empty() ? "NOT SET" : "SET"
            );
        }

        if (m_slopeState) {
            m_slopeState->setString(
                g_layoutSlopeTemplate.empty() ? "NOT SET" : "SET"
            );
        }
    }

    void captureTemplate(bool slope) {
        auto editor = EditorUI::get();

        if (!editor || !editor->m_editorLayer) {
            m_status->setString("EDITOR NOT READY");
            return;
        }

        auto objects = getSelectedObjects();

        if (objects.empty()) {
            m_status->setString("SELECT ONE OBJECT FIRST");
            return;
        }

        auto object = objects.front();

        auto data = object->getSaveString(editor->m_editorLayer);

        if (data.empty()) {
            m_status->setString("COULD NOT READ OBJECT");
            return;
        }

        data = normalizeBrushObject(data);

        auto rect = object->getObjectRect();

        float offsetX =
            rect.origin.x +
            rect.size.width * 0.5f -
            object->getPositionX();

        float offsetY =
            rect.origin.y +
            rect.size.height * 0.5f -
            object->getPositionY();

        if (slope) {
            g_layoutSlopeTemplate = data;
            g_layoutSlopeBaseRotation = object->getRotation();

            g_layoutSlopeOffsetX = offsetX;
            g_layoutSlopeOffsetY = offsetY;

            Mod::get()->setSavedValue<std::string>(
                "layout-brush-slope-template",
                g_layoutSlopeTemplate
            );

            Mod::get()->setSavedValue<float>(
                "layout-brush-slope-rotation",
                g_layoutSlopeBaseRotation
            );

            Mod::get()->setSavedValue<float>(
                "layout-brush-slope-offset-x",
                g_layoutSlopeOffsetX
            );

            Mod::get()->setSavedValue<float>(
                "layout-brush-slope-offset-y",
                g_layoutSlopeOffsetY
            );

            m_status->setString("SLOPE TEMPLATE SAVED");
        }
        else {
            g_layoutBlockTemplate = data;

            g_layoutBlockOffsetX = offsetX;
            g_layoutBlockOffsetY = offsetY;

            Mod::get()->setSavedValue<std::string>(
                "layout-brush-block-template",
                g_layoutBlockTemplate
            );

            Mod::get()->setSavedValue<float>(
                "layout-brush-block-offset-x",
                g_layoutBlockOffsetX
            );

            Mod::get()->setSavedValue<float>(
                "layout-brush-block-offset-y",
                g_layoutBlockOffsetY
            );

            m_status->setString("BLOCK TEMPLATE SAVED");
        }

        updateStates();
    }

    void addButton(
        const char* text,
        float x,
        float y,
        std::function<void()> callback
    ) {
        auto menu = CCMenu::create();
        menu->setPosition({x, y});

        auto sprite = ButtonSprite::create(
            text, 92, 0, 0.38f, false,
            "bigFont.fnt", "GJ_button_01.png", 0.f
        );

        auto item = CCMenuItemExt::createSpriteExtra(
            sprite,
            [callback](CCMenuItemSpriteExtra*) {
                callback();
            }
        );

        menu->addChild(item);
        m_mainLayer->addChild(menu);
    }

    bool init() {
        if (!Popup::init(340.f, 220.f)) return false;

        setTitle("LAYOUT BRUSH SETTINGS");

        loadLayoutBrushTemplates();

        auto blockLabel = CCLabelBMFont::create(
            "BLOCK TEMPLATE",
            "bigFont.fnt"
        );

        blockLabel->setScale(0.32f);
        blockLabel->setPosition({105.f, 160.f});
        m_mainLayer->addChild(blockLabel);

        m_blockState = CCLabelBMFont::create(
            "",
            "bigFont.fnt"
        );

        m_blockState->setScale(0.27f);
        m_blockState->setPosition({255.f, 160.f});
        m_mainLayer->addChild(m_blockState);

        addButton("SET BLOCK", 170.f, 130.f, [this]() {
            captureTemplate(false);
        });

        auto slopeLabel = CCLabelBMFont::create(
            "SLOPE TEMPLATE",
            "bigFont.fnt"
        );

        slopeLabel->setScale(0.32f);
        slopeLabel->setPosition({105.f, 88.f});
        m_mainLayer->addChild(slopeLabel);

        m_slopeState = CCLabelBMFont::create(
            "",
            "bigFont.fnt"
        );

        m_slopeState->setScale(0.27f);
        m_slopeState->setPosition({255.f, 88.f});
        m_mainLayer->addChild(m_slopeState);

        addButton("SET SLOPE", 170.f, 58.f, [this]() {
            captureTemplate(true);
        });

        m_status = CCLabelBMFont::create(
            "SELECT OBJECTS IN EDITOR",
            "bigFont.fnt"
        );

        m_status->setScale(0.23f);
        m_status->setPosition({170.f, 25.f});
        m_mainLayer->addChild(m_status);

        updateStates();

        return true;
    }

public:
    static LayoutBrushPopup* create() {
        auto ret = new LayoutBrushPopup();

        if (ret->init()) {
            ret->autorelease();
            return ret;
        }

        delete ret;
        return nullptr;
    }
};
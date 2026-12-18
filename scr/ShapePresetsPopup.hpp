#pragma once

#include "ArtStudioCore.hpp"
#include "ShapePresets.hpp"
#include "ShapeEditorCore.hpp"
#include "LassoTool.hpp"

class ShapePresetsPopup : public geode::Popup {
protected:
    CCLabelBMFont* m_status = nullptr;

    void addButton(
        const char* text,
        float x,
        float y,
        std::function<void()> callback,
        float scale = 0.32f
    ) {
        auto menu = CCMenu::create();
        menu->setPosition({x, y});

        auto sprite = ButtonSprite::create(
            text,
            78,
            0,
            scale,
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

    void addPresetTile(
        shape_presets::Preset preset,
        const char* name,
        float x,
        float y
    ) {
        auto preview = CCDrawNode::create();

        if (preview) {
            preview->setPosition({0.f, 0.f});

            shape_presets::drawThumbnail(
                preview,
                preset,
                ccp(x, y + 13.f),
                34.f,
                shape_presets::getPreset() == preset
            );

            m_mainLayer->addChild(preview);
        }

        addButton(name, x, y - 22.f, [this, preset]() {
            shape_presets::setPreset(preset);
            updateSelection();
        }, 0.27f);
    }

    void updateSelection() {
        if (!m_status) return;

        m_status->setString(
            fmt::format(
                "SELECTED: {}",
                shape_presets::getPresetName()
            ).c_str()
        );
    }

    bool init() {
        if (!Popup::init(360.f, 310.f)) {
            return false;
        }

        setTitle("SHAPE PRESETS");

        addPresetTile(
            shape_presets::Preset::Rectangle,
            "RECT",
            55.f,
            235.f
        );

        addPresetTile(
            shape_presets::Preset::Square,
            "SQUARE",
            140.f,
            235.f
        );

        addPresetTile(
            shape_presets::Preset::Circle,
            "CIRCLE",
            225.f,
            235.f
        );

        addPresetTile(
            shape_presets::Preset::Triangle,
            "TRIANGLE",
            310.f,
            235.f
        );

        addPresetTile(
            shape_presets::Preset::Diamond,
            "DIAMOND",
            80.f,
            145.f
        );

        addPresetTile(
            shape_presets::Preset::Hexagon,
            "HEXAGON",
            180.f,
            145.f
        );

        addPresetTile(
            shape_presets::Preset::Star,
            "STAR",
            280.f,
            145.f
        );

        m_status = CCLabelBMFont::create(
            "",
            "bigFont.fnt"
        );

        m_status->setScale(0.30f);
        m_status->setPosition({180.f, 75.f});

        m_mainLayer->addChild(m_status);

        addButton("DRAW", 180.f, 35.f, [this]() {
            // Отключаем другие инструменты.
            g_brushActive = false;
            clearGlobalBrushPreview();
            updateBrushButtonVisual();

            lasso_tool::setActive(false);

            // Старый чертёж заменяется новым.
            shapeEditorReset();

            g_shapeEditorActive = false;
            g_shapeEditorEditing = false;

            shape_presets::cancel();
            shape_presets::setActive(true);

            this->onClose(nullptr);
        }, 0.38f);

        updateSelection();

        return true;
    }

public:
    static ShapePresetsPopup* create() {
        auto ret = new ShapePresetsPopup();

        if (ret->init()) {
            ret->autorelease();
            return ret;
        }

        delete ret;
        return nullptr;
    }
};
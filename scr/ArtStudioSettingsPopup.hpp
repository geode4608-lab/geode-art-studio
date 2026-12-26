
#pragma once

#include <Geode/Geode.hpp>
#include <Geode/ui/SliderNode.hpp>
#include <algorithm>
#include <functional>

#include "ui/EditorInput.hpp"
#include "PolygonSettings.hpp"

using namespace geode::prelude;

extern bool g_brushFreePlacement;

class ArtStudioSettingsPopup : public geode::Popup {
protected:
    CCScrollView* m_scroll = nullptr;
    CCNode* m_content = nullptr;
    CCMenuItemToggler* m_freePlacementToggler = nullptr;

    void onFreePlacementToggled(CCObject*) {
        g_brushFreePlacement = !g_brushFreePlacement;

        Mod::get()->setSavedValue<bool>(
            "brush-free-placement",
            g_brushFreePlacement
        );
    }

    void addSmallButton(
        const char* text,
        float x,
        float y,
        std::function<void()> callback
    ) {
        auto menu = CCMenu::create();
        menu->setPosition({x, y});

        auto sprite = ButtonSprite::create(
            text, 24, 0, 0.24f, false,
            "bigFont.fnt", "GJ_button_01.png", 0.f
        );

        auto item = CCMenuItemExt::createSpriteExtra(
            sprite,
            [callback](CCMenuItemSpriteExtra*) {
                callback();
            }
        );

        menu->addChild(item);
        m_content->addChild(menu, 5);
    }

    void addSection(const char* title, float y) {
        auto background = CCLayerColor::create(
            {75, 35, 22, 190},
            370.f,
            25.f
        );

        background->setPosition({10.f, y - 12.f});
        m_content->addChild(background);

        auto label = CCLabelBMFont::create(
            title,
            "bigFont.fnt"
        );

        label->setAnchorPoint({0.f, 0.5f});
        label->setScale(0.34f);
        label->setPosition({22.f, y});
        label->setColor({255, 205, 65});

        m_content->addChild(label);
    }

    void addSliderRow(
        const char* title,
        float* value,
        float minimum,
        float maximum,
        float step,
        float y,
        int precision,
        std::function<void(float)> save
    ) {
        auto label = CCLabelBMFont::create(
            title,
            "bigFont.fnt"
        );

        label->setAnchorPoint({0.f, 0.5f});
        label->setScale(0.25f);
        label->setPosition({22.f, y});

        m_content->addChild(label);

        auto valueLabel = CCLabelBMFont::create(
            "",
            "bigFont.fnt"
        );

        valueLabel->setScale(0.23f);
        valueLabel->setPosition({320.f, y});

        m_content->addChild(valueLabel);

        auto update = [
            value,
            minimum,
            maximum,
            valueLabel,
            precision,
            save
        ]() {
            *value = std::clamp(
                *value,
                minimum,
                maximum
            );

            valueLabel->setString(
                fmt::format(
                    "{:.{}f}",
                    *value,
                    precision
                ).c_str()
            );

            save(*value);
        };

        auto slider = geode::SliderNode::create(
            [value, minimum, maximum, update](
                geode::SliderNode*,
                float next
            ) {
                *value = std::clamp(
                    next,
                    minimum,
                    maximum
                );

                update();
            }
        );

        if (slider) {
            slider->setMin(minimum);
            slider->setMax(maximum);
            slider->setSnapStep(step);
            slider->setContentSize({105.f, 10.f});
            slider->setPosition({220.f, y});
            slider->setTouchPriority(
                kCCMenuHandlerPriority - 1
            );

            m_content->addChild(slider, 4);
            slider->setValue(*value);
        }

        addSmallButton(
            "<",
            355.f,
            y,
            [value, minimum, step, update]() {
                *value = std::max(
                    minimum,
                    *value - step
                );

                update();
            }
        );

        addSmallButton(
            ">",
            385.f,
            y,
            [value, maximum, step, update]() {
                *value = std::min(
                    maximum,
                    *value + step
                );

                update();
            }
        );

        update();
    }

    bool init() {
        if (!Popup::init(430.f, 285.f)) {
            return false;
        }

        setTitle("ALLIUM PLUS SETTINGS");

        g_brushFreePlacement = Mod::get()->getSavedValue<bool>(
            "brush-free-placement",
            false
        );

        g_geometryBrushWidth = std::clamp(
            Mod::get()->getSavedValue<float>(
                "brush-geometry-width",
                30.f
            ),
            3.f,
            300.f
        );

        g_polygonGenerationSettings.trianglePadding =
            std::clamp(
                Mod::get()->getSavedValue<float>(
                    "polygon-triangle-padding",
                    0.f
                ),
                0.f,
                12.f
            );

        g_polygonGenerationSettings.randomAnchors =
            std::clamp(
                Mod::get()->getSavedValue<float>(
                    "polygon-random-anchors",
                    0.f
                ),
                0.f,
                100.f
            );

        g_polygonGenerationSettings.extraAnchorPoints =
            std::clamp(
                Mod::get()->getSavedValue<float>(
                    "polygon-extra-anchor-points",
                    0.f
                ),
                0.f,
                100.f
            );

        constexpr float VIEW_WIDTH = 400.f;
        constexpr float VIEW_HEIGHT = 190.f;
        constexpr float CONTENT_HEIGHT = 350.f;

        m_content = CCNode::create();

        m_content->setContentSize({
            VIEW_WIDTH,
            CONTENT_HEIGHT
        });

        m_scroll = CCScrollView::create(
            CCSizeMake(
                VIEW_WIDTH,
                VIEW_HEIGHT
            )
        );

        if (!m_scroll) {
            return false;
        }

        m_scroll->setPosition({15.f, 48.f});
        m_scroll->setDirection(
            kCCScrollViewDirectionVertical
        );

        m_scroll->setBounceable(true);
        m_scroll->setTouchEnabled(true);
        m_scroll->setContainer(m_content);

        m_mainLayer->addChild(m_scroll);

        // GEOMETRY BRUSH

        addSection(
            "GEOMETRY BRUSH",
            322.f
        );

        addSliderRow(
            "Brush Width",
            &g_geometryBrushWidth,
            3.f,
            300.f,
            1.f,
            285.f,
            0,
            [](float value) {
                Mod::get()->setSavedValue<float>(
                    "brush-geometry-width",
                    value
                );
            }
        );

        // FREE PLACEMENT

        auto freePlacementLabel = CCLabelBMFont::create(
            "Free Placement",
            "bigFont.fnt"
        );

        freePlacementLabel->setScale(0.27f);
        freePlacementLabel->setAnchorPoint({0.f, 0.5f});
        freePlacementLabel->setPosition({230.f, 255.f});
        m_content->addChild(freePlacementLabel, 5);

        auto freePlacementMenu = CCMenu::create();
        freePlacementMenu->setPosition({185.f, 255.f});
        freePlacementMenu->setTouchPriority(
            kCCMenuHandlerPriority - 1
        );

        m_freePlacementToggler =
            CCMenuItemToggler::createWithStandardSprites(0.65f);

        if (!m_freePlacementToggler) {
            return false;
        }

        m_freePlacementToggler->toggle(
            g_brushFreePlacement
        );

        m_freePlacementToggler->setTarget(
            this,
            menu_selector(
                ArtStudioSettingsPopup::onFreePlacementToggled
            )
        );

        freePlacementMenu->addChild(
            m_freePlacementToggler
        );

        m_content->addChild(
            freePlacementMenu,
            6
        );

        // POLYGON GENERATION

        addSection(
            "POLYGON GENERATION",
            235.f
        );

        addSliderRow(
            "Triangle Padding",
            &g_polygonGenerationSettings.trianglePadding,
            0.f,
            12.f,
            0.25f,
            195.f,
            2,
            [](float value) {
                Mod::get()->setSavedValue<float>(
                    "polygon-triangle-padding",
                    value
                );
            }
        );

        addSliderRow(
            "Random Anchors",
            &g_polygonGenerationSettings.randomAnchors,
            0.f,
            100.f,
            1.f,
            145.f,
            0,
            [](float value) {
                Mod::get()->setSavedValue<float>(
                    "polygon-random-anchors",
                    value
                );
            }
        );

        addSliderRow(
            "Extra Anchor Points",
            &g_polygonGenerationSettings.extraAnchorPoints,
            0.f,
            100.f,
            1.f,
            95.f,
            0,
            [](float value) {
                Mod::get()->setSavedValue<float>(
                    "polygon-extra-anchor-points",
                    value
                );
            }
        );

        auto hint = CCLabelBMFont::create(
            "MORE ANCHORS = MORE TRIANGLES",
            "bigFont.fnt"
        );

        hint->setScale(0.20f);
        hint->setPosition({200.f, 55.f});

        m_content->addChild(hint);

        m_scroll->setContentOffset(
            ccp(
                0.f,
                VIEW_HEIGHT - CONTENT_HEIGHT
            )
        );

        return true;
    }

public:
    static ArtStudioSettingsPopup* create() {
        auto ret = new ArtStudioSettingsPopup();

        if (ret->init()) {
            ret->autorelease();
            return ret;
        }

        delete ret;
        return nullptr;
    }
};

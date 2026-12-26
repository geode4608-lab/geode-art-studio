
#pragma once

#include "ArtStudioCore.hpp"
#include "ShapeOutlineGenerator.hpp"

#include <algorithm>
#include <string>
#include <vector>

class ShapeOutlinePopup : public geode::Popup {
protected:
    CCLabelBMFont* m_toggleLabel = nullptr;
    CCLabelBMFont* m_typeLabel = nullptr;
    CCLabelBMFont* m_pathLabel = nullptr;
    CCLabelBMFont* m_setLabel = nullptr;
    CCLabelBMFont* m_sizeLabel = nullptr;
    CCLabelBMFont* m_spacingLabel = nullptr;
    CCLabelBMFont* m_offsetLabel = nullptr;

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
            75,
            0,
            0.30f,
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

    std::vector<std::string> getSetNames() {
        return Mod::get()->getSavedValue<std::vector<std::string>>(
            "brush-set-names",
            {}
        );
    }

    void updateLabels() {
        if (m_toggleLabel) {
            m_toggleLabel->setString(
                g_shapeOutlineSettings.enabled
                    ? "OUTLINE: ON"
                    : "OUTLINE: OFF"
            );
        }

        if (m_typeLabel) {
            m_typeLabel->setString(
                g_shapeOutlineSettings.polygonMode
                    ? "TYPE: POLYGON"
                    : "TYPE: BRUSH SET"
            );
        }

        if (m_pathLabel) {
            m_pathLabel->setString(
                g_shapeOutlineSettings.followPolygonContours
                    ? "PATH: POLYGON CONTOURS"
                    : "PATH: SHAPE CONTOUR"
            );
        }

        auto names = getSetNames();

        if (m_setLabel) {
            int index = g_shapeOutlineSettings.brushSet;

            if (
                index < 0 ||
                index >= static_cast<int>(names.size())
            ) {
                m_setLabel->setString("NO BRUSH SET");
            }
            else {
                m_setLabel->setString(
                    fmt::format(
                        "{} / {}: {}",
                        index + 1,
                        names.size(),
                        names[index]
                    ).c_str()
                );
            }
        }

        if (m_sizeLabel) {
            m_sizeLabel->setString(
                g_shapeOutlineSettings.polygonMode
                    ? fmt::format(
                        "WIDTH: {:.2f}",
                        g_shapeOutlineSettings.scale * 30.f
                    ).c_str()
                    : fmt::format(
                        "SIZE: {:.2f}",
                        g_shapeOutlineSettings.scale
                    ).c_str()
            );
        }

        if (m_spacingLabel) {
            m_spacingLabel->setString(
                fmt::format(
                    "GAP: {:.0f}",
                    g_shapeOutlineSettings.spacing
                ).c_str()
            );
        }

        if (m_offsetLabel) {
            m_offsetLabel->setString(
                fmt::format(
                    "OFFSET: {:.0f}",
                    g_shapeOutlineSettings.offset
                ).c_str()
            );
        }

        saveShapeOutlineSettings();
        saveShapeOutlineMode();
    }

    void changeSet(int direction) {
        auto names = getSetNames();

        if (names.empty()) {
            g_shapeOutlineSettings.brushSet = -1;
            updateLabels();
            return;
        }

        int current = g_shapeOutlineSettings.brushSet;

        if (
            current < 0 ||
            current >= static_cast<int>(names.size())
        ) {
            current = 0;
        }
        else {
            current = (
                current +
                direction +
                static_cast<int>(names.size())
            ) % static_cast<int>(names.size());
        }

        g_shapeOutlineSettings.brushSet = current;

        updateLabels();
    }

    bool init() {
        if (!Popup::init(330.f, 380.f)) {
            return false;
        }

        setTitle("POLYGON OUTLINE");

        loadShapeOutlineSettings();
        loadShapeOutlineMode();

        addButton("TOGGLE", 165.f, 345.f, [this]() {
            g_shapeOutlineSettings.enabled =
                !g_shapeOutlineSettings.enabled;

            updateLabels();
        });

        m_toggleLabel = CCLabelBMFont::create(
            "",
            "bigFont.fnt"
        );

        m_toggleLabel->setScale(0.28f);
        m_toggleLabel->setPosition({165.f, 325.f});
        m_mainLayer->addChild(m_toggleLabel);

        addButton("CHANGE TYPE", 165.f, 285.f, [this]() {
            g_shapeOutlineSettings.polygonMode =
                !g_shapeOutlineSettings.polygonMode;

            updateLabels();
        });

        m_typeLabel = CCLabelBMFont::create(
            "",
            "bigFont.fnt"
        );

        m_typeLabel->setScale(0.27f);
        m_typeLabel->setPosition({165.f, 265.f});
        m_mainLayer->addChild(m_typeLabel);

        addButton("OUTLINE PATH", 165.f, 225.f, [this]() {
            g_shapeOutlineSettings.followPolygonContours =
                !g_shapeOutlineSettings.followPolygonContours;

            updateLabels();
        });

        m_pathLabel = CCLabelBMFont::create(
            "",
            "bigFont.fnt"
        );

        m_pathLabel->setScale(0.25f);
        m_pathLabel->setPosition({165.f, 205.f});
        m_mainLayer->addChild(m_pathLabel);

        addButton("PREV", 65.f, 165.f, [this]() {
            changeSet(-1);
        });

        addButton("NEXT", 265.f, 165.f, [this]() {
            changeSet(1);
        });

        m_setLabel = CCLabelBMFont::create(
            "",
            "bigFont.fnt"
        );

        m_setLabel->setScale(0.24f);
        m_setLabel->setPosition({165.f, 165.f});
        m_mainLayer->addChild(m_setLabel);

        addButton("SIZE -", 75.f, 115.f, [this]() {
            g_shapeOutlineSettings.scale =
                std::max(
                    0.05f,
                    g_shapeOutlineSettings.scale - 0.1f
                );

            updateLabels();
        });

        addButton("SIZE +", 255.f, 115.f, [this]() {
            g_shapeOutlineSettings.scale =
                std::min(
                    10.f,
                    g_shapeOutlineSettings.scale + 0.1f
                );

            updateLabels();
        });

        m_sizeLabel = CCLabelBMFont::create(
            "",
            "bigFont.fnt"
        );

        m_sizeLabel->setScale(0.27f);
        m_sizeLabel->setPosition({165.f, 115.f});
        m_mainLayer->addChild(m_sizeLabel);

        addButton("GAP -", 75.f, 75.f, [this]() {
            g_shapeOutlineSettings.spacing =
                std::max(
                    4.f,
                    g_shapeOutlineSettings.spacing - 4.f
                );

            updateLabels();
        });

        addButton("GAP +", 255.f, 75.f, [this]() {
            g_shapeOutlineSettings.spacing =
                std::min(
                    200.f,
                    g_shapeOutlineSettings.spacing + 4.f
                );

            updateLabels();
        });

        m_spacingLabel = CCLabelBMFont::create(
            "",
            "bigFont.fnt"
        );

        m_spacingLabel->setScale(0.27f);
        m_spacingLabel->setPosition({165.f, 75.f});
        m_mainLayer->addChild(m_spacingLabel);

        addButton("OFFSET -", 75.f, 35.f, [this]() {
            g_shapeOutlineSettings.offset =
                std::max(
                    -200.f,
                    g_shapeOutlineSettings.offset - 2.f
                );

            updateLabels();
        });

        addButton("OFFSET +", 255.f, 35.f, [this]() {
            g_shapeOutlineSettings.offset =
                std::min(
                    200.f,
                    g_shapeOutlineSettings.offset + 2.f
                );

            updateLabels();
        });

        m_offsetLabel = CCLabelBMFont::create(
            "",
            "bigFont.fnt"
        );

        m_offsetLabel->setScale(0.27f);
        m_offsetLabel->setPosition({165.f, 35.f});
        m_mainLayer->addChild(m_offsetLabel);

        updateLabels();

        return true;
    }

public:
    static ShapeOutlinePopup* create() {
        auto ret = new ShapeOutlinePopup();

        if (ret->init()) {
            ret->autorelease();
            return ret;
        }

        delete ret;
        return nullptr;
    }
};

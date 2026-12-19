
#pragma once

#include "ShapeBrushGenerator.hpp"
#include "ArtStudioCore.hpp"

class ShapeBrushPopup : public geode::Popup {
protected:
    CCLabelBMFont* m_status = nullptr;
    CCLabelBMFont* m_setLabel = nullptr;
    CCLabelBMFont* m_modeLabel = nullptr;
    CCLabelBMFont* m_distributionLabel = nullptr;
    CCLabelBMFont* m_spacingLabel = nullptr;
    CCLabelBMFont* m_offsetLabel = nullptr;
    CCLabelBMFont* m_scaleLabel = nullptr;
    CCLabelBMFont* m_rotationLabel = nullptr;

    int getSelectedSet() const {
        if (g_shapeBrushSelectedSets.empty()) return -1;
        return g_shapeBrushSelectedSets.front();
    }

    void selectSet(int index) {
        auto names = Mod::get()->getSavedValue<std::vector<std::string>>(
            "brush-set-names", {}
        );

        g_shapeBrushSelectedSets.clear();

        if (index >= 0 && index < static_cast<int>(names.size())) {
            g_shapeBrushSelectedSets.push_back(index);
        }

        updateLabels();
    }

    void changeSet(int direction) {
        auto names = Mod::get()->getSavedValue<std::vector<std::string>>(
            "brush-set-names", {}
        );

        if (names.empty()) {
            selectSet(-1);
            return;
        }

        int current = getSelectedSet();

        if (current < 0 || current >= static_cast<int>(names.size())) {
            current = 0;
        }
        else {
            current = (current + direction + static_cast<int>(names.size()))
                % static_cast<int>(names.size());
        }

        selectSet(current);
    }

    void addButton(
        const char* text,
        float x,
        float y,
        std::function<void()> callback,
        float scale = 0.30f
    ) {
        auto menu = CCMenu::create();
        menu->setPosition({x, y});

        auto sprite = ButtonSprite::create(
            text, 75, 0, scale, false,
            "bigFont.fnt", "GJ_button_01.png", 0.f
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

    void updateLabels() {
        if (m_modeLabel) {
            const char* modeText = "MODE: INSIDE";

            switch (g_shapeBrushSettings.mode) {
                case ShapeBrushMode::Inside:
                    modeText = "MODE: INSIDE";
                    break;

                case ShapeBrushMode::Outside:
                    modeText = "MODE: OUTSIDE";
                    break;

                case ShapeBrushMode::Path:
                    modeText = "MODE: PATH";
                    break;
            }

            m_modeLabel->setString(modeText);
        }

        if (m_distributionLabel) {
            m_distributionLabel->setString(
                g_shapeBrushSettings.distribution ==
                    ShapeBrushDistribution::Random
                    ? "RANDOM"
                    : "SEQUENTIAL"
            );
        }

        if (m_spacingLabel) {
            m_spacingLabel->setString(
                fmt::format("SPACING: {:.0f}", g_shapeBrushSettings.spacing).c_str()
            );
        }

        if (m_offsetLabel) {
            m_offsetLabel->setString(
                fmt::format("OFFSET: {:.0f}", g_shapeBrushSettings.offset).c_str()
            );
        }

        if (m_scaleLabel) {
            m_scaleLabel->setString(
                fmt::format("SCALE: {:.2f}", g_shapeBrushSettings.scale).c_str()
            );
        }

        if (m_rotationLabel) {
            m_rotationLabel->setString(
                g_shapeBrushSettings.rotateToPath
                    ? "ROTATION: PATH"
                    : "ROTATION: OFF"
            );
        }

        auto names = Mod::get()->getSavedValue<std::vector<std::string>>(
            "brush-set-names", {}
        );

        int selected = getSelectedSet();

        if (m_setLabel) {
            if (names.empty()) {
                m_setLabel->setString("NO BRUSH SETS");
            }
            else if (selected < 0 || selected >= static_cast<int>(names.size())) {
                m_setLabel->setString("SELECT A SET");
            }
            else {
                m_setLabel->setString(
                    fmt::format(
                        "{} / {}: {}",
                        selected + 1,
                        names.size(),
                        names[selected]
                    ).c_str()
                );
            }
        }

        if (m_status) {
            m_status->setString(
                selected >= 0 && selected < static_cast<int>(names.size())
                    ? "ONE SET SELECTED"
                    : "NO SET SELECTED"
            );
        }
    }

    bool init() {
        if (!Popup::init(360.f, 245.f)) return false;

        setTitle("SHAPE BRUSH");

        auto names = Mod::get()->getSavedValue<std::vector<std::string>>(
            "brush-set-names", {}
        );

        if (!names.empty()) {
            int selected = getSelectedSet();

            if (selected < 0 || selected >= static_cast<int>(names.size())) {
                selectSet(0);
            }
        }
        else {
            g_shapeBrushSelectedSets.clear();
        }

        addButton("PREV", 65.f, 195.f, [this]() {
            changeSet(-1);
        }, 0.27f);

        addButton("NEXT", 295.f, 195.f, [this]() {
            changeSet(1);
        }, 0.27f);

        m_setLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_setLabel->setScale(0.31f);
        m_setLabel->setPosition({180.f, 195.f});
        m_mainLayer->addChild(m_setLabel);

        addButton("MODE", 65.f, 145.f, [this]() {
            switch (g_shapeBrushSettings.mode) {
                case ShapeBrushMode::Inside:
                    g_shapeBrushSettings.mode = ShapeBrushMode::Outside;
                    break;

                case ShapeBrushMode::Outside:
                    g_shapeBrushSettings.mode = ShapeBrushMode::Path;
                    break;

                case ShapeBrushMode::Path:
                    g_shapeBrushSettings.mode = ShapeBrushMode::Inside;
                    break;
            }

            updateLabels();
        });

        addButton("TYPE", 180.f, 145.f, [this]() {
            g_shapeBrushSettings.distribution =
                g_shapeBrushSettings.distribution ==
                    ShapeBrushDistribution::Random
                    ? ShapeBrushDistribution::Sequential
                    : ShapeBrushDistribution::Random;

            updateLabels();
        });

        addButton("ROTATE", 295.f, 145.f, [this]() {
            g_shapeBrushSettings.rotateToPath =
                !g_shapeBrushSettings.rotateToPath;

            updateLabels();
        });

        m_modeLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_modeLabel->setScale(0.24f);
        m_modeLabel->setPosition({65.f, 165.f});
        m_mainLayer->addChild(m_modeLabel);

        m_distributionLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_distributionLabel->setScale(0.24f);
        m_distributionLabel->setPosition({180.f, 165.f});
        m_mainLayer->addChild(m_distributionLabel);

        m_rotationLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_rotationLabel->setScale(0.22f);
        m_rotationLabel->setPosition({295.f, 165.f});
        m_mainLayer->addChild(m_rotationLabel);

        addButton("-", 45.f, 90.f, [this]() {
            g_shapeBrushSettings.spacing =
                std::max(8.f, g_shapeBrushSettings.spacing - 5.f);
            updateLabels();
        });

        addButton("+", 115.f, 90.f, [this]() {
            g_shapeBrushSettings.spacing += 5.f;
            updateLabels();
        });

        addButton("OFFSET -", 205.f, 90.f, [this]() {
            g_shapeBrushSettings.offset -= 5.f;
            updateLabels();
        });

        addButton("OFFSET +", 295.f, 90.f, [this]() {
            g_shapeBrushSettings.offset += 5.f;
            updateLabels();
        });

        m_spacingLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_spacingLabel->setScale(0.23f);
        m_spacingLabel->setPosition({80.f, 112.f});
        m_mainLayer->addChild(m_spacingLabel);

        m_offsetLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_offsetLabel->setScale(0.23f);
        m_offsetLabel->setPosition({260.f, 112.f});
        m_mainLayer->addChild(m_offsetLabel);

        addButton("SCALE -", 85.f, 42.f, [this]() {
            g_shapeBrushSettings.scale =
                std::max(0.05f, g_shapeBrushSettings.scale - 0.1f);
            updateLabels();
        });

        addButton("SCALE +", 185.f, 42.f, [this]() {
            g_shapeBrushSettings.scale += 0.1f;
            updateLabels();
        });

        addButton("GENERATE", 290.f, 42.f, [this]() {
            if (!shapeBrushGenerate()) {
                m_status->setString("GENERATION FAILED");
                return;
            }

            m_status->setString("GENERATED!");
        });

        m_scaleLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_scaleLabel->setScale(0.23f);
        m_scaleLabel->setPosition({135.f, 18.f});
        m_mainLayer->addChild(m_scaleLabel);

        m_status = CCLabelBMFont::create("", "bigFont.fnt");
        m_status->setScale(0.23f);
        m_status->setPosition({180.f, 225.f});
        m_mainLayer->addChild(m_status);

        updateLabels();
        return true;
    }

public:
    static ShapeBrushPopup* create() {
        auto ret = new ShapeBrushPopup();

        if (ret->init()) {
            ret->autorelease();
            return ret;
        }

        delete ret;
        return nullptr;
    }
};

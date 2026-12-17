#pragma once

#include "ShapeBrushGenerator.hpp"
#include "ArtStudioCore.hpp"

class ShapeBrushPopup : public geode::Popup {
protected:
    CCLabelBMFont* m_status = nullptr;
    CCLabelBMFont* m_modeLabel = nullptr;
    CCLabelBMFont* m_distributionLabel = nullptr;
    CCLabelBMFont* m_spacingLabel = nullptr;
    CCLabelBMFont* m_offsetLabel = nullptr;
    CCLabelBMFont* m_scaleLabel = nullptr;
    CCLabelBMFont* m_rotationLabel = nullptr;

    std::vector<CCLabelBMFont*> m_setLabels;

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
                fmt::format(
                    "SPACING: {:.0f}",
                    g_shapeBrushSettings.spacing
                ).c_str()
            );
        }

        if (m_offsetLabel) {
            m_offsetLabel->setString(
                fmt::format(
                    "OFFSET: {:.0f}",
                    g_shapeBrushSettings.offset
                ).c_str()
            );
        }

        if (m_scaleLabel) {
            m_scaleLabel->setString(
                fmt::format(
                    "SCALE: {:.2f}",
                    g_shapeBrushSettings.scale
                ).c_str()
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
            "brush-set-names",
            {}
        );

        for (size_t i = 0; i < m_setLabels.size(); i++) {
            if (!m_setLabels[i]) continue;

            bool selected = std::find(
                g_shapeBrushSelectedSets.begin(),
                g_shapeBrushSelectedSets.end(),
                static_cast<int>(i)
            ) != g_shapeBrushSelectedSets.end();

            std::string name =
                i < names.size() ? names[i] : "UNKNOWN";

            m_setLabels[i]->setString(
                fmt::format(
                    "{} {}",
                    selected ? "[X]" : "[ ]",
                    name
                ).c_str()
            );
        }

        if (m_status) {
            m_status->setString(
                fmt::format(
                    "SELECTED SETS: {}",
                    g_shapeBrushSelectedSets.size()
                ).c_str()
            );
        }
    }

    void addSetRow(size_t index, float y) {
        auto names = Mod::get()->getSavedValue<std::vector<std::string>>(
            "brush-set-names",
            {}
        );

        if (index >= names.size()) return;

        auto label = CCLabelBMFont::create("", "bigFont.fnt");
        label->setAnchorPoint({0.f, 0.5f});
        label->setScale(0.28f);
        label->setPosition({22.f, y});
        m_mainLayer->addChild(label);

        m_setLabels.push_back(label);

        auto menu = CCMenu::create();
        menu->setPosition({300.f, y});

        auto sprite = ButtonSprite::create(
            "TOGGLE", 55, 0, 0.25f, false,
            "bigFont.fnt", "GJ_button_02.png", 0.f
        );

        auto button = CCMenuItemExt::createSpriteExtra(
            sprite,
            [this, index](CCMenuItemSpriteExtra*) {
                auto it = std::find(
                    g_shapeBrushSelectedSets.begin(),
                    g_shapeBrushSelectedSets.end(),
                    static_cast<int>(index)
                );

                if (it == g_shapeBrushSelectedSets.end()) {
                    g_shapeBrushSelectedSets.push_back(
                        static_cast<int>(index)
                    );
                }
                else {
                    g_shapeBrushSelectedSets.erase(it);
                }

                updateLabels();
            }
        );

        menu->addChild(button);
        m_mainLayer->addChild(menu);
    }

    bool init() {
        if (!Popup::init(360.f, 340.f)) return false;

        setTitle("SHAPE BRUSH");

        auto names = Mod::get()->getSavedValue<std::vector<std::string>>(
            "brush-set-names",
            {}
        );

        float rowY = 280.f;

        for (size_t i = 0; i < names.size() && i < 7; i++) {
            addSetRow(i, rowY);
            rowY -= 25.f;
        }

        addButton("MODE", 75.f, 105.f, [this]() {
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

        addButton("TYPE", 180.f, 105.f, [this]() {
            g_shapeBrushSettings.distribution =
                g_shapeBrushSettings.distribution ==
                    ShapeBrushDistribution::Random
                    ? ShapeBrushDistribution::Sequential
                    : ShapeBrushDistribution::Random;
            updateLabels();
        });

        addButton("ROTATE", 285.f, 105.f, [this]() {
            g_shapeBrushSettings.rotateToPath =
                !g_shapeBrushSettings.rotateToPath;
            updateLabels();
        });

        addButton("-", 45.f, 65.f, [this]() {
            g_shapeBrushSettings.spacing =
                std::max(8.f, g_shapeBrushSettings.spacing - 5.f);
            updateLabels();
        });

        addButton("+", 115.f, 65.f, [this]() {
            g_shapeBrushSettings.spacing += 5.f;
            updateLabels();
        });

        addButton("OFFSET -", 205.f, 65.f, [this]() {
            g_shapeBrushSettings.offset -= 5.f;
            updateLabels();
        });

        addButton("OFFSET +", 295.f, 65.f, [this]() {
            g_shapeBrushSettings.offset += 5.f;
            updateLabels();
        });

        addButton("SCALE -", 85.f, 30.f, [this]() {
            g_shapeBrushSettings.scale =
                std::max(0.05f, g_shapeBrushSettings.scale - 0.1f);
            updateLabels();
        });

        addButton("SCALE +", 185.f, 30.f, [this]() {
            g_shapeBrushSettings.scale += 0.1f;
            updateLabels();
        });

        addButton("GENERATE", 290.f, 30.f, [this]() {
            if (!shapeBrushGenerate()) {
                m_status->setString("GENERATION FAILED");
                return;
            }

            m_status->setString("GENERATED!");
        });

        m_modeLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_modeLabel->setScale(0.27f);
        m_modeLabel->setPosition({75.f, 135.f});
        m_mainLayer->addChild(m_modeLabel);

        m_distributionLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_distributionLabel->setScale(0.27f);
        m_distributionLabel->setPosition({180.f, 135.f});
        m_mainLayer->addChild(m_distributionLabel);

        m_rotationLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_rotationLabel->setScale(0.25f);
        m_rotationLabel->setPosition({285.f, 135.f});
        m_mainLayer->addChild(m_rotationLabel);

        m_spacingLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_spacingLabel->setScale(0.24f);
        m_spacingLabel->setPosition({80.f, 85.f});
        m_mainLayer->addChild(m_spacingLabel);

        m_offsetLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_offsetLabel->setScale(0.24f);
        m_offsetLabel->setPosition({260.f, 85.f});
        m_mainLayer->addChild(m_offsetLabel);

        m_scaleLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_scaleLabel->setScale(0.25f);
        m_scaleLabel->setPosition({135.f, 10.f});
        m_mainLayer->addChild(m_scaleLabel);

        m_status = CCLabelBMFont::create("", "bigFont.fnt");
        m_status->setScale(0.25f);
        m_status->setPosition({180.f, 315.f});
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
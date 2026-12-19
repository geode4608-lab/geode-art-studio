
#pragma once

#include "TextStudioBrushGenerator.hpp"
#include "ArtStudioCore.hpp"

class TextStudioBrushPopup : public geode::Popup {
protected:
    CCLabelBMFont* m_status = nullptr;
    CCLabelBMFont* m_setLabel = nullptr;
    CCLabelBMFont* m_mode = nullptr;
    CCLabelBMFont* m_type = nullptr;
    CCLabelBMFont* m_spacing = nullptr;
    CCLabelBMFont* m_offset = nullptr;
    CCLabelBMFont* m_scale = nullptr;
    CCLabelBMFont* m_rotation = nullptr;

    int getSelectedSet() const {
        if (g_textStudioBrushSelectedSets.empty()) return -1;
        return g_textStudioBrushSelectedSets.front();
    }

    void selectSet(int index) {
        auto names = Mod::get()->getSavedValue<std::vector<std::string>>(
            "brush-set-names", {}
        );

        g_textStudioBrushSelectedSets.clear();

        if (index >= 0 && index < static_cast<int>(names.size())) {
            g_textStudioBrushSelectedSets.push_back(index);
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
        const char* modeText = "INSIDE";

        switch (g_textStudioBrushSettings.mode) {
            case TextStudioBrushMode::Inside:
                modeText = "INSIDE";
                break;

            case TextStudioBrushMode::Outside:
                modeText = "OUTSIDE";
                break;

            case TextStudioBrushMode::Path:
                modeText = "PATH";
                break;
        }

        if (m_mode) m_mode->setString(modeText);

        if (m_type) {
            m_type->setString(
                g_textStudioBrushSettings.distribution ==
                    TextStudioBrushDistribution::Random
                    ? "RANDOM"
                    : "SEQUENTIAL"
            );
        }

        if (m_spacing) {
            m_spacing->setString(
                fmt::format(
                    "SPACING: {:.0f}",
                    g_textStudioBrushSettings.spacing
                ).c_str()
            );
        }

        if (m_offset) {
            m_offset->setString(
                fmt::format(
                    "OFFSET: {:.0f}",
                    g_textStudioBrushSettings.offset
                ).c_str()
            );
        }

        if (m_scale) {
            m_scale->setString(
                fmt::format(
                    "SCALE: {:.2f}",
                    g_textStudioBrushSettings.scale
                ).c_str()
            );
        }

        if (m_rotation) {
            m_rotation->setString(
                g_textStudioBrushSettings.rotateToPath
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

        setTitle("TEXT STUDIO BRUSH");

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
            g_textStudioBrushSelectedSets.clear();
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
            switch (g_textStudioBrushSettings.mode) {
                case TextStudioBrushMode::Inside:
                    g_textStudioBrushSettings.mode =
                        TextStudioBrushMode::Outside;
                    break;

                case TextStudioBrushMode::Outside:
                    g_textStudioBrushSettings.mode =
                        TextStudioBrushMode::Path;
                    break;

                case TextStudioBrushMode::Path:
                    g_textStudioBrushSettings.mode =
                        TextStudioBrushMode::Inside;
                    break;
            }

            updateLabels();
        });

        addButton("TYPE", 180.f, 145.f, [this]() {
            g_textStudioBrushSettings.distribution =
                g_textStudioBrushSettings.distribution ==
                    TextStudioBrushDistribution::Random
                    ? TextStudioBrushDistribution::Sequential
                    : TextStudioBrushDistribution::Random;

            updateLabels();
        });

        addButton("ROTATE", 295.f, 145.f, [this]() {
            g_textStudioBrushSettings.rotateToPath =
                !g_textStudioBrushSettings.rotateToPath;

            updateLabels();
        });

        m_mode = CCLabelBMFont::create("", "bigFont.fnt");
        m_mode->setScale(0.24f);
        m_mode->setPosition({65.f, 165.f});
        m_mainLayer->addChild(m_mode);

        m_type = CCLabelBMFont::create("", "bigFont.fnt");
        m_type->setScale(0.24f);
        m_type->setPosition({180.f, 165.f});
        m_mainLayer->addChild(m_type);

        m_rotation = CCLabelBMFont::create("", "bigFont.fnt");
        m_rotation->setScale(0.22f);
        m_rotation->setPosition({295.f, 165.f});
        m_mainLayer->addChild(m_rotation);

        addButton("-", 45.f, 90.f, [this]() {
            g_textStudioBrushSettings.spacing =
                std::max(8.f, g_textStudioBrushSettings.spacing - 5.f);
            updateLabels();
        });

        addButton("+", 115.f, 90.f, [this]() {
            g_textStudioBrushSettings.spacing += 5.f;
            updateLabels();
        });

        addButton("OFFSET -", 205.f, 90.f, [this]() {
            g_textStudioBrushSettings.offset -= 5.f;
            updateLabels();
        });

        addButton("OFFSET +", 295.f, 90.f, [this]() {
            g_textStudioBrushSettings.offset += 5.f;
            updateLabels();
        });

        m_spacing = CCLabelBMFont::create("", "bigFont.fnt");
        m_spacing->setScale(0.23f);
        m_spacing->setPosition({80.f, 112.f});
        m_mainLayer->addChild(m_spacing);

        m_offset = CCLabelBMFont::create("", "bigFont.fnt");
        m_offset->setScale(0.23f);
        m_offset->setPosition({260.f, 112.f});
        m_mainLayer->addChild(m_offset);

        addButton("SCALE -", 85.f, 42.f, [this]() {
            g_textStudioBrushSettings.scale =
                std::max(0.05f, g_textStudioBrushSettings.scale - 0.1f);
            updateLabels();
        });

        addButton("SCALE +", 185.f, 42.f, [this]() {
            g_textStudioBrushSettings.scale += 0.1f;
            updateLabels();
        });

        m_scale = CCLabelBMFont::create("", "bigFont.fnt");
        m_scale->setScale(0.23f);
        m_scale->setPosition({135.f, 18.f});
        m_mainLayer->addChild(m_scale);

        m_status = CCLabelBMFont::create("", "bigFont.fnt");
        m_status->setScale(0.23f);
        m_status->setPosition({180.f, 225.f});
        m_mainLayer->addChild(m_status);

        updateLabels();
        return true;
    }

public:
    static TextStudioBrushPopup* create() {
        auto ret = new TextStudioBrushPopup();

        if (ret->init()) {
            ret->autorelease();
            return ret;
        }

        delete ret;
        return nullptr;
    }
};

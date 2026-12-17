#pragma once

#include "TextStudioBrushGenerator.hpp"
#include "ArtStudioCore.hpp"

class TextStudioBrushPopup : public geode::Popup {
protected:
    CCLabelBMFont* m_status = nullptr;
    CCLabelBMFont* m_mode = nullptr;
    CCLabelBMFont* m_type = nullptr;
    CCLabelBMFont* m_spacing = nullptr;
    CCLabelBMFont* m_offset = nullptr;
    CCLabelBMFont* m_scale = nullptr;
    CCLabelBMFont* m_rotation = nullptr;
    std::vector<CCLabelBMFont*> m_sets;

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

        m_mode->setString(modeText);

        m_type->setString(
            g_textStudioBrushSettings.distribution ==
                TextStudioBrushDistribution::Random
                ? "RANDOM"
                : "SEQUENTIAL"
        );

        m_spacing->setString(
            fmt::format(
                "SPACING: {:.0f}",
                g_textStudioBrushSettings.spacing
            ).c_str()
        );

        m_offset->setString(
            fmt::format(
                "OFFSET: {:.0f}",
                g_textStudioBrushSettings.offset
            ).c_str()
        );

        m_scale->setString(
            fmt::format(
                "SCALE: {:.2f}",
                g_textStudioBrushSettings.scale
            ).c_str()
        );

        m_rotation->setString(
            g_textStudioBrushSettings.rotateToPath
                ? "ROTATION: PATH"
                : "ROTATION: OFF"
        );

        auto names = Mod::get()->getSavedValue<std::vector<std::string>>(
            "brush-set-names", {}
        );

        for (size_t i = 0; i < m_sets.size(); ++i) {
            bool selected = std::find(
                g_textStudioBrushSelectedSets.begin(),
                g_textStudioBrushSelectedSets.end(),
                static_cast<int>(i)
            ) != g_textStudioBrushSelectedSets.end();

            std::string name = i < names.size()
                ? names[i] : "UNKNOWN";

            m_sets[i]->setString(
                fmt::format(
                    "{} {}",
                    selected ? "[X]" : "[ ]",
                    name
                ).c_str()
            );
        }

        m_status->setString(
            fmt::format(
                "SELECTED SETS: {}",
                g_textStudioBrushSelectedSets.size()
            ).c_str()
        );
    }

    bool init() {
        if (!Popup::init(360.f, 340.f)) return false;

        setTitle("TEXT BRUSH SETS");

        auto names = Mod::get()->getSavedValue<std::vector<std::string>>(
            "brush-set-names", {}
        );

        float y = 280.f;

        for (size_t i = 0; i < names.size() && i < 7; ++i) {
            auto label = CCLabelBMFont::create("", "bigFont.fnt");
            label->setAnchorPoint({0.f, 0.5f});
            label->setScale(0.27f);
            label->setPosition({22.f, y});
            m_mainLayer->addChild(label);
            m_sets.push_back(label);

            auto menu = CCMenu::create();
            menu->setPosition({300.f, y});

            auto sprite = ButtonSprite::create(
                "TOGGLE", 55, 0, 0.25f, false,
                "bigFont.fnt", "GJ_button_02.png", 0.f
            );

            auto button = CCMenuItemExt::createSpriteExtra(
                sprite,
                [this, i](CCMenuItemSpriteExtra*) {
                    auto it = std::find(
                        g_textStudioBrushSelectedSets.begin(),
                        g_textStudioBrushSelectedSets.end(),
                        static_cast<int>(i)
                    );

                    if (it == g_textStudioBrushSelectedSets.end()) {
                        g_textStudioBrushSelectedSets.push_back(
                            static_cast<int>(i)
                        );
                    }
                    else {
                        g_textStudioBrushSelectedSets.erase(it);
                    }

                    updateLabels();
                }
            );

            menu->addChild(button);
            m_mainLayer->addChild(menu);
            y -= 25.f;
        }

        addButton("MODE", 65.f, 105.f, [this]() {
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

        addButton("TYPE", 180.f, 105.f, [this]() {
            g_textStudioBrushSettings.distribution =
                g_textStudioBrushSettings.distribution ==
                    TextStudioBrushDistribution::Random
                ? TextStudioBrushDistribution::Sequential
                : TextStudioBrushDistribution::Random;
            updateLabels();
        });

        addButton("ROTATE", 295.f, 105.f, [this]() {
            g_textStudioBrushSettings.rotateToPath =
                !g_textStudioBrushSettings.rotateToPath;
            updateLabels();
        });

        addButton("-", 45.f, 65.f, [this]() {
            g_textStudioBrushSettings.spacing =
                std::max(8.f, g_textStudioBrushSettings.spacing - 5.f);
            updateLabels();
        });

        addButton("+", 115.f, 65.f, [this]() {
            g_textStudioBrushSettings.spacing += 5.f;
            updateLabels();
        });

        addButton("OFFSET -", 205.f, 65.f, [this]() {
            g_textStudioBrushSettings.offset -= 5.f;
            updateLabels();
        });

        addButton("OFFSET +", 295.f, 65.f, [this]() {
            g_textStudioBrushSettings.offset += 5.f;
            updateLabels();
        });

        addButton("SCALE -", 85.f, 30.f, [this]() {
            g_textStudioBrushSettings.scale =
                std::max(0.05f, g_textStudioBrushSettings.scale - 0.1f);
            updateLabels();
        });

        addButton("SCALE +", 185.f, 30.f, [this]() {
            g_textStudioBrushSettings.scale += 0.1f;
            updateLabels();
        });

        m_mode = CCLabelBMFont::create("", "bigFont.fnt");
        m_mode->setScale(0.25f);
        m_mode->setPosition({65.f, 135.f});
        m_mainLayer->addChild(m_mode);

        m_type = CCLabelBMFont::create("", "bigFont.fnt");
        m_type->setScale(0.25f);
        m_type->setPosition({180.f, 135.f});
        m_mainLayer->addChild(m_type);

        m_rotation = CCLabelBMFont::create("", "bigFont.fnt");
        m_rotation->setScale(0.23f);
        m_rotation->setPosition({295.f, 135.f});
        m_mainLayer->addChild(m_rotation);

        m_spacing = CCLabelBMFont::create("", "bigFont.fnt");
        m_spacing->setScale(0.23f);
        m_spacing->setPosition({80.f, 85.f});
        m_mainLayer->addChild(m_spacing);

        m_offset = CCLabelBMFont::create("", "bigFont.fnt");
        m_offset->setScale(0.23f);
        m_offset->setPosition({260.f, 85.f});
        m_mainLayer->addChild(m_offset);

        m_scale = CCLabelBMFont::create("", "bigFont.fnt");
        m_scale->setScale(0.24f);
        m_scale->setPosition({135.f, 10.f});
        m_mainLayer->addChild(m_scale);

        m_status = CCLabelBMFont::create("", "bigFont.fnt");
        m_status->setScale(0.24f);
        m_status->setPosition({180.f, 315.f});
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
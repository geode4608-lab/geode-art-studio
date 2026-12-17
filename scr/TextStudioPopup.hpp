#pragma once

#include "TextStudioCore.hpp"

class TextStudioPopup : public geode::Popup {
protected:
    CCLabelBMFont* m_fontLabel = nullptr;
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
            90,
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

    void updateFontInfo() {
        auto paths = text_studio::getFontPaths();
        auto names = text_studio::getFontNames();

        if (paths.empty()) {
            m_fontLabel->setString("NO FONTS IMPORTED");
            m_status->setString("IMPORT A TTF FONT");
            return;
        }

        int selected = text_studio::getSelectedFont();

        if (selected < 0 || selected >= paths.size()) {
            selected = 0;
            text_studio::setSelectedFont(0);
        }

        std::string name = "UNKNOWN FONT";

        if (selected < names.size()) {
            name = names[selected];
        }

        m_fontLabel->setString(
            fmt::format(
                "{} / {}: {}",
                selected + 1,
                paths.size(),
                name
            ).c_str()
        );

        m_status->setString("FONT LIBRARY READY");
    }

    void openFontPicker() {
        // Закрываем окно перед открытием системного
        // файлового диалога.
        this->onClose(nullptr);

        using namespace geode::utils;

        async::spawn(
            file::pick(
                file::PickMode::OpenFile,
                file::FilePickOptions {
                    .filters = {
                        file::FilePickOptions::Filter {
                            .description = "TrueType fonts",
                            .files = {"*.ttf"}
                        }
                    }
                }
            ),
            [](Result<std::optional<asp::fs::Path>> result) {
                if (!result) {
                    FLAlertLayer::create(
                        "Text Studio",
                        "Could not open the font picker.",
                        "OK"
                    )->show();
                    return;
                }

                auto selected = std::move(result).unwrap();

                if (!selected.has_value()) {
                    return;
                }

                if (!text_studio::importFont(*selected)) {
                    FLAlertLayer::create(
                        "Text Studio",
                        "Could not import this font. Make sure it is a valid TTF file.",
                        "OK"
                    )->show();
                    return;
                }

                auto popup = TextStudioPopup::create();

                if (popup) {
                    popup->show();
                }
            }
        );
    }

    bool init() {
        if (!Popup::init(300.f, 230.f)) {
            return false;
        }

        setTitle("TEXT STUDIO");

        m_fontLabel = CCLabelBMFont::create(
            "NO FONTS IMPORTED",
            "bigFont.fnt"
        );

        m_fontLabel->setScale(0.38f);
        m_fontLabel->setPosition({150.f, 165.f});
        m_mainLayer->addChild(m_fontLabel);

        addButton("IMPORT TTF", 150.f, 115.f, [this]() {
            openFontPicker();
        });

        addButton("PREVIOUS", 80.f, 70.f, [this]() {
            auto paths = text_studio::getFontPaths();

            if (paths.empty()) return;

            int selected = text_studio::getSelectedFont();
            selected--;

            if (selected < 0) {
                selected = static_cast<int>(paths.size()) - 1;
            }

            text_studio::setSelectedFont(selected);
            updateFontInfo();
        });

        addButton("NEXT", 220.f, 70.f, [this]() {
            auto paths = text_studio::getFontPaths();

            if (paths.empty()) return;

            int selected = text_studio::getSelectedFont();
            selected++;

            if (selected >= paths.size()) {
                selected = 0;
            }

            text_studio::setSelectedFont(selected);
            updateFontInfo();
        });

        addButton("REMOVE", 150.f, 30.f, [this]() {
            text_studio::removeFont(
                text_studio::getSelectedFont()
            );

            updateFontInfo();
        });

        m_status = CCLabelBMFont::create(
            "READY",
            "bigFont.fnt"
        );

        m_status->setScale(0.3f);
        m_status->setPosition({150.f, 10.f});
        m_mainLayer->addChild(m_status);

        updateFontInfo();

        return true;
    }

public:
    static TextStudioPopup* create() {
        auto ret = new TextStudioPopup();

        if (ret->init()) {
            ret->autorelease();
            return ret;
        }

        delete ret;
        return nullptr;
    }
};
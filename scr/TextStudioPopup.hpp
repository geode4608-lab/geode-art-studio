
#pragma once

#include "TextStudioCore.hpp"

#include <Geode/utils/async.hpp>
#include <Geode/ui/TextInput.hpp>

#include <functional>
#include <optional>

using namespace geode::prelude;

class TextStudioPopup : public geode::Popup {
protected:
    cocos2d::CCLabelBMFont* m_fontLabel = nullptr;
    cocos2d::CCLabelBMFont* m_status = nullptr;
    geode::TextInput* m_textInput = nullptr;

    void addButton(
        const char* text,
        float x,
        float y,
        std::function<void()> callback
    ) {
        auto menu = cocos2d::CCMenu::create();
        menu->setPosition({x, y});

        auto sprite = ButtonSprite::create(
            text,
            75,
            0,
            0.32f,
            false,
            "bigFont.fnt",
            "GJ_button_01.png",
            0.f
        );

        auto button = geode::cocos::CCMenuItemExt::createSpriteExtra(
            sprite,
            [callback](auto*) {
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
        }
        else {
            int selected = text_studio::getSelectedFont();

            if (
                selected < 0 ||
                selected >= static_cast<int>(paths.size())
            ) {
                selected = 0;
                text_studio::setSelectedFont(0);
            }

            std::string name = "UNKNOWN FONT";

            if (selected < static_cast<int>(names.size())) {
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
        }

        m_status->setString(
            paths.empty() ? "IMPORT A FONT TO BEGIN" : "FONT READY"
        );
    }

    void saveText() {
        if (!m_textInput) return;

        Mod::get()->setSavedValue(
            "text-studio-text",
            m_textInput->getString()
        );
    }

    void openFontPicker() {
        saveText();
        this->onClose(nullptr);

        geode::async::spawn(
            geode::utils::file::pick(
                geode::utils::file::PickMode::OpenFile,
                geode::utils::file::FilePickOptions {
                    .filters = {
                        geode::utils::file::FilePickOptions::Filter {
                            .description = "TrueType fonts",
                            .files = {"*.ttf"}
                        }
                    }
                }
            ),
            [](geode::Result<std::optional<asp::fs::Path>> result) {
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
                    auto popup = TextStudioPopup::create();
                    if (popup) popup->show();
                    return;
                }

                if (!text_studio::importFont(*selected)) {
                    FLAlertLayer::create(
                        "Text Studio",
                        "Could not import this font. Make sure it is a valid TTF file.",
                        "OK"
                    )->show();
                }

                auto popup = TextStudioPopup::create();
                if (popup) popup->show();
            }
        );
    }

    bool init() {
        if (!Popup::init(340.f, 230.f)) {
            return false;
        }

        setTitle("TEXT STUDIO");

        m_fontLabel = cocos2d::CCLabelBMFont::create(
            "FONT LIBRARY",
            "bigFont.fnt"
        );
        m_fontLabel->setScale(0.32f);
        m_fontLabel->setPosition({170.f, 195.f});
        m_mainLayer->addChild(m_fontLabel);

        m_textInput = geode::TextInput::create(
            285.f,
            "Type your text...",
            "chatFont.fnt"
        );

        m_textInput->setPosition({170.f, 145.f});
        m_textInput->setScale(0.8f);
        m_textInput->setMaxCharCount(100);

        m_textInput->setCallback([this](std::string const&) {
            saveText();
        });

        m_mainLayer->addChild(m_textInput);

        auto savedText = Mod::get()->getSavedValue<std::string>(
            "text-studio-text",
            ""
        );

        m_textInput->setString(savedText);

        addButton("IMPORT", 65.f, 75.f, [this]() {
            openFontPicker();
        });

        addButton("PREV", 170.f, 75.f, [this]() {
            auto paths = text_studio::getFontPaths();
            if (paths.empty()) return;

            int selected = text_studio::getSelectedFont() - 1;

            if (selected < 0) {
                selected = static_cast<int>(paths.size()) - 1;
            }

            text_studio::setSelectedFont(selected);
            updateFontInfo();
        });

        addButton("NEXT", 275.f, 75.f, [this]() {
            auto paths = text_studio::getFontPaths();
            if (paths.empty()) return;

            int selected = text_studio::getSelectedFont() + 1;

            if (selected >= static_cast<int>(paths.size())) {
                selected = 0;
            }

            text_studio::setSelectedFont(selected);
            updateFontInfo();
        });

        m_status = cocos2d::CCLabelBMFont::create(
            "READY",
            "bigFont.fnt"
        );
        m_status->setScale(0.27f);
        m_status->setPosition({170.f, 25.f});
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

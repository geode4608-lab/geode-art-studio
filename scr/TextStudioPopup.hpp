
#pragma once

#include "TextStudioCore.hpp"

#include <Geode/utils/async.hpp>
#include <Geode/ui/TextInput.hpp>

#include <functional>
#include <optional>
#include <algorithm>

using namespace geode::prelude;

class TextStudioPopup : public geode::Popup {
protected:
    cocos2d::CCLabelBMFont* m_fontLabel = nullptr;
    cocos2d::CCLabelBMFont* m_status = nullptr;
    cocos2d::CCLabelBMFont* m_preview = nullptr;
    geode::TextInput* m_textInput = nullptr;

    float m_scaleX = 1.f;
    float m_scaleY = 1.f;
    float m_rotation = 0.f;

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

        updateStatus();
    }

    void updateStatus() {
        if (!m_status) return;

        m_status->setString(
            fmt::format(
                "SCALE: {:.1f} x {:.1f}   ROT: {:.0f}",
                m_scaleX,
                m_scaleY,
                m_rotation
            ).c_str()
        );
    }

    void updatePreview() {
        if (!m_preview || !m_textInput) return;

        auto text = m_textInput->getString();

        if (text.empty()) {
            m_preview->setString("YOUR TEXT");
        }
        else {
            m_preview->setString(text.c_str());
        }

        m_preview->setScaleX(m_scaleX);
        m_preview->setScaleY(m_scaleY);
        m_preview->setRotation(m_rotation);

        Mod::get()->setSavedValue(
            "text-studio-text",
            text
        );

        Mod::get()->setSavedValue(
            "text-studio-scale-x",
            m_scaleX
        );

        Mod::get()->setSavedValue(
            "text-studio-scale-y",
            m_scaleY
        );

        Mod::get()->setSavedValue(
            "text-studio-rotation",
            m_rotation
        );

        updateStatus();
    }

    void changeScale(float x, float y) {
        m_scaleX = std::clamp(m_scaleX + x, 0.1f, 5.f);
        m_scaleY = std::clamp(m_scaleY + y, 0.1f, 5.f);

        updatePreview();
    }

    void changeRotation(float amount) {
        m_rotation += amount;

        if (m_rotation >= 360.f) {
            m_rotation -= 360.f;
        }

        if (m_rotation <= -360.f) {
            m_rotation += 360.f;
        }

        updatePreview();
    }

    void resetTransform() {
        m_scaleX = 1.f;
        m_scaleY = 1.f;
        m_rotation = 0.f;

        updatePreview();
    }

    void openFontPicker() {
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
        if (!Popup::init(360.f, 390.f)) {
            return false;
        }

        setTitle("TEXT STUDIO");

        // Загружаем сохранённые параметры.
        m_scaleX = Mod::get()->getSavedValue<float>(
            "text-studio-scale-x",
            1.f
        );

        m_scaleY = Mod::get()->getSavedValue<float>(
            "text-studio-scale-y",
            1.f
        );

        m_rotation = Mod::get()->getSavedValue<float>(
            "text-studio-rotation",
            0.f
        );

        m_scaleX = std::clamp(m_scaleX, 0.1f, 5.f);
        m_scaleY = std::clamp(m_scaleY, 0.1f, 5.f);

        // Информация о выбранном шрифте.
        m_fontLabel = cocos2d::CCLabelBMFont::create(
            "FONT LIBRARY",
            "bigFont.fnt"
        );

        m_fontLabel->setScale(0.35f);
        m_fontLabel->setPosition({180.f, 350.f});
        m_mainLayer->addChild(m_fontLabel);

        // Поле ввода текста.
        m_textInput = geode::TextInput::create(
            290.f,
            "Type your text...",
            "chatFont.fnt"
        );

        m_textInput->setPosition({180.f, 300.f});
        m_textInput->setScale(0.8f);
        m_textInput->setMaxCharCount(100);

        m_textInput->setCallback([this](std::string const&) {
            updatePreview();
        });

        m_mainLayer->addChild(m_textInput);

        auto savedText = Mod::get()->getSavedValue<std::string>(
            "text-studio-text",
            ""
        );

        m_textInput->setString(savedText);

        // Предпросмотр.
        m_preview = cocos2d::CCLabelBMFont::create(
            "YOUR TEXT",
            "chatFont.fnt"
        );

        m_preview->setPosition({180.f, 235.f});
        m_preview->setScale(0.65f);
        m_mainLayer->addChild(m_preview);

        // Горизонтальное растяжение.
        addButton("W-", 75.f, 175.f, [this]() {
            changeScale(-0.1f, 0.f);
        });

        addButton("W+", 285.f, 175.f, [this]() {
            changeScale(0.1f, 0.f);
        });

        // Вертикальное растяжение.
        addButton("H-", 75.f, 130.f, [this]() {
            changeScale(0.f, -0.1f);
        });

        addButton("H+", 285.f, 130.f, [this]() {
            changeScale(0.f, 0.1f);
        });

        // Поворот.
        addButton("ROT-", 75.f, 85.f, [this]() {
            changeRotation(-5.f);
        });

        addButton("ROT+", 285.f, 85.f, [this]() {
            changeRotation(5.f);
        });

        addButton("RESET", 180.f, 85.f, [this]() {
            resetTransform();
        });

        // Управление библиотекой шрифтов.
        addButton("IMPORT", 75.f, 35.f, [this]() {
            openFontPicker();
        });

        addButton("PREV", 180.f, 35.f, [this]() {
            auto paths = text_studio::getFontPaths();

            if (paths.empty()) return;

            int selected = text_studio::getSelectedFont() - 1;

            if (selected < 0) {
                selected = static_cast<int>(paths.size()) - 1;
            }

            text_studio::setSelectedFont(selected);
            updateFontInfo();
        });

        addButton("NEXT", 285.f, 35.f, [this]() {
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
        m_status->setPosition({180.f, 5.f});
        m_mainLayer->addChild(m_status);

        updateFontInfo();
        updatePreview();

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

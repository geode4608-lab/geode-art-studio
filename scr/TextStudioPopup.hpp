
#pragma once

#include "TextStudioCore.hpp"
#include "TextStudioShape.hpp"
#include "TextStudioBrushPopup.hpp"
#include "TextStudioBrushGenerator.hpp"

#include <Geode/utils/async.hpp>
#include <Geode/ui/TextInput.hpp>

#include <functional>
#include <optional>
#include <string>
#include <vector>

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

            std::string name =
                selected < static_cast<int>(names.size())
                    ? names[selected]
                    : "UNKNOWN FONT";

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
            paths.empty()
                ? "IMPORT A FONT TO BEGIN"
                : "FONT READY"
        );
    }

    void saveText() {
        if (!m_textInput) return;

        Mod::get()->setSavedValue(
            "text-studio-text",
            m_textInput->getString()
        );
    }

    bool hasUsableBrushSet() {
        auto names =
            Mod::get()->getSavedValue<std::vector<std::string>>(
                "brush-set-names",
                {}
            );

        for (int index : g_textStudioBrushSelectedSets) {
            if (
                index < 0 ||
                index >= static_cast<int>(names.size())
            ) {
                continue;
            }

            auto objects =
                Mod::get()->getSavedValue<std::vector<std::string>>(
                    fmt::format("brush-set-data-{}", index),
                    {}
                );

            if (!objects.empty()) {
                return true;
            }
        }

        return false;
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

                if (
                    selected.has_value() &&
                    !text_studio::importFont(*selected)
                ) {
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

    void openBrushSettings() {
        saveText();

        auto popup = TextStudioBrushPopup::create();

        if (popup) {
            popup->show();
        }
    }

    void onPreviewOrApply() {
        saveText();

        if (textStudioIsActive()) {
            // Use Brush Sets only when at least one selected set
            // actually exists and contains saved objects.
            if (hasUsableBrushSet()) {
                if (!textStudioBrushGenerate()) {
                    FLAlertLayer::create(
                        "TEXT STUDIO",
                        "Could not generate the selected Brush Sets.",
                        "OK"
                    )->show();

                    return;
                }
            }
            else {
                // No usable Brush Set selected:
                // preserve the original polygon generation.
                textStudioApply();
            }

            this->onClose(nullptr);
            return;
        }

        if (!textStudioCreatePreview()) {
            FLAlertLayer::create(
                "Text Studio",
                "Could not create the text preview. Check that a font is imported and the text is not empty.",
                "OK"
            )->show();

            return;
        }

        this->onClose(nullptr);
    }

    // Принудительное создание текста из треугольников.
    // Эта кнопка игнорирует выбранные Brush Sets.
    void onTriangles() {
        saveText();

        // Если предпросмотр ещё не создан,
        // сначала создаём его.
        if (!textStudioIsActive()) {
            if (!textStudioCreatePreview()) {
                FLAlertLayer::create(
                    "TEXT STUDIO",
                    "Could not create the text. Check that a font is imported and the text is not empty.",
                    "OK"
                )->show();

                return;
            }
        }

        // Применяем текст именно как треугольники.
        textStudioApply();

        this->onClose(nullptr);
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

        m_textInput->setCallback(
            [this](std::string const&) {
                saveText();
            }
        );

        m_mainLayer->addChild(m_textInput);

        auto savedText =
            Mod::get()->getSavedValue<std::string>(
                "text-studio-text",
                ""
            );

        m_textInput->setString(savedText);

        // PREV теперь слева.
        addButton("PREV", 65.f, 75.f, [this]() {
            auto paths = text_studio::getFontPaths();

            if (paths.empty()) return;

            int selected =
                text_studio::getSelectedFont() - 1;

            if (selected < 0) {
                selected = static_cast<int>(paths.size()) - 1;
            }

            text_studio::setSelectedFont(selected);
            updateFontInfo();
        });

        // IMPORT перемещена на место PREV.
        addButton("IMPORT", 170.f, 75.f, [this]() {
            openFontPicker();
        });

        addButton("NEXT", 275.f, 75.f, [this]() {
            auto paths = text_studio::getFontPaths();

            if (paths.empty()) return;

            int selected =
                text_studio::getSelectedFont() + 1;

            if (selected >= static_cast<int>(paths.size())) {
                selected = 0;
            }

            text_studio::setSelectedFont(selected);
            updateFontInfo();
        });

        // Нижний ряд: SETS, TRIANGLES, PREVIEW/APPLY.
        addButton(
            "SETS",
            75.f,
            39.f,
            [this]() {
                openBrushSettings();
            }
        );

        addButton(
            "TRIANGLES",
            170.f,
            39.f,
            [this]() {
                onTriangles();
            }
        );

        addButton(
            textStudioIsActive() ? "APPLY" : "PREVIEW",
            265.f,
            39.f,
            [this]() {
                onPreviewOrApply();
            }
        );

        m_status = cocos2d::CCLabelBMFont::create(
            "READY",
            "bigFont.fnt"
        );

        m_status->setScale(0.25f);
        m_status->setPosition({170.f, 13.f});
        m_mainLayer->addChild(m_status);

        updateFontInfo();

        if (textStudioIsActive()) {
            m_status->setString(
                "DRAG POINTS TO DEFORM / APPLY WHEN READY"
            );
        }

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

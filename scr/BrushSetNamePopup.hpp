#pragma once

#include "ArtStudioCore.hpp"

class BrushSetNamePopup : public geode::Popup {
protected:
    geode::TextInput* m_input = nullptr;
    std::function<void(std::string const&)> m_callback;

    bool init() {
        if (!Popup::init(280.f, 150.f)) return false;

        setTitle("SAVE BRUSH SET");

        m_input = geode::TextInput::create(220.f, "SET NAME");
        if (!m_input) return false;

        m_input->setCommonFilter(geode::CommonFilter::Text);
        m_input->setMaxCharCount(24);
        m_input->setPosition({140.f, 82.f});
        m_mainLayer->addChild(m_input);

        auto menu = CCMenu::create();
        menu->setPosition({140.f, 35.f});

        auto sprite = ButtonSprite::create(
            "SAVE", 52, 0, 0.34f, false,
            "bigFont.fnt", "GJ_button_01.png", 0.f
        );

        auto button = CCMenuItemExt::createSpriteExtra(
            sprite,
            [this](CCMenuItemSpriteExtra*) {
                auto name = m_input ? m_input->getString() : "";
                if (name.empty()) return;

                if (m_callback) {
                    m_callback(name);
                }

                this->onClose(nullptr);
            }
        );

        menu->addChild(button);
        m_mainLayer->addChild(menu);

        return true;
    }

public:
    static BrushSetNamePopup* create(
        std::function<void(std::string const&)> callback
    ) {
        auto ret = new BrushSetNamePopup();
        ret->m_callback = std::move(callback);

        if (ret->init()) {
            ret->autorelease();
            return ret;
        }

        delete ret;
        return nullptr;
    }
};
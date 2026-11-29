
#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <alphalaneous.editortab_api/API.hpp>

#include <random>
#include <vector>
#include <algorithm>
#include <functional>
#include <cmath>

using namespace geode::prelude;

struct ArtStudioSettings {
    float rotation = 30.f;
    float scale = 30.f;
    float hue = 30.f;
    float saturation = 20.f;
    float brightness = 20.f;
    float opacity = 20.f;
};

static ArtStudioSettings g_settings;

class ArtStudioPopup : public geode::Popup {
protected:
    CCLabelBMFont* m_status = nullptr;
    std::mt19937 m_random{ std::random_device{}() };

    void addButton(
        const char* text,
        float x,
        float y,
        std::function<void()> callback
    ) {
        auto menu = CCMenu::create();
        menu->setPosition({ x, y });

        auto sprite = ButtonSprite::create(
            text, 35, 0, 0.6f, false,
            "bigFont.fnt", "GJ_button_01.png", 0.f
        );

        auto item = CCMenuItemExt::createSpriteExtra(
            sprite,
            [callback](CCMenuItemSpriteExtra*) {
                callback();
            }
        );

        menu->addChild(item);
        m_mainLayer->addChild(menu);
    }

    void addRangeRow(
        const char* name,
        float* value,
        float maximum,
        float step,
        float y,
        std::function<std::string(float)> formatter
    ) {
        auto label = CCLabelBMFont::create("", "bigFont.fnt");
        label->setScale(0.38f);
        label->setAnchorPoint({ 0.f, 0.5f });
        label->setPosition({ -145.f, y });
        m_mainLayer->addChild(label);

        auto update = [label, value, name, formatter]() {
            label->setString(
                fmt::format("{}: {}", name, formatter(*value)).c_str()
            );
        };

        addButton("-", 85.f, y, [value, step, update]() {
            *value = std::max(0.f, *value - step);
            update();
        });

        addButton("+", 125.f, y, [value, maximum, step, update]() {
            *value = std::min(maximum, *value + step);
            update();
        });

        update();
    }

    std::vector<GameObject*> getSelectedObjects() {
        std::vector<GameObject*> objects;
        auto editor = EditorUI::get();

        if (!editor) {
            return objects;
        }

        if (editor->m_selectedObjects &&
            editor->m_selectedObjects->count() > 0) {

            for (int i = 0; i < editor->m_selectedObjects->count(); i++) {
                auto object = static_cast<GameObject*>(
                    editor->m_selectedObjects->objectAtIndex(i)
                );

                if (object) {
                    objects.push_back(object);
                }
            }
        }
        else if (editor->m_selectedObject) {
            objects.push_back(editor->m_selectedObject);
        }

        return objects;
    }

    void applyToColor(
        GJSpriteColor* color,
        float hueOffset,
        float saturationFactor,
        float brightnessFactor,
        float opacityFactor
    ) {
        if (!color) {
            return;
        }

        color->m_hsv.h = std::fmod(
            color->m_hsv.h + hueOffset + 360.f,
            360.f
        );

        color->m_hsv.s = std::clamp(
            color->m_hsv.s * saturationFactor,
            0.f, 2.f
        );

        color->m_hsv.v = std::clamp(
            color->m_hsv.v * brightnessFactor,
            0.f, 2.f
        );

        color->m_opacity = std::clamp(
            color->m_opacity * opacityFactor,
            0.f, 1.f
        );

        color->m_usesHSV = true;
    }

    void applySettings() {
        auto objects = getSelectedObjects();

        if (objects.empty()) {
            m_status->setString("SELECT OBJECTS FIRST");
            return;
        }

        std::uniform_real_distribution<float> rotationDist(
            -g_settings.rotation,
            g_settings.rotation
        );

        std::uniform_real_distribution<float> scaleDist(
            (100.f - g_settings.scale) / 100.f,
            (100.f + g_settings.scale) / 100.f
        );

        std::uniform_real_distribution<float> hueDist(
            -g_settings.hue,
            g_settings.hue
        );

        std::uniform_real_distribution<float> saturationDist(
            (100.f - g_settings.saturation) / 100.f,
            (100.f + g_settings.saturation) / 100.f
        );

        std::uniform_real_distribution<float> brightnessDist(
            (100.f - g_settings.brightness) / 100.f,
            (100.f + g_settings.brightness) / 100.f
        );

        std::uniform_real_distribution<float> opacityDist(
            (100.f - g_settings.opacity) / 100.f,
            (100.f + g_settings.opacity) / 100.f
        );

        for (auto object : objects) {
            object->addRotation(rotationDist(m_random), 0.f);

            float scaleFactor = scaleDist(m_random);

            object->updateCustomScaleX(
                object->getScaleX() * scaleFactor
            );

            object->updateCustomScaleY(
                object->getScaleY() * scaleFactor
            );

            float hue = hueDist(m_random);
            float saturation = saturationDist(m_random);
            float brightness = brightnessDist(m_random);
            float opacity = opacityDist(m_random);

            applyToColor(
                object->getBaseColor(),
                hue, saturation, brightness, opacity
            );

            applyToColor(
                object->getDetailColor(),
                hue, saturation, brightness, opacity
            );

            object->updateHSVState();
            object->updateMainColor();
            object->updateSecondaryColor();
        }

        m_status->setString(
            fmt::format("APPLIED: {}", objects.size()).c_str()
        );

        log::info(
            "Geode Art Studio: settings applied to {} objects",
            objects.size()
        );
    }

    bool init() {
        if (!Popup::init(360.f, 280.f)) {
            return false;
        }

        setTitle("GEODE ART STUDIO");

        addRangeRow(
            "ROTATION",
            &g_settings.rotation,
            180.f, 5.f, 78.f,
            [](float v) {
                return fmt::format("-{:.0f} / +{:.0f}", v, v);
            }
        );

        addRangeRow(
            "SCALE",
            &g_settings.scale,
            90.f, 5.f, 50.f,
            [](float v) {
                return fmt::format("{:.0f}% / {:.0f}%",
                    100.f - v, 100.f + v);
            }
        );

        addRangeRow(
            "HUE",
            &g_settings.hue,
            180.f, 5.f, 22.f,
            [](float v) {
                return fmt::format("-{:.0f}° / +{:.0f}°", v, v);
            }
        );

        addRangeRow(
            "SATURATION",
            &g_settings.saturation,
            100.f, 5.f, -6.f,
            [](float v) {
                return fmt::format("-{:.0f}% / +{:.0f}%", v, v);
            }
        );

        addRangeRow(
            "BRIGHTNESS",
            &g_settings.brightness,
            100.f, 5.f, -34.f,
            [](float v) {
                return fmt::format("-{:.0f}% / +{:.0f}%", v, v);
            }
        );

        addRangeRow(
            "OPACITY",
            &g_settings.opacity,
            100.f, 5.f, -62.f,
            [](float v) {
                return fmt::format("-{:.0f}% / +{:.0f}%", v, v);
            }
        );

        m_status = CCLabelBMFont::create("READY", "bigFont.fnt");
        m_status->setScale(0.38f);
        m_status->setPosition({ 0.f, -105.f });
        m_mainLayer->addChild(m_status);

        auto menu = CCMenu::create();
        menu->setPosition({ 0.f, -80.f });

        auto sprite = ButtonSprite::create(
            "APPLY", 90, 0, 0.7f, false,
            "bigFont.fnt", "GJ_button_01.png", 0.f
        );

        auto button = CCMenuItemExt::createSpriteExtra(
            sprite,
            [this](CCMenuItemSpriteExtra*) {
                applySettings();
            }
        );

        menu->addChild(button);
        m_mainLayer->addChild(menu);

        return true;
    }

public:
    static ArtStudioPopup* create() {
        auto ret = new ArtStudioPopup();

        if (ret->init()) {
            ret->autorelease();
            return ret;
        }

        delete ret;
        return nullptr;
    }
};

class $modify(ArtStudioEditorUI, EditorUI) {
    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) {
            return false;
        }

        auto buildMode = alpha::editor_tabs::getMode(
            alpha::editor_tabs::Build
        );

        if (!buildMode) {
            log::warn("Geode Art Studio: Build mode not found");
            return true;
        }

        auto tabNode = alpha::editor_tabs::EditorTab::create();

        if (!tabNode) {
            return true;
        }

        auto menu = CCMenu::create();
        menu->setPosition({ 0.f, 0.f });

        auto sprite = ButtonSprite::create(
            "ART STUDIO", 110, 0, 0.7f, false,
            "bigFont.fnt", "GJ_button_01.png", 0.f
        );

        auto button = CCMenuItemExt::createSpriteExtra(
            sprite,
            [](CCMenuItemSpriteExtra*) {
                if (auto popup = ArtStudioPopup::create()) {
                    popup->show();
                }
            }
        );

        menu->addChild(button);
        tabNode->addChild(menu);

        auto icon = geode::Label::create("AS", "bigFont.fnt");

        buildMode->createTab(
            "geode-art-studio-tab",
            tabNode,
            icon,
            100
        );

        log::info("Geode Art Studio tab initialized!");

        return true;
    }
};



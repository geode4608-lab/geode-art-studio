
#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/ui/ColorPickPopup.hpp>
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
    float saturation = 20.f;
    float brightness = 20.f;
    float opacity = 20.f;

    ccColor4B color1 = {255, 65, 65, 255};
    ccColor4B color2 = {55, 115, 255, 255};

    bool useDetail = false;
    bool positionMode = false;
};

static ArtStudioSettings g_settings;

class ArtStudioPopup : public geode::Popup {
protected:
    CCLabelBMFont* m_status = nullptr;
    CCLayerColor* m_color1Preview = nullptr;
    CCLayerColor* m_color2Preview = nullptr;

    std::mt19937 m_random{std::random_device{}()};

    void addButton(
        const char* text,
        float x,
        float y,
        std::function<void()> callback,
        float scale = 0.36f
    ) {
        auto menu = CCMenu::create();
        menu->setPosition({x, y});

        auto sprite = ButtonSprite::create(
            text, 24, 0, scale, false,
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
        label->setScale(0.34f);
        label->setAnchorPoint({0.f, 0.5f});
        label->setPosition({25.f, y});
        m_mainLayer->addChild(label);

        auto update = [label, value, name, formatter]() {
            label->setString(
                fmt::format("{}: {}", name, formatter(*value)).c_str()
            );
        };

        addButton("-", 255.f, y, [value, step, update]() {
            *value = std::max(0.f, *value - step);
            update();
        }, 0.30f);

        addButton("+", 315.f, y, [value, maximum, step, update]() {
            *value = std::min(maximum, *value + step);
            update();
        }, 0.30f);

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

    void updatePreviews() {
        if (m_color1Preview) {
            m_color1Preview->setColor({
                g_settings.color1.r,
                g_settings.color1.g,
                g_settings.color1.b
            });
        }

        if (m_color2Preview) {
            m_color2Preview->setColor({
                g_settings.color2.r,
                g_settings.color2.g,
                g_settings.color2.b
            });
        }
    }

    void openColorPicker(bool secondColor) {
        auto currentColor = secondColor
            ? g_settings.color2
            : g_settings.color1;

        auto popup = geode::ColorPickPopup::create(currentColor);

        if (!popup) {
            return;
        }

        popup->setCallback([this, secondColor](ccColor4B const& color) {
            if (secondColor) {
                g_settings.color2 = color;
            }
            else {
                g_settings.color1 = color;
            }

            updatePreviews();
        });

        popup->show();
    }

    ccColor3B interpolateColor(
        ccColor4B const& first,
        ccColor4B const& second,
        float t
    ) {
        t = std::clamp(t, 0.f, 1.f);

        return {
            static_cast<GLubyte>(first.r + (second.r - first.r) * t),
            static_cast<GLubyte>(first.g + (second.g - first.g) * t),
            static_cast<GLubyte>(first.b + (second.b - first.b) * t)
        };
    }

    ccColor3B adjustColor(
        ccColor3B color,
        float saturationFactor,
        float brightnessFactor
    ) {
        float r = color.r / 255.f;
        float g = color.g / 255.f;
        float b = color.b / 255.f;

        float maximum = std::max({r, g, b});
        float minimum = std::min({r, g, b});
        float delta = maximum - minimum;

        float h = 0.f;
        float s = maximum == 0.f ? 0.f : delta / maximum;
        float v = maximum;

        if (delta > 0.f) {
            if (maximum == r) {
                h = 60.f * std::fmod((g - b) / delta, 6.f);
            }
            else if (maximum == g) {
                h = 60.f * (((b - r) / delta) + 2.f);
            }
            else {
                h = 60.f * (((r - g) / delta) + 4.f);
            }
        }

        if (h < 0.f) h += 360.f;

        s = std::clamp(s * saturationFactor, 0.f, 1.f);
        v = std::clamp(v * brightnessFactor, 0.f, 1.f);

        float c = v * s;
        float x = c * (1.f - std::fabs(
            std::fmod(h / 60.f, 2.f) - 1.f
        ));
        float m = v - c;

        float rr = 0.f, gg = 0.f, bb = 0.f;

        if (h < 60.f) {
            rr = c; gg = x;
        }
        else if (h < 120.f) {
            rr = x; gg = c;
        }
        else if (h < 180.f) {
            gg = c; bb = x;
        }
        else if (h < 240.f) {
            gg = x; bb = c;
        }
        else if (h < 300.f) {
            rr = x; bb = c;
        }
        else {
            rr = c; bb = x;
        }

        return {
            static_cast<GLubyte>((rr + m) * 255.f),
            static_cast<GLubyte>((gg + m) * 255.f),
            static_cast<GLubyte>((bb + m) * 255.f)
        };
    }

    void applyBaseColor(GameObject* object, ccColor3B color, float opacity) {
        if (!object || !object->m_baseColor) {
            return;
        }

        auto data = object->m_baseColor;

        data->m_customColor = color;
        data->m_hsv.h = 0.f;
        data->m_hsv.s = 1.f;
        data->m_hsv.v = 1.f;
        data->m_hsv.absoluteSaturation = false;
        data->m_hsv.absoluteBrightness = false;
        data->m_usesHSV = false;

        data->m_opacity = std::clamp(
            data->m_opacity * opacity, 0.f, 1.f
        );

        object->updateMainColor(color);

        auto alpha = static_cast<GLubyte>(
            data->m_opacity * 255.f
        );

        object->setOpacity(alpha);
    }

    void applyDetailColor(GameObject* object, ccColor3B color, float opacity) {
        if (!object || !object->m_detailColor) {
            return;
        }

        auto data = object->m_detailColor;

        data->m_customColor = color;
        data->m_hsv.h = 0.f;
        data->m_hsv.s = 1.f;
        data->m_hsv.v = 1.f;
        data->m_hsv.absoluteSaturation = false;
        data->m_hsv.absoluteBrightness = false;
        data->m_usesHSV = false;

        data->m_opacity = std::clamp(
            data->m_opacity * opacity, 0.f, 1.f
        );

        object->updateSecondaryColor(color);

        if (object->m_colorSprite) {
            auto alpha = static_cast<GLubyte>(
                data->m_opacity * 255.f
            );

            object->m_colorSprite->setOpacity(alpha);
        }
    }

    void applySettings() {
        auto objects = getSelectedObjects();

        if (objects.empty()) {
            m_status->setString("SELECT OBJECTS FIRST");
            return;
        }

        if (g_settings.positionMode) {
            std::stable_sort(
                objects.begin(),
                objects.end(),
                [](GameObject* a, GameObject* b) {
                    return a->getPositionX() < b->getPositionX();
                }
            );
        }

        std::uniform_real_distribution<float> rotationDist(
            -g_settings.rotation, g_settings.rotation
        );

        std::uniform_real_distribution<float> scaleDist(
            (100.f - g_settings.scale) / 100.f,
            (100.f + g_settings.scale) / 100.f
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

        int applied = 0;
        int total = static_cast<int>(objects.size());

        for (int i = 0; i < total; i++) {
            auto object = objects[i];

            if (!object) continue;

            object->addRotation(rotationDist(m_random), 0.f);

            float scaleFactor = scaleDist(m_random);

            object->updateCustomScaleX(
                object->getScaleX() * scaleFactor
            );

            object->updateCustomScaleY(
                object->getScaleY() * scaleFactor
            );

            float t = total <= 1
                ? 0.f
                : static_cast<float>(i) / (total - 1);

            auto gradientColor = interpolateColor(
                g_settings.color1,
                g_settings.color2,
                t
            );

            auto finalColor = adjustColor(
                gradientColor,
                saturationDist(m_random),
                brightnessDist(m_random)
            );

            float opacity = opacityDist(m_random);

            if (g_settings.useDetail) {
                applyDetailColor(object, finalColor, opacity);
            }
            else {
                applyBaseColor(object, finalColor, opacity);
            }

            applied++;
        }

        m_status->setString(
            fmt::format("APPLIED: {}", applied).c_str()
        );

        log::info(
            "Geode Art Studio: gradient applied to {} objects",
            applied
        );
    }

    bool init() {
        if (!Popup::init(360.f, 380.f)) {
            return false;
        }

        setTitle("GEODE ART STUDIO");

        // Основные параметры
        addRangeRow(
            "ROTATION",
            &g_settings.rotation,
            180.f, 5.f, 320.f,
            [](float v) {
                return fmt::format("-{:.0f} / +{:.0f}", v, v);
            }
        );

        addRangeRow(
            "SCALE",
            &g_settings.scale,
            90.f, 5.f, 290.f,
            [](float v) {
                return fmt::format("{:.0f}% / {:.0f}%", 100.f-v, 100.f+v);
            }
        );

        addRangeRow(
            "SATURATION",
            &g_settings.saturation,
            100.f, 5.f, 260.f,
            [](float v) {
                return fmt::format("-{:.0f}% / +{:.0f}%", v, v);
            }
        );

        addRangeRow(
            "BRIGHTNESS",
            &g_settings.brightness,
            100.f, 5.f, 230.f,
            [](float v) {
                return fmt::format("-{:.0f}% / +{:.0f}%", v, v);
            }
        );

        addRangeRow(
            "OPACITY",
            &g_settings.opacity,
            100.f, 5.f, 200.f,
            [](float v) {
                return fmt::format("-{:.0f}% / +{:.0f}%", v, v);
            }
        );

        // Выбор цветов
        addLabel("COLOR 1", 65.f, 155.f);
        addButton("PICK", 145.f, 155.f, [this]() {
            openColorPicker(false);
        });

        m_color1Preview = CCLayerColor::create(
            g_settings.color1, 34.f, 22.f
        );
        m_color1Preview->setPosition({190.f, 144.f});
        m_mainLayer->addChild(m_color1Preview);

        addLabel("COLOR 2", 65.f, 125.f);
        addButton("PICK", 145.f, 125.f, [this]() {
            openColorPicker(true);
        });

        m_color2Preview = CCLayerColor::create(
            g_settings.color2, 34.f, 22.f
        );
        m_color2Preview->setPosition({190.f, 114.f});
        m_mainLayer->addChild(m_color2Preview);

        // Переключатели
        addButton(
            g_settings.useDetail ? "TARGET: DETAIL" : "TARGET: BASE",
            180.f, 78.f,
            [this]() {
                g_settings.useDetail = !g_settings.useDetail;
                // Обновляем надпись кнопки через пересоздание popup не нужно:
                // меняем текст текущей кнопки ниже.
            },
            0.38f
        );

        addButton(
            g_settings.positionMode ? "MODE: POSITION" : "MODE: ORDER",
            180.f, 48.f,
            [this]() {
                g_settings.positionMode = !g_settings.positionMode;
            },
            0.38f
        );

        m_status = CCLabelBMFont::create("READY", "bigFont.fnt");
        m_status->setScale(0.34f);
        m_status->setPosition({180.f, 22.f});
        m_mainLayer->addChild(m_status);

        auto menu = CCMenu::create();
        menu->setPosition({180.f, 0.f});

        auto sprite = ButtonSprite::create(
            "APPLY", 80, 0, 0.58f, false,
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

        updatePreviews();

        return true;
    }

    void addLabel(const char* text, float x, float y) {
        auto label = CCLabelBMFont::create(text, "bigFont.fnt");
        label->setScale(0.36f);
        label->setPosition({x, y});
        m_mainLayer->addChild(label);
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
        menu->setPosition({0.f, 0.f});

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

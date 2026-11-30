
#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/ui/ColorPickPopup.hpp>
#include <alphalaneous.editortab_api/API.hpp>

#include <random>
#include <vector>
#include <algorithm>
#include <functional>
#include <cmath>
#include <string>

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

struct ArtStudioHSV {
    float h = 0.f;
    float s = 0.f;
    float v = 0.f;
};

static ArtStudioHSV rgbToHSV(ccColor3B color) {
    float r = color.r / 255.f;
    float g = color.g / 255.f;
    float b = color.b / 255.f;

    float maximum = std::max({r, g, b});
    float minimum = std::min({r, g, b});
    float delta = maximum - minimum;

    ArtStudioHSV result;
    result.v = maximum;
    result.s = maximum <= 0.0001f ? 0.f : delta / maximum;

    if (delta <= 0.0001f) {
        result.h = 0.f;
    }
    else if (maximum == r) {
        result.h = 60.f * std::fmod((g - b) / delta, 6.f);
    }
    else if (maximum == g) {
        result.h = 60.f * (((b - r) / delta) + 2.f);
    }
    else {
        result.h = 60.f * (((r - g) / delta) + 4.f);
    }

    if (result.h < 0.f) result.h += 360.f;

    return result;
}

class ArtStudioPopup : public geode::Popup {
protected:
    CCLabelBMFont* m_status = nullptr;
    CCLayerColor* m_color1Preview = nullptr;
    CCLayerColor* m_color2Preview = nullptr;

    std::mt19937 m_random{std::random_device{}()};

    void addButton(
        const char* text, float x, float y,
        std::function<void()> callback, float scale = 0.36f
    ) {
        auto menu = CCMenu::create();
        menu->setPosition({x, y});

        auto sprite = ButtonSprite::create(
            text, 28, 0, scale, false,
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
        const char* name, float* value, float maximum, float step,
        float y, std::function<std::string(float)> formatter
    ) {
        auto label = CCLabelBMFont::create("", "bigFont.fnt");
        label->setScale(0.29f);
        label->setAnchorPoint({0.f, 0.5f});
        label->setPosition({18.f, y});
        m_mainLayer->addChild(label);

        auto update = [label, value, name, formatter]() {
            label->setString(
                fmt::format("{}: {}", name, formatter(*value)).c_str()
            );
        };

        addButton("-", 235.f, y, [value, step, update]() {
            *value = std::max(0.f, *value - step);
            update();
        }, 0.48f);

        addButton("+", 280.f, y, [value, maximum, step, update]() {
            *value = std::min(maximum, *value + step);
            update();
        }, 0.48f);

        update();
    }

    std::vector<GameObject*> getSelectedObjects() {
        std::vector<GameObject*> objects;
        auto editor = EditorUI::get();

        if (!editor) return objects;

        if (editor->m_selectedObjects &&
            editor->m_selectedObjects->count() > 0) {

            for (int i = 0; i < editor->m_selectedObjects->count(); i++) {
                auto object = static_cast<GameObject*>(
                    editor->m_selectedObjects->objectAtIndex(i)
                );

                if (object) objects.push_back(object);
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
        if (!popup) return;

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
        auto hsv = rgbToHSV(color);

        hsv.s = std::clamp(hsv.s * saturationFactor, 0.f, 1.f);
        hsv.v = std::clamp(hsv.v * brightnessFactor, 0.f, 1.f);

        float c = hsv.v * hsv.s;
        float x = c * (1.f - std::fabs(
            std::fmod(hsv.h / 60.f, 2.f) - 1.f
        ));
        float m = hsv.v - c;

        float r = 0.f;
        float g = 0.f;
        float b = 0.f;

        if (hsv.h < 60.f) {
            r = c; g = x;
        }
        else if (hsv.h < 120.f) {
            r = x; g = c;
        }
        else if (hsv.h < 180.f) {
            g = c; b = x;
        }
        else if (hsv.h < 240.f) {
            g = x; b = c;
        }
        else if (hsv.h < 300.f) {
            r = x; b = c;
        }
        else {
            r = c; b = x;
        }

        return {
            static_cast<GLubyte>((r + m) * 255.f),
            static_cast<GLubyte>((g + m) * 255.f),
            static_cast<GLubyte>((b + m) * 255.f)
        };
    }

    // Переводим желаемый RGB в HSV-настройки объекта.
    // HSV хранится относительно исходного цвета канала.
    void setObjectHSV(
        GameObject* object,
        GJSpriteColor* data,
        ccColor3B targetColor
    ) {
        if (!object || !data) return;

        const bool isMain = !g_settings.useDetail;

        // Получаем исходный цвет выбранного канала,
        // а не цвет уже окрашенного спрайта.
        auto sourceColor = object->colorForMode(
            data->getColorMode(),
            isMain
        );

        auto sourceHSV = rgbToHSV(sourceColor);
        auto targetHSV = rgbToHSV(targetColor);

        // Hue в Geometry Dash задаётся смещением.
        float hueOffset = targetHSV.h - sourceHSV.h;

        while (hueOffset < 0.f) hueOffset += 360.f;
        while (hueOffset >= 360.f) hueOffset -= 360.f;

        data->m_hsv.h = hueOffset;

        // Saturation: используем множитель, если он позволяет
        // получить нужный результат. Иначе включаем абсолютное значение.
        if (sourceHSV.s > 0.001f) {
            float factor = targetHSV.s / sourceHSV.s;

            if (factor <= 2.f) {
                data->m_hsv.s = factor;
                data->m_hsv.absoluteSaturation = false;
            }
            else {
                data->m_hsv.s = targetHSV.s;
                data->m_hsv.absoluteSaturation = true;
            }
        }
        else {
            data->m_hsv.s = targetHSV.s;
            data->m_hsv.absoluteSaturation = true;
        }

        // Brightness работает по тому же принципу.
        if (sourceHSV.v > 0.001f) {
            float factor = targetHSV.v / sourceHSV.v;

            if (factor <= 2.f) {
                data->m_hsv.v = factor;
                data->m_hsv.absoluteBrightness = false;
            }
            else {
                data->m_hsv.v = targetHSV.v;
                data->m_hsv.absoluteBrightness = true;
            }
        }
        else {
            data->m_hsv.v = targetHSV.v;
            data->m_hsv.absoluteBrightness = true;
        }
    }

    void applySelectedColor(
        GameObject* object,
        ccColor3B color,
        float opacity
    ) {
        if (!object) return;

        auto data = g_settings.useDetail
            ? object->m_detailColor
            : object->m_baseColor;

        if (!data) return;

        // Не сбрасываем HSV и не подменяем цвет спрайта.
        // Сохраняем преобразование в настоящих данных объекта.
        setObjectHSV(object, data, color);

        data->m_opacity = std::clamp(
            data->m_opacity * opacity,
            0.f,
            1.f
        );

        // Обновляем HSV-флаги самого GameObject.
        object->updateHSVState();

        // Сохраняем активные цветовые режимы и HSV.
        object->saveActiveColors();

        // Штатное обновление цвета объекта в редакторе.
        // Эта функция пересчитывает Base и Detail через editorColorForMode.
        object->updateObjectEditorColor();

        auto alpha = static_cast<GLubyte>(
            data->m_opacity * 255.f
        );

        if (g_settings.useDetail) {
            if (object->m_colorSprite) {
                object->m_colorSprite->setOpacity(alpha);
            }
        }
        else {
            object->setOpacity(alpha);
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

            applySelectedColor(object, finalColor, opacity);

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
        if (!Popup::init(320.f, 290.f)) return false;
        setTitle("GEODE ART STUDIO");

        addRangeRow(
            "ROTATION",
            &g_settings.rotation,
            180.f, 5.f, 244.f,
            [](float v) {
                return fmt::format("-{:.0f}/+{:.0f}", v, v);
            }
        );

        addRangeRow(
            "SCALE",
            &g_settings.scale,
            90.f, 5.f, 222.f,
            [](float v) {
                return fmt::format(
                    "{:.0f}%/{:.0f}%",
                    100.f - v,
                    100.f + v
                );
            }
        );

        addRangeRow(
            "SATURATION",
            &g_settings.saturation,
            100.f, 5.f, 200.f,
            [](float v) {
                return fmt::format("-{:.0f}/+{:.0f}%", v, v);
            }
        );

        addRangeRow(
            "BRIGHTNESS",
            &g_settings.brightness,
            100.f, 5.f, 178.f,
            [](float v) {
                return fmt::format("-{:.0f}/+{:.0f}%", v, v);
            }
        );

        addRangeRow(
            "OPACITY",
            &g_settings.opacity,
            100.f, 5.f, 156.f,
            [](float v) {
                return fmt::format("-{:.0f}/+{:.0f}%", v, v);
            }
        );

        addLabel("COLOR 1", 53.f, 127.f);

        addButton("PICK", 145.f, 127.f, [this]() {
            openColorPicker(false);
        }, 0.28f);

        m_color1Preview = CCLayerColor::create(
            g_settings.color1, 25.f, 16.f
        );
        m_color1Preview->setPosition({190.f, 119.f});
        m_mainLayer->addChild(m_color1Preview);

        addLabel("COLOR 2", 53.f, 104.f);

        addButton("PICK", 145.f, 104.f, [this]() {
            openColorPicker(true);
        }, 0.28f);

        m_color2Preview = CCLayerColor::create(
            g_settings.color2, 25.f, 16.f
        );
        m_color2Preview->setPosition({190.f, 96.f});
        m_mainLayer->addChild(m_color2Preview);

        addLabel("TARGET", 75.f, 76.f);

        auto targetState = CCLabelBMFont::create(
            g_settings.useDetail ? "DETAIL" : "BASE",
            "bigFont.fnt"
        );
        targetState->setScale(0.34f);
        targetState->setPosition({125.f, 76.f});
        m_mainLayer->addChild(targetState);

        addButton("SWITCH", 185.f, 76.f, [targetState]() {
            g_settings.useDetail = !g_settings.useDetail;
            targetState->setString(
                g_settings.useDetail ? "DETAIL" : "BASE"
            );
        }, 0.27f);

        addLabel("GRADIENT", 65.f, 53.f);

        auto modeState = CCLabelBMFont::create(
            g_settings.positionMode ? "POSITION" : "ORDER",
            "bigFont.fnt"
        );
        modeState->setScale(0.34f);
        modeState->setPosition({135.f, 53.f});
        m_mainLayer->addChild(modeState);

        addButton("SWITCH", 215.f, 53.f, [modeState]() {
            g_settings.positionMode = !g_settings.positionMode;
            modeState->setString(
                g_settings.positionMode ? "POSITION" : "ORDER"
            );
        }, 0.27f);

        m_status = CCLabelBMFont::create("READY", "bigFont.fnt");
        m_status->setScale(0.30f);
        m_status->setPosition({105.f, 28.f});
        m_mainLayer->addChild(m_status);

        auto menu = CCMenu::create();
        menu->setPosition({230.f, 25.f});

        auto sprite = ButtonSprite::create(
            "APPLY", 65, 0, 0.42f, false,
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
        if (!EditorUI::init(editorLayer)) return false;

        auto buildMode = alpha::editor_tabs::getMode(
            alpha::editor_tabs::Build
        );

        if (!buildMode) {
            log::warn("Geode Art Studio: Build mode not found");
            return true;
        }

        auto tabNode = alpha::editor_tabs::EditorTab::create();
        if (!tabNode) return true;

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

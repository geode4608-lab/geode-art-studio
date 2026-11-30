
#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/ui/ColorPickPopup.hpp>
#include <Geode/ui/SliderNode.hpp>
#include <Geode/ui/TextInput.hpp>
#include <alphalaneous.editortab_api/API.hpp>

#include <utility>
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
    float hue = 30.f;
    float saturation = 20.f;
    float brightness = 20.f;
    float opacity = 20.f;

    ccColor4B color1 = {255, 65, 65, 255};
    ccColor4B color2 = {55, 115, 255, 255};

    bool useDetail = false;
    bool positionMode = false;
    bool useGradient = true;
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

class ObjectBrushPopup : public geode::Popup {
protected:
    CCLabelBMFont* m_status = nullptr;

    std::vector<GameObject*> getSelectedObjects() {
        std::vector<GameObject*> objects;
        auto editor = EditorUI::get();
        if (!editor) return objects;

        if (editor->m_selectedObjects && editor->m_selectedObjects->count() > 0) {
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

        std::vector<GameObject*> uniqueObjects;
        for (auto object : objects) {
            if (object && std::find(
                uniqueObjects.begin(), uniqueObjects.end(), object
            ) == uniqueObjects.end()) {
                uniqueObjects.push_back(object);
            }
        }

        return uniqueObjects;
    }

    void addActionButton(
        const char* text,
        float x,
        std::function<void()> callback
    ) {
        auto menu = CCMenu::create();
        menu->setPosition({x, 82.f});

        auto sprite = ButtonSprite::create(
            text, 90, 0, 0.42f, false,
            "bigFont.fnt", "GJ_button_02.png", 0.f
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

    void saveSelectedSet(std::string const& name) {
        auto editor = EditorUI::get();

        if (!editor || !editor->m_editorLayer) {
            m_status->setString("EDITOR NOT READY");
            return;
        }

        auto objects = getSelectedObjects();

        if (objects.empty()) {
            m_status->setString("SELECT OBJECTS FIRST");
            return;
        }

        std::vector<std::string> serializedObjects;

        for (auto object : objects) {
            auto data = object->getSaveString(editor->m_editorLayer);

            if (!data.empty()) {
                serializedObjects.push_back(std::move(data));
            }
        }

        if (serializedObjects.empty()) {
            m_status->setString("NOTHING TO SAVE");
            return;
        }

        auto names = Mod::get()->getSavedValue<std::vector<std::string>>(
            "brush-set-names",
            {}
        );

        auto it = std::find(names.begin(), names.end(), name);
        size_t index = 0;

        if (it == names.end()) {
            index = names.size();
            names.push_back(name);
        }
        else {
            index = static_cast<size_t>(
                std::distance(names.begin(), it)
            );
        }

        Mod::get()->setSavedValue<std::vector<std::string>>(
            fmt::format("brush-set-data-{}", index),
            serializedObjects
        );

        Mod::get()->setSavedValue<std::vector<std::string>>(
            "brush-set-names",
            names
        );

        m_status->setString(
            fmt::format("SAVED: {}", name).c_str()
        );

        log::info(
            "Allium Plus: saved brush set '{}' with {} objects",
            name,
            serializedObjects.size()
        );
    }

    void promptSaveSet() {
        if (getSelectedObjects().empty()) {
            m_status->setString("SELECT OBJECTS FIRST");
            return;
        }

        auto popup = BrushSetNamePopup::create(
            [this](std::string const& name) {
                saveSelectedSet(name);
            }
        );

        if (popup) popup->show();
    }

    void showSets() {
        auto names = Mod::get()->getSavedValue<std::vector<std::string>>(
            "brush-set-names",
            {}
        );

        if (names.empty()) {
            FLAlertLayer::create(
                "SAVED BRUSH SETS",
                "No brush sets saved yet.",
                "OK"
            )->show();
            return;
        }

        std::string message;

        for (size_t i = 0; i < names.size(); i++) {
            auto objects = Mod::get()->getSavedValue<std::vector<std::string>>(
                fmt::format("brush-set-data-{}", i),
                {}
            );

            message += fmt::format(
                "{}  ({} objects)\n",
                names[i],
                objects.size()
            );
        }

        FLAlertLayer::create(
            "SAVED BRUSH SETS",
            message.c_str(),
            "OK"
        )->show();
    }

    bool init() {
        if (!Popup::init(300.f, 190.f)) return false;

        setTitle("OBJECT BRUSH");

        addActionButton("SAVE SET", 85.f, [this]() {
            promptSaveSet();
        });

        addActionButton("SAVED SETS", 215.f, [this]() {
            showSets();
        });

        m_status = CCLabelBMFont::create("READY", "bigFont.fnt");
        m_status->setScale(0.28f);
        m_status->setPosition({150.f, 38.f});
        m_mainLayer->addChild(m_status);

        return true;
    }

public:
    static ObjectBrushPopup* create() {
        auto ret = new ObjectBrushPopup();

        if (ret->init()) {
            ret->autorelease();
            return ret;
        }

        delete ret;
        return nullptr;
    }
};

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

    void addRangeSlider(
        const char* name,
        float* value,
        float maximum,
        float step,
        float xLabel,
        float xSlider,
        float y,
        std::function<std::string(float)> formatter
    ) {
        auto label = CCLabelBMFont::create("", "bigFont.fnt");
        label->setScale(0.19f);
        label->setAnchorPoint({0.f, 0.5f});
        label->setPosition({xLabel, y});
        m_mainLayer->addChild(label);

        auto update = [label, value, name, formatter]() {
            label->setString(
                fmt::format("{}: {}", name, formatter(*value)).c_str()
            );
        };

        auto slider = geode::SliderNode::create(
            [value, update](geode::SliderNode*, float newValue) {
                *value = newValue;
                update();
            }
        );

        if (!slider) return;

        slider->setMin(0.f);
        slider->setMax(maximum);
        slider->setSnapStep(step);
        slider->setContentSize({88.f, 10.f});
        slider->setPosition({xSlider, y});
        slider->setTouchPriority(kCCMenuHandlerPriority - 1);
        m_mainLayer->addChild(slider);

        slider->setValue(*value);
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

        auto firstHSV = rgbToHSV({
            first.r,
            first.g,
            first.b
        });

        auto secondHSV = rgbToHSV({
            second.r,
            second.g,
            second.b
        });

        if (firstHSV.s <= 0.001f && secondHSV.s > 0.001f) {
            firstHSV.h = secondHSV.h;
        }
        else if (secondHSV.s <= 0.001f && firstHSV.s > 0.001f) {
            secondHSV.h = firstHSV.h;
        }

        float hueDelta = std::fmod(
            secondHSV.h - firstHSV.h + 540.f,
            360.f
        ) - 180.f;

        ArtStudioHSV result;
        result.h = firstHSV.h + hueDelta * t;

        while (result.h < 0.f) result.h += 360.f;
        while (result.h >= 360.f) result.h -= 360.f;

        result.s = std::clamp(
            firstHSV.s + (secondHSV.s - firstHSV.s) * t,
            0.f,
            1.f
        );

        result.v = std::clamp(
            firstHSV.v + (secondHSV.v - firstHSV.v) * t,
            0.f,
            1.f
        );

        float c = result.v * result.s;
        float x = c * (1.f - std::fabs(
            std::fmod(result.h / 60.f, 2.f) - 1.f
        ));
        float m = result.v - c;

        float r = 0.f;
        float g = 0.f;
        float b = 0.f;

        if (result.h < 60.f) {
            r = c; g = x;
        }
        else if (result.h < 120.f) {
            r = x; g = c;
        }
        else if (result.h < 180.f) {
            g = c; b = x;
        }
        else if (result.h < 240.f) {
            g = x; b = c;
        }
        else if (result.h < 300.f) {
            r = x; b = c;
        }
        else {
            r = c; b = x;
        }

        auto toChannel = [m](float value) {
            return static_cast<GLubyte>(std::clamp(
                static_cast<int>(std::lround((value + m) * 255.f)),
                0,
                255
            ));
        };

        return {
            toChannel(r),
            toChannel(g),
            toChannel(b)
        };
    }

    ccColor3B adjustColor(
        ccColor3B color,
        float hueOffset,
        float saturationFactor,
        float brightnessFactor
    ) {
        auto hsv = rgbToHSV(color);

        hsv.h += hueOffset;
        while (hsv.h < 0.f) hsv.h += 360.f;
        while (hsv.h >= 360.f) hsv.h -= 360.f;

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

    void setObjectHSV(
        GJSpriteColor* data,
        ccColor3B targetColor
    ) {
        if (!data) return;

        auto sourceHSV = rgbToHSV(data->m_customColor);
        auto targetHSV = rgbToHSV(targetColor);

        float hueOffset = targetHSV.h - sourceHSV.h;

        while (hueOffset < 0.f) hueOffset += 360.f;
        while (hueOffset >= 360.f) hueOffset -= 360.f;

        data->m_hsv.h = std::fmod(
            data->m_hsv.h + hueOffset + 360.f,
            360.f
        );

        if (sourceHSV.s > 0.001f) {
            float factor = targetHSV.s / sourceHSV.s;

            if (factor <= 2.f) {
                data->m_hsv.s = std::clamp(factor, 0.f, 2.f);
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

        if (sourceHSV.v > 0.001f) {
            float factor = targetHSV.v / sourceHSV.v;

            if (factor <= 2.f) {
                data->m_hsv.v = std::clamp(factor, 0.f, 2.f);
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

        setObjectHSV(data, color);

        data->m_opacity = std::clamp(
            data->m_opacity * opacity,
            0.f,
            1.f
        );

        object->updateHSVState();
        object->saveActiveColors();

        if (g_settings.useDetail) {
            object->updateSecondaryColor(color);
        }
        else {
            object->updateMainColor(color);
        }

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

        {
            std::vector<GameObject*> uniqueObjects;
            uniqueObjects.reserve(objects.size());

            for (auto object : objects) {
                if (object && std::find(
                    uniqueObjects.begin(), uniqueObjects.end(), object
                ) == uniqueObjects.end()) {
                    uniqueObjects.push_back(object);
                }
            }

            objects.swap(uniqueObjects);
        }

        if (g_settings.useGradient && g_settings.positionMode) {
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

        std::uniform_real_distribution<float> hueDist(
            -g_settings.hue, g_settings.hue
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

        float minX = 0.f;
        float maxX = 0.f;

        if (total > 0) {
            minX = objects.front()->getPositionX();
            maxX = minX;

            for (auto object : objects) {
                minX = std::min(minX, object->getPositionX());
                maxX = std::max(maxX, object->getPositionX());
            }
        }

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
                : static_cast<float>(i) / static_cast<float>(total - 1);

            if (g_settings.useGradient && g_settings.positionMode &&
                maxX > minX) {
                t = (object->getPositionX() - minX) / (maxX - minX);
            }

            auto baseColor = g_settings.useGradient
                ? interpolateColor(g_settings.color1, g_settings.color2, t)
                : ccColor3B{
                    g_settings.color1.r,
                    g_settings.color1.g,
                    g_settings.color1.b
                };

            auto finalColor = adjustColor(
                baseColor,
                hueDist(m_random),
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
            "Allium Plus: applied settings to {} objects",
            applied
        );
    }

    bool init() {
        if (!Popup::init(460.f, 300.f)) return false;
        setTitle("OBJECT SETTINGS");

        addRangeSlider(
            "ROTATION", &g_settings.rotation, 180.f, 5.f,
            14.f, 140.f, 252.f,
            [](float v) { return fmt::format("-{:.0f}/+{:.0f}", v, v); }
        );

        addRangeSlider(
            "SCALE", &g_settings.scale, 90.f, 5.f,
            14.f, 140.f, 226.f,
            [](float v) {
                return fmt::format("{:.0f}/{:.0f}%", 100.f - v, 100.f + v);
            }
        );

        addRangeSlider(
            "HUE", &g_settings.hue, 180.f, 5.f,
            14.f, 140.f, 200.f,
            [](float v) { return fmt::format("-{:.0f}/+{:.0f}", v, v); }
        );

        addRangeSlider(
            "SATURATION", &g_settings.saturation, 100.f, 5.f,
            244.f, 370.f, 252.f,
            [](float v) { return fmt::format("-{:.0f}/+{:.0f}%", v, v); }
        );

        addRangeSlider(
            "BRIGHTNESS", &g_settings.brightness, 100.f, 5.f,
            244.f, 370.f, 226.f,
            [](float v) { return fmt::format("-{:.0f}/+{:.0f}%", v, v); }
        );

        addRangeSlider(
            "OPACITY", &g_settings.opacity, 100.f, 5.f,
            244.f, 370.f, 200.f,
            [](float v) { return fmt::format("-{:.0f}/+{:.0f}%", v, v); }
        );

        addLabel("COLOR 1", 52.f, 164.f);
        addButton("PICK", 120.f, 164.f, [this]() {
            openColorPicker(false);
        }, 0.21f);

        m_color1Preview = CCLayerColor::create(
            g_settings.color1, 22.f, 14.f
        );
        m_color1Preview->setPosition({143.f, 157.f});
        m_mainLayer->addChild(m_color1Preview);

        addLabel("COLOR 2", 252.f, 164.f);
        addButton("PICK", 320.f, 164.f, [this]() {
            openColorPicker(true);
        }, 0.21f);

        m_color2Preview = CCLayerColor::create(
            g_settings.color2, 22.f, 14.f
        );
        m_color2Preview->setPosition({343.f, 157.f});
        m_mainLayer->addChild(m_color2Preview);

        addLabel("TARGET", 60.f, 124.f);

        auto targetState = CCLabelBMFont::create(
            g_settings.useDetail ? "DETAIL" : "BASE",
            "bigFont.fnt"
        );
        targetState->setScale(0.27f);
        targetState->setPosition({125.f, 124.f});
        m_mainLayer->addChild(targetState);

        addButton("SWITCH", 185.f, 124.f, [targetState]() {
            g_settings.useDetail = !g_settings.useDetail;
            targetState->setString(
                g_settings.useDetail ? "DETAIL" : "BASE"
            );
        }, 0.20f);

        addLabel("DISTRIBUTION", 245.f, 124.f);

        auto modeState = CCLabelBMFont::create(
            g_settings.positionMode ? "POSITION" : "ORDER",
            "bigFont.fnt"
        );
        modeState->setScale(0.25f);
        modeState->setPosition({345.f, 124.f});
        m_mainLayer->addChild(modeState);

        addButton("SWITCH", 410.f, 124.f, [modeState]() {
            g_settings.positionMode = !g_settings.positionMode;
            modeState->setString(
                g_settings.positionMode ? "POSITION" : "ORDER"
            );
        }, 0.20f);

        addLabel("GRADIENT", 100.f, 88.f);

        auto gradientCheck = CCLabelBMFont::create(
            g_settings.useGradient ? "[x]" : "[ ]",
            "bigFont.fnt"
        );
        gradientCheck->setScale(0.30f);
        gradientCheck->setPosition({165.f, 88.f});
        m_mainLayer->addChild(gradientCheck);

        addButton("TOGGLE", 230.f, 88.f, [gradientCheck]() {
            g_settings.useGradient = !g_settings.useGradient;
            gradientCheck->setString(
                g_settings.useGradient ? "[x]" : "[ ]"
            );
        }, 0.19f);

        m_status = CCLabelBMFont::create("READY", "bigFont.fnt");
        m_status->setScale(0.25f);
        m_status->setPosition({155.f, 35.f});
        m_mainLayer->addChild(m_status);

        auto menu = CCMenu::create();
        menu->setPosition({375.f, 35.f});

        auto sprite = ButtonSprite::create(
            "APPLY", 58, 0, 0.32f, false,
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
            log::warn("Allium Plus: Build mode not found");
            return true;
        }

        // Allium-style compact toolbar.
        std::vector<geode::Ref<CCNode>> buttons;

        auto addToolButton = [&buttons](
            char const* iconName,
            char const* buttonID,
            std::function<void(CCMenuItemSpriteExtra*)> callback
        ) {
            auto background = CCSprite::create(
                "alk.allium/NeutralButton.png"
            );

            auto icon = CCSprite::createWithSpriteFrameName(iconName);

            if (!background || !icon) {
                log::warn(
                    "Allium Plus: failed to load toolbar sprite '{}'",
                    iconName
                );
                return;
            }

            background->setColor(ccc3(155, 220, 255));
            icon->setScale(0.82f);

            background->addChildAtPosition(
                icon,
                Anchor::Center,
                ccp(0.f, 0.f)
            );

            auto button = CCMenuItemExt::createSpriteExtra(
                background,
                [callback](CCMenuItemSpriteExtra* sender) {
                    callback(sender);
                }
            );

            button->setID(buttonID);
            buttons.push_back(button);
        };

        addToolButton(
            "alk.allium/SettingIcon.png",
            "allium-plus-object-settings",
            [](CCMenuItemSpriteExtra*) {
                if (auto popup = ArtStudioPopup::create()) {
                    popup->show();
                }
            }
        );

        addToolButton(
            "alk.allium/BrushIcon.png",
            "allium-plus-object-brush",
            [](CCMenuItemSpriteExtra*) {
                if (auto popup = ObjectBrushPopup::create()) {
                    popup->show();
                }
            }
        );

        auto tabNode = alpha::editor_tabs::EditorTab::create(buttons);

        if (!tabNode) {
            log::warn("Allium Plus: failed to create toolbar tab");
            return true;
        }

        tabNode->setID("allium-plus-tab-bar");

        auto icon = geode::Label::create("AP", "bigFont.fnt");

        buildMode->createTab(
            "allium-plus-tab",
            tabNode,
            icon,
            100
        );

        log::info("Allium Plus compact toolbar initialized!");
        return true;
    }
};

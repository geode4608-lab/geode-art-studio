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
#include <sstream>
#include <map>
#include <set>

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

static std::vector<std::string> g_brushSetNames;
static std::vector<std::string> g_brushSetData;
static std::vector<int> g_brushSetLinks;

// Каждый элемент этого массива — отдельный отпечаток кисти.
// Связанные объекты находятся внутри одного отпечатка.
static std::vector<std::vector<size_t>> g_brushStampGroups;

static int g_brushSelectedSet = -1;
static bool g_brushRandomMode = false;
static bool g_brushActive = false;
static size_t g_brushSequentialIndex = 0;
static std::mt19937 g_brushRandom{std::random_device{}()};

static CCSprite* g_brushButtonBackground = nullptr;
static CCDrawNode* g_brushPreviewNode = nullptr;
static bool g_layoutBrushActive = false;
static CCSprite* g_layoutBrushButtonBackground = nullptr;
static std::string g_layoutBlockTemplate;
static std::string g_layoutSlopeTemplate;
static float g_layoutSlopeBaseRotation = 0.f;

static void updateLayoutBrushButtonVisual() {
    if (!g_layoutBrushButtonBackground) return;
    g_layoutBrushButtonBackground->setColor(
        g_layoutBrushActive ? ccc3(75, 75, 75) : ccc3(155, 220, 255)
    );
}

static void loadLayoutBrushTemplates() {
    g_layoutBlockTemplate = Mod::get()->getSavedValue<std::string>("layout-brush-block-template", "");
    g_layoutSlopeTemplate = Mod::get()->getSavedValue<std::string>("layout-brush-slope-template", "");
    g_layoutSlopeBaseRotation = Mod::get()->getSavedValue<float>("layout-brush-slope-rotation", 0.f);
}

struct BrushBounds {
    float width = 30.f;
    float height = 30.f;

    // Смещение центра прямоугольника относительно объекта.
    float offsetX = 0.f;
    float offsetY = 0.f;

    // Положение объекта относительно якоря связанной группы.
    float relativeX = 0.f;
    float relativeY = 0.f;
};

static std::vector<BrushBounds> g_brushSetBounds;

static void updateBrushButtonVisual() {
    if (!g_brushButtonBackground) return;

    g_brushButtonBackground->setColor(
        g_brushActive
            ? ccc3(75, 75, 75)
            : ccc3(155, 220, 255)
    );
}

static void clearGlobalBrushPreview() {
    if (g_brushPreviewNode) {
        g_brushPreviewNode->clear();
    }
}

static void rebuildBrushStampGroups() {
    g_brushStampGroups.clear();

    std::map<int, size_t> linkedGroupIndexes;

    for (size_t i = 0; i < g_brushSetData.size(); i++) {
        int linkedID = 0;

        if (i < g_brushSetLinks.size()) {
            linkedID = g_brushSetLinks[i];
        }

        // Объекты без Link Controls остаются отдельными отпечатками.
        if (linkedID <= 0) {
            g_brushStampGroups.push_back({i});
            continue;
        }

        auto found = linkedGroupIndexes.find(linkedID);

        if (found == linkedGroupIndexes.end()) {
            size_t newIndex = g_brushStampGroups.size();

            g_brushStampGroups.push_back({i});
            linkedGroupIndexes[linkedID] = newIndex;
        }
        else {
            g_brushStampGroups[found->second].push_back(i);
        }
    }
}

static void loadBrushSetNames() {
    g_brushSetNames = Mod::get()->getSavedValue<std::vector<std::string>>(
        "brush-set-names", {}
    );

    if (g_brushSetNames.empty()) {
        g_brushSelectedSet = -1;
        g_brushSetData.clear();
        g_brushSetLinks.clear();
        g_brushSetBounds.clear();
        g_brushStampGroups.clear();
        return;
    }

    if (g_brushSelectedSet < 0 ||
        g_brushSelectedSet >= static_cast<int>(g_brushSetNames.size())) {
        g_brushSelectedSet = 0;
    }
}

static bool loadSelectedBrushSet() {
    loadBrushSetNames();

    if (g_brushSelectedSet < 0 ||
        g_brushSelectedSet >= static_cast<int>(g_brushSetNames.size())) {
        g_brushSetData.clear();
        g_brushSetLinks.clear();
        g_brushSetBounds.clear();
        g_brushStampGroups.clear();
        return false;
    }

    g_brushSetData = Mod::get()->getSavedValue<std::vector<std::string>>(
        fmt::format("brush-set-data-{}", g_brushSelectedSet), {}
    );

    auto savedBounds =
        Mod::get()->getSavedValue<std::vector<std::string>>(
            fmt::format("brush-set-bounds-{}", g_brushSelectedSet), {}
        );

    auto savedLinks =
        Mod::get()->getSavedValue<std::vector<std::string>>(
            fmt::format("brush-set-links-{}", g_brushSelectedSet), {}
        );

    g_brushSetBounds.clear();
    g_brushSetLinks.clear();

    for (auto const& saved : savedBounds) {
        BrushBounds bounds;

        std::stringstream stream(saved);
        std::string part;
        std::vector<float> values;

        while (std::getline(stream, part, ',')) {
            try {
                values.push_back(std::stof(part));
            }
            catch (...) {
                values.push_back(0.f);
            }
        }

        if (values.size() >= 4) {
            bounds.width = std::max(1.f, values[0]);
            bounds.height = std::max(1.f, values[1]);
            bounds.offsetX = values[2];
            bounds.offsetY = values[3];
        }

        // Новые значения относительного положения.
        // Старые Brush Sets автоматически получают нулевые смещения.
        if (values.size() >= 6) {
            bounds.relativeX = values[4];
            bounds.relativeY = values[5];
        }

        g_brushSetBounds.push_back(bounds);
    }

    for (auto const& saved : savedLinks) {
        try {
            g_brushSetLinks.push_back(std::stoi(saved));
        }
        catch (...) {
            g_brushSetLinks.push_back(0);
        }
    }

    while (g_brushSetBounds.size() < g_brushSetData.size()) {
        g_brushSetBounds.push_back(BrushBounds{});
    }

    if (g_brushSetBounds.size() > g_brushSetData.size()) {
        g_brushSetBounds.resize(g_brushSetData.size());
    }

    // Совместимость с наборами, созданными до добавления Link Controls.
    while (g_brushSetLinks.size() < g_brushSetData.size()) {
        g_brushSetLinks.push_back(0);
    }

    if (g_brushSetLinks.size() > g_brushSetData.size()) {
        g_brushSetLinks.resize(g_brushSetData.size());
    }

    rebuildBrushStampGroups();

    g_brushSequentialIndex = 0;

    return !g_brushSetData.empty();
}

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

static std::string normalizeBrushObject(std::string const& source) {
    std::vector<std::string> parts;
    std::stringstream stream(source);
    std::string part;

    while (std::getline(stream, part, ',')) {
        parts.push_back(part);
    }

    for (size_t i = 0; i + 1 < parts.size(); i += 2) {
        if (parts[i] == "2" || parts[i] == "3") {
            parts[i + 1] = "0";
        }

        // Link Controls: сбрасываем старую связь.
        // Новая будет создана после установки отпечатка.
        else if (parts[i] == "108") {
            parts[i + 1] = "0";
        }
    }

    std::string result;

    for (size_t i = 0; i < parts.size(); ++i) {
        if (i) result += ",";
        result += parts[i];
    }

    return result;
}

static std::string setLayoutObjectRotation(std::string const& source, float rotation) {
    std::vector<std::string> parts;
    std::stringstream stream(source);
    std::string part;
    while (std::getline(stream, part, ',')) parts.push_back(part);
    bool foundRotation = false;
    for (size_t i = 0; i + 1 < parts.size(); i += 2) {
        if (parts[i] == "6") {
            parts[i + 1] = fmt::format("{:.3f}", rotation);
            foundRotation = true;
        }
    }
    if (!foundRotation) {
        parts.push_back("6");
        parts.push_back(fmt::format("{:.3f}", rotation));
    }
    std::string result;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i) result += ",";
        result += parts[i];
    }
    return result;
}

static std::string setBrushObjectPosition(
    std::string const& source,
    cocos2d::CCPoint position
) {
    std::vector<std::string> parts;
    std::stringstream stream(source);
    std::string part;

    while (std::getline(stream, part, ',')) {
        parts.push_back(part);
    }

    for (size_t i = 0; i + 1 < parts.size(); i += 2) {
        if (parts[i] == "2") {
            parts[i + 1] = fmt::format("{:.3f}", position.x);
        }
        else if (parts[i] == "3") {
            parts[i + 1] = fmt::format("{:.3f}", position.y);
        }
    }

    std::string result;

    for (size_t i = 0; i < parts.size(); ++i) {
        if (i) result += ",";
        result += parts[i];
    }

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
    CCLabelBMFont* m_setLabel = nullptr;

    bool m_deleteArmed = false;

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
        menu->setPosition({x, 188.f});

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

        // Сначала определяем исходные позиции якорей групп.
        std::map<int, cocos2d::CCPoint> linkedAnchors;

        for (auto object : objects) {
            if (!object) continue;

            int linkedID = object->m_linkedGroup;

            if (linkedID > 0 &&
                linkedAnchors.find(linkedID) == linkedAnchors.end()) {
                linkedAnchors[linkedID] = object->getPosition();
            }
        }

        std::vector<std::string> serializedObjects;
        std::vector<std::string> serializedBounds;
        std::vector<std::string> serializedLinks;

        for (auto object : objects) {
            if (!object) continue;

            auto data = object->getSaveString(editor->m_editorLayer);

            if (data.empty()) continue;

            serializedObjects.push_back(normalizeBrushObject(data));

            int linkedID = object->m_linkedGroup;

            serializedLinks.push_back(
                std::to_string(linkedID)
            );

            auto rect = object->getObjectRect();

            float width = std::max(1.f, rect.size.width);
            float height = std::max(1.f, rect.size.height);

            float offsetX =
                rect.origin.x + rect.size.width * 0.5f -
                object->getPositionX();

            float offsetY =
                rect.origin.y + rect.size.height * 0.5f -
                object->getPositionY();

            float relativeX = 0.f;
            float relativeY = 0.f;

            // Запоминаем положение объекта относительно первого
            // объекта его связанной группы.
            if (linkedID > 0) {
                auto anchor = linkedAnchors[linkedID];

                relativeX = object->getPositionX() - anchor.x;
                relativeY = object->getPositionY() - anchor.y;
            }

            serializedBounds.push_back(fmt::format(
                "{},{},{},{},{},{}",
                width,
                height,
                offsetX,
                offsetY,
                relativeX,
                relativeY
            ));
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
            fmt::format("brush-set-bounds-{}", index),
            serializedBounds
        );

        Mod::get()->setSavedValue<std::vector<std::string>>(
            fmt::format("brush-set-links-{}", index),
            serializedLinks
        );

        Mod::get()->setSavedValue<std::vector<std::string>>(
            "brush-set-names",
            names
        );

        g_brushSetNames = names;
        g_brushSelectedSet = static_cast<int>(index);
        loadSelectedBrushSet();

        updateSetLabel(m_setLabel);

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

    void deleteSelectedSet() {
        loadBrushSetNames();

        if (g_brushSelectedSet < 0 ||
            g_brushSelectedSet >= static_cast<int>(g_brushSetNames.size())) {
            m_status->setString("NO SET TO DELETE");
            return;
        }

        auto names = g_brushSetNames;
        size_t deletedIndex = static_cast<size_t>(g_brushSelectedSet);

        if (g_brushActive) {
            g_brushActive = false;
            updateBrushButtonVisual();
            clearGlobalBrushPreview();
        }

        // Сдвигаем данные следующих наборов.
        for (size_t i = deletedIndex; i + 1 < names.size(); i++) {
            auto nextData =
                Mod::get()->getSavedValue<std::vector<std::string>>(
                    fmt::format("brush-set-data-{}", i + 1),
                    {}
                );

            auto nextBounds =
                Mod::get()->getSavedValue<std::vector<std::string>>(
                    fmt::format("brush-set-bounds-{}", i + 1),
                    {}
                );

            auto nextLinks =
                Mod::get()->getSavedValue<std::vector<std::string>>(
                    fmt::format("brush-set-links-{}", i + 1),
                    {}
                );

            Mod::get()->setSavedValue<std::vector<std::string>>(
                fmt::format("brush-set-data-{}", i),
                nextData
            );

            Mod::get()->setSavedValue<std::vector<std::string>>(
                fmt::format("brush-set-bounds-{}", i),
                nextBounds
            );

            Mod::get()->setSavedValue<std::vector<std::string>>(
                fmt::format("brush-set-links-{}", i),
                nextLinks
            );
        }

        size_t lastIndex = names.size() - 1;

        Mod::get()->setSavedValue<std::vector<std::string>>(
            fmt::format("brush-set-data-{}", lastIndex),
            {}
        );

        Mod::get()->setSavedValue<std::vector<std::string>>(
            fmt::format("brush-set-bounds-{}", lastIndex),
            {}
        );

        Mod::get()->setSavedValue<std::vector<std::string>>(
            fmt::format("brush-set-links-{}", lastIndex),
            {}
        );

        names.erase(names.begin() + deletedIndex);

        Mod::get()->setSavedValue<std::vector<std::string>>(
            "brush-set-names",
            names
        );

        g_brushSetNames = names;

        if (names.empty()) {
            g_brushSelectedSet = -1;
        }
        else {
            g_brushSelectedSet = std::min(
                static_cast<int>(deletedIndex),
                static_cast<int>(names.size()) - 1
            );
        }

        loadSelectedBrushSet();
        updateSetLabel(m_setLabel);

        m_status->setString("BRUSH SET DELETED");

        log::info("Allium Plus: deleted brush set");
    }

    void updateSetLabel(CCLabelBMFont* label) {
        loadBrushSetNames();

        if (!label) return;

        if (g_brushSelectedSet < 0 ||
            g_brushSelectedSet >= static_cast<int>(g_brushSetNames.size())) {
            label->setString("NO SET SELECTED");
            return;
        }

        label->setString(g_brushSetNames[g_brushSelectedSet].c_str());
    }

    bool init() {
        if (!Popup::init(340.f, 230.f)) return false;

        setTitle("OBJECT BRUSH");

        addActionButton("SAVE SET", 95.f, [this]() {
            promptSaveSet();
        });

        addActionButton("SAVED SETS", 245.f, [this]() {
            showSets();
        });

        auto setTitle = CCLabelBMFont::create("BRUSH SET", "bigFont.fnt");
        setTitle->setScale(0.27f);
        setTitle->setPosition({170.f, 145.f});
        m_mainLayer->addChild(setTitle);

        m_setLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_setLabel->setScale(0.34f);
        m_setLabel->setPosition({170.f, 119.f});
        m_mainLayer->addChild(m_setLabel);
        updateSetLabel(m_setLabel);

        auto makeSmallButton = [this](
            const char* text,
            float x,
            float y,
            std::function<void()> callback
        ) {
            auto menu = CCMenu::create();
            menu->setPosition({x, y});

            auto sprite = ButtonSprite::create(
                text, 48, 0, 0.30f, false,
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
        };

        makeSmallButton("PREV", 75.f, 85.f, [this]() {
            m_deleteArmed = false;
            loadBrushSetNames();

            if (g_brushSetNames.empty()) return;

            g_brushSelectedSet =
                (g_brushSelectedSet - 1 +
                 static_cast<int>(g_brushSetNames.size())) %
                static_cast<int>(g_brushSetNames.size());

            loadSelectedBrushSet();
            updateSetLabel(m_setLabel);
        });

        makeSmallButton("NEXT", 265.f, 85.f, [this]() {
            m_deleteArmed = false;
            loadBrushSetNames();

            if (g_brushSetNames.empty()) return;

            g_brushSelectedSet =
                (g_brushSelectedSet + 1) %
                static_cast<int>(g_brushSetNames.size());

            loadSelectedBrushSet();
            updateSetLabel(m_setLabel);
        });

        auto modeLabel = CCLabelBMFont::create(
            g_brushRandomMode ? "RANDOM" : "SEQUENTIAL",
            "bigFont.fnt"
        );

        modeLabel->setScale(0.30f);
        modeLabel->setPosition({170.f, 85.f});
        m_mainLayer->addChild(modeLabel);

        makeSmallButton("MODE", 170.f, 55.f, [this, modeLabel]() {
            m_deleteArmed = false;
            g_brushRandomMode = !g_brushRandomMode;

            modeLabel->setString(
                g_brushRandomMode ? "RANDOM" : "SEQUENTIAL"
            );
        });

        makeSmallButton("DELETE", 250.f, 28.f, [this]() {
            if (!m_deleteArmed) {
                m_deleteArmed = true;
                m_status->setString("TAP DELETE AGAIN");
                return;
            }

            m_deleteArmed = false;
            deleteSelectedSet();
        });

        m_status = CCLabelBMFont::create(
            g_brushActive ? "BRUSH ACTIVE" : "READY",
            "bigFont.fnt"
        );

        m_status->setScale(0.25f);
        m_status->setPosition({95.f, 28.f});
        m_mainLayer->addChild(m_status);

        m_status->setString(
            g_brushActive ? "BRUSH ACTIVE" : "TAP BRUSH BUTTON TO PAINT"
        );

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

class LayoutBrushPopup : public geode::Popup {
protected:
    CCLabelBMFont* m_blockState = nullptr;
    CCLabelBMFont* m_slopeState = nullptr;
    CCLabelBMFont* m_status = nullptr;

    std::vector<GameObject*> getSelectedObjects() {
        std::vector<GameObject*> objects;
        auto editor = EditorUI::get();
        if (!editor) return objects;
        if (editor->m_selectedObjects && editor->m_selectedObjects->count() > 0) {
            for (int i = 0; i < editor->m_selectedObjects->count(); i++) {
                auto object = static_cast<GameObject*>(editor->m_selectedObjects->objectAtIndex(i));
                if (object) objects.push_back(object);
            }
        }
        else if (editor->m_selectedObject) objects.push_back(editor->m_selectedObject);
        return objects;
    }

    void updateStates() {
        if (m_blockState) m_blockState->setString(g_layoutBlockTemplate.empty() ? "NOT SET" : "SET");
        if (m_slopeState) m_slopeState->setString(g_layoutSlopeTemplate.empty() ? "NOT SET" : "SET");
    }

    void captureTemplate(bool slope) {
        auto editor = EditorUI::get();
        if (!editor || !editor->m_editorLayer) {
            m_status->setString("EDITOR NOT READY");
            return;
        }
        auto objects = getSelectedObjects();
        if (objects.empty()) {
            m_status->setString("SELECT ONE OBJECT FIRST");
            return;
        }
        auto object = objects.front();
        auto data = object->getSaveString(editor->m_editorLayer);
        if (data.empty()) {
            m_status->setString("COULD NOT READ OBJECT");
            return;
        }
        data = normalizeBrushObject(data);
        if (slope) {
            g_layoutSlopeTemplate = data;
            g_layoutSlopeBaseRotation = object->getRotation();
            Mod::get()->setSavedValue<std::string>("layout-brush-slope-template", g_layoutSlopeTemplate);
            Mod::get()->setSavedValue<float>("layout-brush-slope-rotation", g_layoutSlopeBaseRotation);
            m_status->setString("SLOPE TEMPLATE SAVED");
        }
        else {
            g_layoutBlockTemplate = data;
            Mod::get()->setSavedValue<std::string>("layout-brush-block-template", g_layoutBlockTemplate);
            m_status->setString("BLOCK TEMPLATE SAVED");
        }
        updateStates();
    }

    void addButton(const char* text, float x, float y, std::function<void()> callback) {
        auto menu = CCMenu::create();
        menu->setPosition({x, y});
        auto sprite = ButtonSprite::create(text, 92, 0, 0.38f, false, "bigFont.fnt", "GJ_button_01.png", 0.f);
        auto item = CCMenuItemExt::createSpriteExtra(sprite, [callback](CCMenuItemSpriteExtra*) { callback(); });
        menu->addChild(item);
        m_mainLayer->addChild(menu);
    }

    bool init() {
        if (!Popup::init(340.f, 220.f)) return false;
        setTitle("LAYOUT BRUSH SETTINGS");
        loadLayoutBrushTemplates();

        auto blockLabel = CCLabelBMFont::create("BLOCK TEMPLATE", "bigFont.fnt");
        blockLabel->setScale(0.32f);
        blockLabel->setPosition({105.f, 160.f});
        m_mainLayer->addChild(blockLabel);
        m_blockState = CCLabelBMFont::create("", "bigFont.fnt");
        m_blockState->setScale(0.27f);
        m_blockState->setPosition({255.f, 160.f});
        m_mainLayer->addChild(m_blockState);
        addButton("SET BLOCK", 170.f, 130.f, [this]() { captureTemplate(false); });

        auto slopeLabel = CCLabelBMFont::create("SLOPE TEMPLATE", "bigFont.fnt");
        slopeLabel->setScale(0.32f);
        slopeLabel->setPosition({105.f, 88.f});
        m_mainLayer->addChild(slopeLabel);
        m_slopeState = CCLabelBMFont::create("", "bigFont.fnt");
        m_slopeState->setScale(0.27f);
        m_slopeState->setPosition({255.f, 88.f});
        m_mainLayer->addChild(m_slopeState);
        addButton("SET SLOPE", 170.f, 58.f, [this]() { captureTemplate(true); });

        m_status = CCLabelBMFont::create("SELECT OBJECTS IN EDITOR", "bigFont.fnt");
        m_status->setScale(0.23f);
        m_status->setPosition({170.f, 25.f});
        m_mainLayer->addChild(m_status);
        updateStates();
        return true;
    }

public:
    static LayoutBrushPopup* create() {
        auto ret = new LayoutBrushPopup();
        if (ret->init()) { ret->autorelease(); return ret; }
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
        float m = result.v - c;        float r = 0.f;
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
        }        else if (hsv.h < 180.f) {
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
    struct Fields {
        int m_brushTouchID = -1;
        int m_brushLastCellX = 0;
        int m_brushLastCellY = 0;
        bool m_brushHasLastCell = false;
        int m_layoutLastCellX = 0;
        int m_layoutLastCellY = 0;
        bool m_layoutHasLastCell = false;
        cocos2d::CCPoint m_layoutLastRawPoint = cocos2d::CCPointZero;
        std::set<std::pair<int, int>> m_layoutPaintedCells;

        CCDrawNode* m_brushPreviewNode = nullptr;

        geode::Ref<CCArray> m_savedSelection = nullptr;
    };

    void captureTabSelection() {
        auto saved = CCArray::create();
        if (!saved) return;

        auto addUnique = [saved](GameObject* object) {
            if (!object) return;

            if (saved->indexOfObject(object) == UINT_MAX) {
                saved->addObject(object);
            }
        };

        if (m_selectedObject) {
            addUnique(m_selectedObject);
        }

        if (m_selectedObjects) {
            for (int i = 0; i < m_selectedObjects->count(); i++) {
                auto object = static_cast<GameObject*>(
                    m_selectedObjects->objectAtIndex(i)
                );

                addUnique(object);
            }
        }

        m_fields->m_savedSelection = saved;
    }

    void restoreTabSelection() {
        auto saved = m_fields->m_savedSelection;

        if (!saved || saved->count() == 0) return;
        if (!m_editorLayer || !m_editorLayer->m_objectLayer) return;

        auto validObjects = CCArray::create();
        if (!validObjects) return;

        for (int i = 0; i < saved->count(); i++) {
            auto object = static_cast<GameObject*>(
                saved->objectAtIndex(i)
            );

            if (!object) continue;

            if (object->getParent() != m_editorLayer->m_objectLayer) {
                continue;
            }

            validObjects->addObject(object);
        }

        if (validObjects->count() > 0) {
            this->changeSelectedObjects(validObjects, true);
        }
    }

    void drawBrushPreview(
        cocos2d::CCPoint snappedPosition,
        size_t selected
    ) {
        if (!m_fields->m_brushPreviewNode) return;
        if (selected >= g_brushStampGroups.size()) return;

        auto preview = m_fields->m_brushPreviewNode;
        preview->clear();

        auto const& stamp = g_brushStampGroups[selected];

        auto outlineColor = ccc4f(0.15f, 0.85f, 1.f, 0.95f);

        // Отображаем контуры всех объектов отпечатка.
        for (auto objectIndex : stamp) {
            if (objectIndex >= g_brushSetBounds.size()) continue;

            auto const& bounds = g_brushSetBounds[objectIndex];

            float centerX =
                snappedPosition.x +
                bounds.relativeX +
                bounds.offsetX;

            float centerY =
                snappedPosition.y +
                bounds.relativeY +
                bounds.offsetY;

            float halfWidth = bounds.width * 0.5f;
            float halfHeight = bounds.height * 0.5f;

            CCPoint points[4] = {
                ccp(centerX - halfWidth, centerY - halfHeight),
                ccp(centerX + halfWidth, centerY - halfHeight),
                ccp(centerX + halfWidth, centerY + halfHeight),
                ccp(centerX - halfWidth, centerY + halfHeight)
            };

            for (int i = 0; i < 4; i++) {
                preview->drawSegment(
                    points[i],
                    points[(i + 1) % 4],
                    1.5f,
                    outlineColor
                );
            }
        }
    }

    void clearBrushPreview() {
        if (m_fields->m_brushPreviewNode) {
            m_fields->m_brushPreviewNode->clear();
        }
    }

    void stampBrushCell(cocos2d::CCPoint snappedPosition) {
        if (!g_brushActive || g_brushSetData.empty()) return;
        if (g_brushStampGroups.empty()) return;

        if (!m_editorLayer || !m_editorLayer->m_objectLayer) return;
        if (!m_editorLayer->m_drawGridLayer) return;

        size_t selected = 0;

        if (g_brushRandomMode) {
            std::uniform_int_distribution<size_t> pick(
                0,
                g_brushStampGroups.size() - 1
            );

            selected = pick(g_brushRandom);
        }
        else {
            selected =
                g_brushSequentialIndex % g_brushStampGroups.size();

            g_brushSequentialIndex++;
        }

        auto const& stamp = g_brushStampGroups[selected];

        if (stamp.empty()) return;

        // Фантом отображает весь отпечаток связанной группы.
        drawBrushPreview(snappedPosition, selected);

        float gridSize = m_editorLayer->m_drawGridLayer->m_gridSize;
        if (gridSize <= 0.f) return;

        // Якорь смещается вниз на три клетки и проходит
        // через штатную функцию привязки к сетке.
        auto anchorPosition = this->getGridSnappedPos(
            ccp(
                snappedPosition.x,
                snappedPosition.y - gridSize * 3.f
            )
        );

        // Передаём все объекты одного отпечатка за один вызов.
        // Это позволяет сохранить их взаимное расположение.
        std::string objectData;

        for (auto objectIndex : stamp) {
            if (objectIndex >= g_brushSetData.size()) continue;
            if (objectIndex >= g_brushSetBounds.size()) continue;

            auto const& bounds = g_brushSetBounds[objectIndex];

            auto objectPosition = ccp(
                anchorPosition.x + bounds.relativeX,
                anchorPosition.y + bounds.relativeY
            );

            objectData += setBrushObjectPosition(
                g_brushSetData[objectIndex],
                objectPosition
            );

            objectData += ";";
        }

        if (objectData.empty()) return;

        // Запоминаем текущее выделение, чтобы не спутать его
        // с объектами, которые будут созданы кисточкой.
        std::vector<GameObject*> oldSelection;

        if (m_selectedObjects) {
            for (int i = 0; i < m_selectedObjects->count(); i++) {
                auto object = static_cast<GameObject*>(
                    m_selectedObjects->objectAtIndex(i)
                );

                if (object) oldSelection.push_back(object);
            }
        }

        if (m_selectedObject &&
            std::find(
                oldSelection.begin(),
                oldSelection.end(),
                m_selectedObject
            ) == oldSelection.end()) {
            oldSelection.push_back(m_selectedObject);
        }

        // Устанавливаем весь отпечаток одной операцией.
        this->pasteObjects(objectData, false, false);

        // После вставки Geometry Dash выделяет созданные объекты.
        std::vector<GameObject*> pastedObjects;

        if (m_selectedObjects) {
            for (int i = 0; i < m_selectedObjects->count(); i++) {
                auto object = static_cast<GameObject*>(
                    m_selectedObjects->objectAtIndex(i)
                );

                if (!object) continue;

                if (std::find(
                    oldSelection.begin(),
                    oldSelection.end(),
                    object
                ) != oldSelection.end()) {
                    continue;
                }

                if (std::find(
                    pastedObjects.begin(),
                    pastedObjects.end(),
                    object
                ) == pastedObjects.end()) {
                    pastedObjects.push_back(object);
                }
            }
        }

        if (pastedObjects.empty() && m_selectedObject) {
            if (std::find(
                oldSelection.begin(),
                oldSelection.end(),
                m_selectedObject
            ) == oldSelection.end()) {
                pastedObjects.push_back(m_selectedObject);
            }
        }

        // Создаём новую Link Controls-группу для каждого отпечатка.
        // Старый ID был сброшен в сохранённых данных, поэтому
        // новая группа не должна затрагивать исходные объекты.
        if (stamp.size() > 1) {
            if (pastedObjects.size() == stamp.size()) {
                auto linkedObjects = CCArray::create();

                for (auto object : pastedObjects) {
                    if (object) {
                        linkedObjects->addObject(object);
                    }
                }

                if (linkedObjects->count() > 1) {
                    m_editorLayer->groupStickyObjects(linkedObjects);

                    log::info(
                        "Allium Plus: restored Link Controls for {} objects",
                        linkedObjects->count()
                    );
                }
            }
            else {
                log::warn(
                    "Allium Plus: could not restore Link Controls. "
                    "Expected {} pasted objects, found {}",
                    stamp.size(),
                    pastedObjects.size()
                );
            }
        }
    }

    void paintAtTouch(
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        if (!m_editorLayer ||
            !m_editorLayer->m_objectLayer ||
            !m_editorLayer->m_drawGridLayer) {
            return;
        }

        auto glPoint = CCDirector::get()->convertToGL(
            touch->getLocationInView()
        );

        auto editorWorld = this->convertToWorldSpace(glPoint);

        auto objectPoint =
            m_editorLayer->m_objectLayer->convertToNodeSpace(editorWorld);

        auto snapped = this->getGridSnappedPos(objectPoint);

        float gridSize = m_editorLayer->m_drawGridLayer->m_gridSize;
        if (gridSize <= 0.f) return;

        int cellX = static_cast<int>(
            std::lround((snapped.x - gridSize * 0.5f) / gridSize)
        );

        int cellY = static_cast<int>(
            std::lround((snapped.y - gridSize * 0.5f) / gridSize)
        );

        if (!m_fields->m_brushHasLastCell) {
            stampBrushCell(snapped);

            m_fields->m_brushLastCellX = cellX;
            m_fields->m_brushLastCellY = cellY;
            m_fields->m_brushHasLastCell = true;
            return;
        }

        int x0 = m_fields->m_brushLastCellX;
        int y0 = m_fields->m_brushLastCellY;
        int x1 = cellX;
        int y1 = cellY;

        int dx = std::abs(x1 - x0);
        int sx = x0 < x1 ? 1 : -1;
        int dy = -std::abs(y1 - y0);
        int sy = y0 < y1 ? 1 : -1;
        int error = dx + dy;

        while (x0 != x1 || y0 != y1) {
            int twiceError = 2 * error;

            if (twiceError >= dy) {
                error += dy;
                x0 += sx;
            }

            if (twiceError <= dx) {
                error += dx;
                y0 += sy;
            }

            auto cellPosition = ccp(
                (static_cast<float>(x0) + 0.5f) * gridSize,
                (static_cast<float>(y0) + 0.5f) * gridSize
            );

            stampBrushCell(this->getGridSnappedPos(cellPosition));
        }

        m_fields->m_brushLastCellX = cellX;
        m_fields->m_brushLastCellY = cellY;
    }

    void addLayoutCellToBatch(std::string& objectData, int cellX, int cellY, int directionX, int directionY, float gridSize) {
        auto cell = std::make_pair(cellX, cellY);
        if (!m_fields->m_layoutPaintedCells.insert(cell).second) return;
        bool diagonal = directionX != 0 && directionY != 0;
        std::string const& source = diagonal ? g_layoutSlopeTemplate : g_layoutBlockTemplate;

        if (source.empty() && diagonal) {
            if (!g_layoutBlockTemplate.empty()) {
                auto pos = ccp((cellX + 0.5f) * gridSize, (cellY + 0.5f) * gridSize);
                objectData += setBrushObjectPosition(g_layoutBlockTemplate, pos) + ";";
            }
            return;
        }
        if (source.empty()) return;

        auto pos = ccp((cellX + 0.5f) * gridSize, (cellY + 0.5f) * gridSize);
        auto object = setBrushObjectPosition(source, pos);
        if (diagonal) {
            float turn = 0.f;
            if (directionX < 0 && directionY > 0) turn = 90.f;
            else if (directionX < 0 && directionY < 0) turn = 180.f;
            else if (directionX > 0 && directionY < 0) turn = 270.f;
            object = setLayoutObjectRotation(object, std::fmod(g_layoutSlopeBaseRotation + turn + 360.f, 360.f));
        }
        objectData += object + ";";
    }

    void paintLayoutAtTouch(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) {
        if (!m_editorLayer || !m_editorLayer->m_objectLayer || !m_editorLayer->m_drawGridLayer) return;

        float gridSize = m_editorLayer->m_drawGridLayer->m_gridSize;
        if (gridSize <= 0.f) return;

        auto glPoint = CCDirector::get()->convertToGL(touch->getLocationInView());
        auto editorWorld = this->convertToWorldSpace(glPoint);
        auto objectPoint = m_editorLayer->m_objectLayer->convertToNodeSpace(editorWorld);
        auto snapped = this->getGridSnappedPos(objectPoint);

        int cellX = static_cast<int>(std::lround((snapped.x - gridSize * 0.5f) / gridSize));
        int cellY = static_cast<int>(std::lround((snapped.y - gridSize * 0.5f) / gridSize));

        std::string objectData;

        if (!m_fields->m_layoutHasLastCell) {
            addLayoutCellToBatch(objectData, cellX, cellY, 0, 0, gridSize);

            m_fields->m_layoutLastCellX = cellX;
            m_fields->m_layoutLastCellY = cellY;
            m_fields->m_layoutLastRawPoint = objectPoint;
            m_fields->m_layoutHasLastCell = true;
        }
        else {
            int x0 = m_fields->m_layoutLastCellX;
            int y0 = m_fields->m_layoutLastCellY;
            int x1 = cellX;
            int y1 = cellY;

            // Если палец ещё находится в той же клетке, не меняем
            // опорную точку. Так небольшие движения накапливаются,
            // и направление определяется по реальному участку линии.
            if (x0 == x1 && y0 == y1) {
                return;
            }

            float rawDX = objectPoint.x - m_fields->m_layoutLastRawPoint.x;
            float rawDY = objectPoint.y - m_fields->m_layoutLastRawPoint.y;

            float absDX = std::fabs(rawDX);
            float absDY = std::fabs(rawDY);
            float dominant = std::max(absDX, absDY);
            float minor = std::min(absDX, absDY);

            // Старый код проверял каждый отдельный шаг Брезенхэма.
            // Поэтому на наклонной линии почти все шаги, где менялась
            // только одна координата, ошибочно становились блоками.
            //
            // Теперь направление определяется по всему участку между
            // двумя соседними клетками, используя непрерывные координаты
            // пальца. Небольшой допуск позволяет рисовать диагонали,
            // которые не совпадают идеально с углом 45 градусов.
            bool segmentIsDiagonal =
                dominant > gridSize * 0.02f &&
                minor > gridSize * 0.015f &&
                minor >= dominant * 0.06f;

            int directionX = segmentIsDiagonal
                ? (rawDX > 0.f ? 1 : -1)
                : 0;

            int directionY = segmentIsDiagonal
                ? (rawDY > 0.f ? 1 : -1)
                : 0;

            int dx = std::abs(x1 - x0);
            int sx = x0 < x1 ? 1 : -1;
            int dy = -std::abs(y1 - y0);
            int sy = y0 < y1 ? 1 : -1;
            int error = dx + dy;

            while (x0 != x1 || y0 != y1) {
                int twiceError = 2 * error;

                if (twiceError >= dy) {
                    error += dy;
                    x0 += sx;
                }

                if (twiceError <= dx) {
                    error += dx;
                    y0 += sy;
                }

                // Все клетки одного участка получают одно и то же
                // направление. Мы больше не определяем тип объекта
                // по случайному одиночному шагу алгоритма.
                addLayoutCellToBatch(
                    objectData,
                    x0,
                    y0,
                    directionX,
                    directionY,
                    gridSize
                );
            }

            m_fields->m_layoutLastCellX = cellX;
            m_fields->m_layoutLastCellY = cellY;
            m_fields->m_layoutLastRawPoint = objectPoint;
        }

        if (!objectData.empty()) {
            this->pasteObjects(objectData, false, false);
        }
    }

    bool ccTouchBegan(
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        if (!g_brushActive && !g_layoutBrushActive) return EditorUI::ccTouchBegan(touch, event);
        if (m_fields->m_brushTouchID != -1) return true;
        m_fields->m_brushTouchID = touch->getID();
        m_fields->m_brushHasLastCell = false;
        m_fields->m_layoutHasLastCell = false;
        m_fields->m_layoutPaintedCells.clear();
        if (g_layoutBrushActive) paintLayoutAtTouch(touch, event);
        else paintAtTouch(touch, event);
        return true;
    }

    void ccTouchMoved(
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        if ((!g_brushActive && !g_layoutBrushActive) || touch->getID() != m_fields->m_brushTouchID) {
            EditorUI::ccTouchMoved(touch, event);
            return;
        }
        if (g_layoutBrushActive) paintLayoutAtTouch(touch, event);
        else paintAtTouch(touch, event);
    }

    void ccTouchEnded(
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        if ((!g_brushActive && !g_layoutBrushActive) || touch->getID() != m_fields->m_brushTouchID) {
            EditorUI::ccTouchEnded(touch, event);
            return;
        }
        m_fields->m_brushTouchID = -1;
        m_fields->m_brushHasLastCell = false;
        m_fields->m_layoutHasLastCell = false;
        m_fields->m_layoutPaintedCells.clear();
        clearBrushPreview();
    }

    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) return false;

        g_brushActive = false;
        g_layoutBrushActive = false;
        g_brushButtonBackground = nullptr;
        g_layoutBrushButtonBackground = nullptr;
        g_brushPreviewNode = nullptr;
        loadLayoutBrushTemplates();

        m_fields->m_brushTouchID = -1;
        m_fields->m_brushHasLastCell = false;
        m_fields->m_brushPreviewNode = nullptr;
        m_fields->m_savedSelection = nullptr;

        if (m_editorLayer && m_editorLayer->m_objectLayer) {
            auto preview = CCDrawNode::create();

            if (preview) {
                m_fields->m_brushPreviewNode = preview;
                g_brushPreviewNode = preview;

                m_editorLayer->m_objectLayer->addChild(
                    preview,
                    1000000
                );
            }
        }

        auto buildMode = alpha::editor_tabs::getMode(
            alpha::editor_tabs::Build
        );

        if (!buildMode) {
            log::warn("Allium Plus: Build mode not found");
            return true;
        }

        for (auto const& tab : buildMode->getAllTabs()) {
            if (!tab) continue;

            auto tabNode = tab->getNode();
            if (!tabNode) continue;

            tabNode->addEventListener(
                alpha::editor_tabs::Tab::SwitchTabEvent(tab.get()),
                [this](bool show) {
                    if (!show) {
                        captureTabSelection();
                    }
                }
            );
        }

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

            if (std::string(buttonID) == "allium-plus-object-brush") g_brushButtonBackground = background;
            else if (std::string(buttonID) == "allium-plus-layout-brush") g_layoutBrushButtonBackground = background;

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
            [this](CCMenuItemSpriteExtra*) {
                if (!g_brushActive) {
                    if (!loadSelectedBrushSet()) {
                        if (auto popup = ObjectBrushPopup::create()) {
                            popup->show();
                        }
                        return;
                    }

                    g_layoutBrushActive = false;
                    g_brushSequentialIndex = 0;
                    g_brushActive = true;
                }
                else {
                    g_brushActive = false;
                    clearBrushPreview();
                }

                updateBrushButtonVisual();
                updateLayoutBrushButtonVisual();
            }
        );

        addToolButton(
            "alk.allium/SettingIcon.png",
            "allium-plus-brush-settings",
            [](CCMenuItemSpriteExtra*) {
                if (auto popup = ObjectBrushPopup::create()) {
                    popup->show();
                }
            }
        );

        addToolButton(
            "alk.allium/BrushIcon.png", "allium-plus-layout-brush",
            [this](CCMenuItemSpriteExtra*) {
                loadLayoutBrushTemplates();
                if (!g_layoutBrushActive) {
                    if (g_layoutBlockTemplate.empty()) {
                        if (auto popup = LayoutBrushPopup::create()) popup->show();
                        return;
                    }
                    g_brushActive = false;
                    g_layoutBrushActive = true;
                    m_fields->m_layoutPaintedCells.clear();
                }
                else {
                    g_layoutBrushActive = false;
                    m_fields->m_layoutPaintedCells.clear();
                }
                clearBrushPreview();
                updateBrushButtonVisual();
                updateLayoutBrushButtonVisual();
            }
        );

        addToolButton(
            "alk.allium/SettingIcon.png", "allium-plus-layout-settings",
            [](CCMenuItemSpriteExtra*) {
                if (auto popup = LayoutBrushPopup::create()) popup->show();
            }
        );

        auto tabNode = alpha::editor_tabs::EditorTab::create(buttons);

        if (!tabNode) {
            log::warn("Allium Plus: failed to create toolbar tab");
            return true;
        }

        tabNode->setID("allium-plus-tab-bar");

        auto icon = geode::Label::create("AP", "bigFont.fnt");

        auto artStudioTab = buildMode->createTab(
            "allium-plus-tab",
            tabNode,
            icon,
            100
        );

        tabNode->addEventListener(
            alpha::editor_tabs::Tab::SwitchTabEvent(artStudioTab),
            [this](bool show) {
                if (show) {
                    restoreTabSelection();
                }
                else {
                    g_brushActive = false;
                    g_layoutBrushActive = false;
                    m_fields->m_brushTouchID = -1;
                    m_fields->m_brushHasLastCell = false;
                    m_fields->m_layoutHasLastCell = false;
                    m_fields->m_layoutPaintedCells.clear();
                    clearBrushPreview();
                    updateBrushButtonVisual();
                    updateLayoutBrushButtonVisual();
                }
            }
        );

        updateBrushButtonVisual();
        updateLayoutBrushButtonVisual();
        log::info("Allium Plus compact toolbar initialized!");
        return true;
    }
};
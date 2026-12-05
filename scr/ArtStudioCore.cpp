#include "ArtStudioCore.hpp"

// --------------------------------------------------
// ГЛОБАЛЬНЫЕ ПЕРЕМЕННЫЕ
// --------------------------------------------------

ArtStudioSettings g_settings;

std::vector<std::string> g_brushSetNames;
std::vector<std::string> g_brushSetData;
std::vector<int> g_brushSetLinks;

std::vector<std::vector<size_t>> g_brushStampGroups;
std::vector<BrushBounds> g_brushSetBounds;

int g_brushSelectedSet = -1;
bool g_brushRandomMode = false;
bool g_brushActive = false;

size_t g_brushSequentialIndex = 0;

std::mt19937 g_brushRandom{
    std::random_device{}()
};

CCSprite* g_brushButtonBackground = nullptr;
CCDrawNode* g_brushPreviewNode = nullptr;

bool g_layoutBrushActive = false;
CCSprite* g_layoutBrushButtonBackground = nullptr;

std::string g_layoutBlockTemplate;
std::string g_layoutSlopeTemplate;

float g_layoutSlopeBaseRotation = 0.f;

float g_layoutBlockOffsetX = 0.f;
float g_layoutBlockOffsetY = 0.f;
float g_layoutSlopeOffsetX = 0.f;
float g_layoutSlopeOffsetY = 0.f;


// --------------------------------------------------
// ВИЗУАЛ КНОПОК
// --------------------------------------------------

void updateLayoutBrushButtonVisual() {
    if (!g_layoutBrushButtonBackground) return;

    g_layoutBrushButtonBackground->setColor(
        g_layoutBrushActive
            ? ccc3(75, 75, 75)
            : ccc3(155, 220, 255)
    );
}

void updateBrushButtonVisual() {
    if (!g_brushButtonBackground) return;

    g_brushButtonBackground->setColor(
        g_brushActive
            ? ccc3(75, 75, 75)
            : ccc3(155, 220, 255)
    );
}

void clearGlobalBrushPreview() {
    if (g_brushPreviewNode) {
        g_brushPreviewNode->clear();
    }
}


// --------------------------------------------------
// ЗАГРУЗКА LAYOUT BRUSH
// --------------------------------------------------

void loadLayoutBrushTemplates() {
    g_layoutBlockTemplate =
        Mod::get()->getSavedValue<std::string>(
            "layout-brush-block-template",
            ""
        );

    g_layoutSlopeTemplate =
        Mod::get()->getSavedValue<std::string>(
            "layout-brush-slope-template",
            ""
        );

    g_layoutSlopeBaseRotation =
        Mod::get()->getSavedValue<float>(
            "layout-brush-slope-rotation",
            0.f
        );

    g_layoutBlockOffsetX =
        Mod::get()->getSavedValue<float>(
            "layout-brush-block-offset-x",
            0.f
        );

    g_layoutBlockOffsetY =
        Mod::get()->getSavedValue<float>(
            "layout-brush-block-offset-y",
            0.f
        );

    g_layoutSlopeOffsetX =
        Mod::get()->getSavedValue<float>(
            "layout-brush-slope-offset-x",
            0.f
        );

    g_layoutSlopeOffsetY =
        Mod::get()->getSavedValue<float>(
            "layout-brush-slope-offset-y",
            0.f
        );
}


// --------------------------------------------------
// ГРУППИРОВКА ОТПЕЧАТКОВ КИСТИ
// --------------------------------------------------

void rebuildBrushStampGroups() {
    g_brushStampGroups.clear();

    std::map<int, size_t> linkedGroupIndexes;

    for (size_t i = 0; i < g_brushSetData.size(); i++) {
        int linkedID = 0;

        if (i < g_brushSetLinks.size()) {
            linkedID = g_brushSetLinks[i];
        }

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


// --------------------------------------------------
// ЗАГРУЗКА НАЗВАНИЙ НАБОРОВ
// --------------------------------------------------

void loadBrushSetNames() {
    g_brushSetNames =
        Mod::get()->getSavedValue<std::vector<std::string>>(
            "brush-set-names",
            {}
        );

    if (g_brushSetNames.empty()) {
        g_brushSelectedSet = -1;

        g_brushSetData.clear();
        g_brushSetLinks.clear();
        g_brushSetBounds.clear();
        g_brushStampGroups.clear();

        return;
    }

    if (
        g_brushSelectedSet < 0 ||
        g_brushSelectedSet >=
            static_cast<int>(g_brushSetNames.size())
    ) {
        g_brushSelectedSet = 0;
    }
}


// --------------------------------------------------
// ЗАГРУЗКА ВЫБРАННОГО НАБОРА
// --------------------------------------------------

bool loadSelectedBrushSet() {
    loadBrushSetNames();

    if (
        g_brushSelectedSet < 0 ||
        g_brushSelectedSet >=
            static_cast<int>(g_brushSetNames.size())
    ) {
        g_brushSetData.clear();
        g_brushSetLinks.clear();
        g_brushSetBounds.clear();
        g_brushStampGroups.clear();

        return false;
    }

    g_brushSetData =
        Mod::get()->getSavedValue<std::vector<std::string>>(
            fmt::format(
                "brush-set-data-{}",
                g_brushSelectedSet
            ),
            {}
        );

    auto savedBounds =
        Mod::get()->getSavedValue<std::vector<std::string>>(
            fmt::format(
                "brush-set-bounds-{}",
                g_brushSelectedSet
            ),
            {}
        );

    auto savedLinks =
        Mod::get()->getSavedValue<std::vector<std::string>>(
            fmt::format(
                "brush-set-links-{}",
                g_brushSelectedSet
            ),
            {}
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

    while (
        g_brushSetBounds.size() <
        g_brushSetData.size()
    ) {
        g_brushSetBounds.push_back(BrushBounds{});
    }

    if (
        g_brushSetBounds.size() >
        g_brushSetData.size()
    ) {
        g_brushSetBounds.resize(
            g_brushSetData.size()
        );
    }

    while (
        g_brushSetLinks.size() <
        g_brushSetData.size()
    ) {
        g_brushSetLinks.push_back(0);
    }

    if (
        g_brushSetLinks.size() >
        g_brushSetData.size()
    ) {
        g_brushSetLinks.resize(
            g_brushSetData.size()
        );
    }

    rebuildBrushStampGroups();

    g_brushSequentialIndex = 0;

    return !g_brushSetData.empty();
}


// --------------------------------------------------
// RGB → HSV
// --------------------------------------------------

ArtStudioHSV rgbToHSV(ccColor3B color) {
    float r = color.r / 255.f;
    float g = color.g / 255.f;
    float b = color.b / 255.f;

    float maximum = std::max({r, g, b});
    float minimum = std::min({r, g, b});

    float delta = maximum - minimum;

    ArtStudioHSV result;

    result.v = maximum;

    result.s =
        maximum <= 0.0001f
            ? 0.f
            : delta / maximum;

    if (delta <= 0.0001f) {
        result.h = 0.f;
    }
    else if (maximum == r) {
        result.h =
            60.f * std::fmod(
                (g - b) / delta,
                6.f
            );
    }
    else if (maximum == g) {
        result.h =
            60.f * (
                ((b - r) / delta) + 2.f
            );
    }
    else {
        result.h =
            60.f * (
                ((r - g) / delta) + 4.f
            );
    }

    if (result.h < 0.f) {
        result.h += 360.f;
    }

    return result;
}


// --------------------------------------------------
// НОРМАЛИЗАЦИЯ ОБЪЕКТА
// --------------------------------------------------

std::string normalizeBrushObject(
    std::string const& source
) {
    std::vector<std::string> parts;

    std::stringstream stream(source);
    std::string part;

    while (std::getline(stream, part, ',')) {
        parts.push_back(part);
    }

    for (
        size_t i = 0;
        i + 1 < parts.size();
        i += 2
    ) {
        if (parts[i] == "2" || parts[i] == "3") {
            parts[i + 1] = "0";
        }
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


// --------------------------------------------------
// ИЗМЕНЕНИЕ ПОВОРОТА ОБЪЕКТА
// --------------------------------------------------

std::string setLayoutObjectRotation(
    std::string const& source,
    float rotation
) {
    std::vector<std::string> parts;

    std::stringstream stream(source);
    std::string part;

    while (std::getline(stream, part, ',')) {
        parts.push_back(part);
    }

    bool foundRotation = false;

    for (
        size_t i = 0;
        i + 1 < parts.size();
        i += 2
    ) {
        if (parts[i] == "6") {
            parts[i + 1] =
                fmt::format("{:.3f}", rotation);

            foundRotation = true;
        }
    }

    if (!foundRotation) {
        parts.push_back("6");

        parts.push_back(
            fmt::format("{:.3f}", rotation)
        );
    }

    std::string result;

    for (size_t i = 0; i < parts.size(); ++i) {
        if (i) result += ",";

        result += parts[i];
    }

    return result;
}


// --------------------------------------------------
// ИЗМЕНЕНИЕ ПОЗИЦИИ ОБЪЕКТА
// --------------------------------------------------

std::string setBrushObjectPosition(
    std::string const& source,
    cocos2d::CCPoint position
) {
    std::vector<std::string> parts;

    std::stringstream stream(source);
    std::string part;

    while (std::getline(stream, part, ',')) {
        parts.push_back(part);
    }

    for (
        size_t i = 0;
        i + 1 < parts.size();
        i += 2
    ) {
        if (parts[i] == "2") {
            parts[i + 1] =
                fmt::format("{:.3f}", position.x);
        }
        else if (parts[i] == "3") {
            parts[i + 1] =
                fmt::format("{:.3f}", position.y);
        }
    }

    std::string result;

    for (size_t i = 0; i < parts.size(); ++i) {
        if (i) result += ",";

        result += parts[i];
    }

    return result;
}
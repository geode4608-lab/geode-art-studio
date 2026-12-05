#pragma once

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

struct BrushBounds {
    float width = 30.f;
    float height = 30.f;

    float offsetX = 0.f;
    float offsetY = 0.f;

    float relativeX = 0.f;
    float relativeY = 0.f;
};

struct ArtStudioHSV {
    float h = 0.f;
    float s = 0.f;
    float v = 0.f;
};

// Настройки
extern ArtStudioSettings g_settings;

// Object Brush
extern std::vector<std::string> g_brushSetNames;
extern std::vector<std::string> g_brushSetData;
extern std::vector<int> g_brushSetLinks;
extern std::vector<std::vector<size_t>> g_brushStampGroups;
extern std::vector<BrushBounds> g_brushSetBounds;

extern int g_brushSelectedSet;
extern bool g_brushRandomMode;
extern bool g_brushActive;
extern size_t g_brushSequentialIndex;
extern std::mt19937 g_brushRandom;

extern CCSprite* g_brushButtonBackground;
extern CCDrawNode* g_brushPreviewNode;

// Layout Brush
extern bool g_layoutBrushActive;
extern CCSprite* g_layoutBrushButtonBackground;

extern std::string g_layoutBlockTemplate;
extern std::string g_layoutSlopeTemplate;

extern float g_layoutSlopeBaseRotation;

extern float g_layoutBlockOffsetX;
extern float g_layoutBlockOffsetY;
extern float g_layoutSlopeOffsetX;
extern float g_layoutSlopeOffsetY;

// Общие функции
void updateLayoutBrushButtonVisual();
void loadLayoutBrushTemplates();

void updateBrushButtonVisual();
void clearGlobalBrushPreview();

void rebuildBrushStampGroups();
void loadBrushSetNames();
bool loadSelectedBrushSet();

ArtStudioHSV rgbToHSV(ccColor3B color);

std::string normalizeBrushObject(std::string const& source);

std::string setLayoutObjectRotation(
    std::string const& source,
    float rotation
);

std::string setBrushObjectPosition(
    std::string const& source,
    cocos2d::CCPoint position
);
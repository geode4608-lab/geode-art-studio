#pragma once

#include <Geode/Geode.hpp>
#include "ShapeEditorCore.hpp"

namespace shape_presets {
    enum class Preset {
        Rectangle,
        Square,
        Circle,
        Triangle,
        Diamond,
        Hexagon,
        Star
    };

    void setPreviewNode(cocos2d::CCDrawNode* node);

    void setPreset(Preset preset);
    Preset getPreset();
    const char* getPresetName();

    void setActive(bool active);
    bool isActive();

    void begin(ShapePoint point);
    void move(ShapePoint point);
    void end();

    void cancel();
    void updatePreview();

    void drawThumbnail(
        cocos2d::CCDrawNode* node,
        Preset preset,
        cocos2d::CCPoint center,
        float size,
        bool selected
    );
}
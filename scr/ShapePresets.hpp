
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
    bool hasShape();

    void begin(ShapePoint point);
    void move(ShapePoint point);
    void end();

    bool applyToShapeEditor();
    void cancel();
    void updatePreview();
}

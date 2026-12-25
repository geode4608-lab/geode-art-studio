
#pragma once

#include <Geode/Geode.hpp>
#include "ShapeEditorCore.hpp"

namespace fill_tool {

    void setActive(bool active);
    bool isActive();

    void setButtonBackground(cocos2d::CCSprite* background);
    void updateButtonVisual();

    // Находит замкнутую область и передаёт её в Shape Editor.
    bool generateAt(ShapePoint point);
}

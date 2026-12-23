
#pragma once

#include "../ArtStudioCore.hpp"

namespace brush_tool_ui {

    void drawPreview(
        CCDrawNode* preview,
        cocos2d::CCPoint snappedPosition,
        size_t selected
    );

    void clearPreview(CCDrawNode* preview);

}


#pragma once

#include "../ArtStudioCore.hpp"

struct ArtStudioEditorInputState {
    int brushTouchID = -1;
    int shapeTouchID = -1;
    int lassoTouchID = -1;
    int fillTouchID = -1;

    int brushLastCellX = 0;
    int brushLastCellY = 0;

    bool brushHasLastCell = false;

    CCDrawNode* brushPreviewNode = nullptr;
};

namespace editor_input {

    void reset(ArtStudioEditorInputState& state);
    void cancel(ArtStudioEditorInputState& state);

    void setBrushPreviewNode(
        ArtStudioEditorInputState& state,
        CCDrawNode* node
    );

    void clearBrushPreview(
        ArtStudioEditorInputState& state
    );

    bool touchBegan(
        EditorUI* editor,
        ArtStudioEditorInputState& state,
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    );

    bool touchMoved(
        EditorUI* editor,
        ArtStudioEditorInputState& state,
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    );

    bool touchEnded(
        EditorUI* editor,
        ArtStudioEditorInputState& state,
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    );

}

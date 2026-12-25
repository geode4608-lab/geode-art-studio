#pragma once

#include "../ArtStudioCore.hpp"

enum class BrushMode {
    Stamp = 0,
    Line = 1,
    LinearPoints = 2,
    CurvePoints = 3
};

enum class BrushSource {
    BlockSet = 0,
    Geometry = 1
};

extern BrushMode g_brushMode;
extern BrushSource g_brushSource;
extern float g_geometryBrushWidth;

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

    void toggleBrushTool(EditorUI* editor);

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
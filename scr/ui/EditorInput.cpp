
#include "EditorInput.hpp"

#include "../LassoTool.hpp"
#include "../FillTool.hpp"
#include "../ShapePresets.hpp"
#include "../ShapeEditorCore.hpp"

#include "../tools/BrushToolUI.hpp"

namespace editor_input {

    // --------------------------------------------------------
    // STATE
    // --------------------------------------------------------

    void reset(ArtStudioEditorInputState& state) {
        state = ArtStudioEditorInputState{};
    }

    void cancel(ArtStudioEditorInputState& state) {
        state.brushTouchID = -1;
        state.shapeTouchID = -1;
        state.lassoTouchID = -1;
        state.fillTouchID = -1;

        state.brushHasLastCell = false;

        clearBrushPreview(state);
    }

    void setBrushPreviewNode(
        ArtStudioEditorInputState& state,
        CCDrawNode* node
    ) {
        state.brushPreviewNode = node;
    }

    void clearBrushPreview(
        ArtStudioEditorInputState& state
    ) {
        brush_tool_ui::clearPreview(
            state.brushPreviewNode
        );
    }


    // --------------------------------------------------------
    // TOUCH POSITION
    // --------------------------------------------------------

    static bool getObjectPoint(
        EditorUI* editor,
        cocos2d::CCTouch* touch,
        cocos2d::CCPoint& result
    ) {
        if (!editor || !editor->m_editorLayer) {
            return false;
        }

        if (!editor->m_editorLayer->m_objectLayer) {
            return false;
        }

        auto glPoint = CCDirector::get()->convertToGL(
            touch->getLocationInView()
        );

        auto editorWorld = editor->convertToWorldSpace(
            glPoint
        );

        result =
            editor->m_editorLayer->m_objectLayer
                ->convertToNodeSpace(editorWorld);

        return true;
    }


    // --------------------------------------------------------
    // OBJECT BRUSH
    // --------------------------------------------------------

    static void stampBrushCell(
        EditorUI* editor,
        ArtStudioEditorInputState& state,
        cocos2d::CCPoint snappedPosition
    ) {
        if (!g_brushActive || g_brushSetData.empty()) {
            return;
        }

        if (g_brushStampGroups.empty()) return;

        if (!editor || !editor->m_editorLayer) return;
        if (!editor->m_editorLayer->m_objectLayer) return;
        if (!editor->m_editorLayer->m_drawGridLayer) return;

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
                g_brushSequentialIndex %
                g_brushStampGroups.size();

            g_brushSequentialIndex++;
        }

        auto const& stamp = g_brushStampGroups[selected];

        if (stamp.empty()) return;

        brush_tool_ui::drawPreview(
            state.brushPreviewNode,
            snappedPosition,
            selected
        );

        float gridSize =
            editor->m_editorLayer->m_drawGridLayer->m_gridSize;

        if (gridSize <= 0.f) return;

        auto anchorPosition = editor->getGridSnappedPos(
            ccp(
                snappedPosition.x,
                snappedPosition.y - gridSize * 3.f
            )
        );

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

        std::vector<GameObject*> oldSelection;

        if (editor->m_selectedObjects) {
            for (
                int i = 0;
                i < editor->m_selectedObjects->count();
                i++
            ) {
                auto object = static_cast<GameObject*>(
                    editor->m_selectedObjects->objectAtIndex(i)
                );

                if (object) {
                    oldSelection.push_back(object);
                }
            }
        }

        if (
            editor->m_selectedObject &&
            std::find(
                oldSelection.begin(),
                oldSelection.end(),
                editor->m_selectedObject
            ) == oldSelection.end()
        ) {
            oldSelection.push_back(editor->m_selectedObject);
        }

        editor->pasteObjects(
            objectData,
            false,
            false
        );

        std::vector<GameObject*> pastedObjects;

        if (editor->m_selectedObjects) {
            for (
                int i = 0;
                i < editor->m_selectedObjects->count();
                i++
            ) {
                auto object = static_cast<GameObject*>(
                    editor->m_selectedObjects->objectAtIndex(i)
                );

                if (!object) continue;

                if (
                    std::find(
                        oldSelection.begin(),
                        oldSelection.end(),
                        object
                    ) != oldSelection.end()
                ) {
                    continue;
                }

                if (
                    std::find(
                        pastedObjects.begin(),
                        pastedObjects.end(),
                        object
                    ) == pastedObjects.end()
                ) {
                    pastedObjects.push_back(object);
                }
            }
        }

        if (
            pastedObjects.empty() &&
            editor->m_selectedObject
        ) {
            if (
                std::find(
                    oldSelection.begin(),
                    oldSelection.end(),
                    editor->m_selectedObject
                ) == oldSelection.end()
            ) {
                pastedObjects.push_back(
                    editor->m_selectedObject
                );
            }
        }

        if (stamp.size() > 1) {
            if (pastedObjects.size() == stamp.size()) {
                auto linkedObjects = CCArray::create();

                for (auto object : pastedObjects) {
                    if (object) {
                        linkedObjects->addObject(object);
                    }
                }

                if (linkedObjects->count() > 1) {
                    editor->m_editorLayer->groupStickyObjects(
                        linkedObjects
                    );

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


    static void paintAtTouch(
        EditorUI* editor,
        ArtStudioEditorInputState& state,
        cocos2d::CCTouch* touch
    ) {
        if (!editor || !editor->m_editorLayer) return;
        if (!editor->m_editorLayer->m_objectLayer) return;
        if (!editor->m_editorLayer->m_drawGridLayer) return;

        cocos2d::CCPoint objectPoint;

        if (!getObjectPoint(editor, touch, objectPoint)) {
            return;
        }

        auto snapped = editor->getGridSnappedPos(
            objectPoint
        );

        float gridSize =
            editor->m_editorLayer->m_drawGridLayer->m_gridSize;

        if (gridSize <= 0.f) return;

        int cellX = static_cast<int>(
            std::lround(
                (snapped.x - gridSize * 0.5f) / gridSize
            )
        );

        int cellY = static_cast<int>(
            std::lround(
                (snapped.y - gridSize * 0.5f) / gridSize
            )
        );

        if (!state.brushHasLastCell) {
            stampBrushCell(
                editor,
                state,
                snapped
            );

            state.brushLastCellX = cellX;
            state.brushLastCellY = cellY;
            state.brushHasLastCell = true;

            return;
        }

        int x0 = state.brushLastCellX;
        int y0 = state.brushLastCellY;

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

            stampBrushCell(
                editor,
                state,
                editor->getGridSnappedPos(cellPosition)
            );
        }

        state.brushLastCellX = cellX;
        state.brushLastCellY = cellY;
    }


    // --------------------------------------------------------
    // SHAPE EDITOR
    // --------------------------------------------------------

    static void addShapePointAtTouch(
        EditorUI* editor,
        cocos2d::CCTouch* touch
    ) {
        cocos2d::CCPoint point;

        if (!getObjectPoint(editor, touch, point)) {
            return;
        }

        shapeEditorAddPoint({
            point.x,
            point.y
        });
    }


    // --------------------------------------------------------
    // SHAPE PRESETS
    // --------------------------------------------------------

    static void addPresetPointAtTouch(
        EditorUI* editor,
        cocos2d::CCTouch* touch,
        bool firstPoint
    ) {
        cocos2d::CCPoint point;

        if (!getObjectPoint(editor, touch, point)) {
            return;
        }

        ShapePoint shapePoint = {
            point.x,
            point.y
        };

        if (firstPoint) {
            shape_presets::begin(shapePoint);
        }
        else {
            shape_presets::move(shapePoint);
        }
    }


    // --------------------------------------------------------
    // LASSO
    // --------------------------------------------------------

    static void addLassoPointAtTouch(
        EditorUI* editor,
        cocos2d::CCTouch* touch,
        bool firstPoint
    ) {
        cocos2d::CCPoint point;

        if (!getObjectPoint(editor, touch, point)) {
            return;
        }

        ShapePoint shapePoint = {
            point.x,
            point.y
        };

        if (firstPoint) {
            lasso_tool::begin(shapePoint);
        }
        else {
            lasso_tool::move(shapePoint);
        }
    }


    // --------------------------------------------------------
    // TOUCH BEGAN
    // --------------------------------------------------------

    bool touchBegan(
        EditorUI* editor,
        ArtStudioEditorInputState& state,
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        // Fill Tool.
        if (fill_tool::isActive()) {
            if (state.fillTouchID != -1) {
                return true;
            }

            if (
                !editor ||
                !editor->m_editorLayer ||
                !editor->m_editorLayer->m_objectLayer
            ) {
                return true;
            }

            state.fillTouchID = touch->getID();
            return true;
        }

        // Shape Presets.
        if (shape_presets::isActive()) {
            if (state.shapeTouchID != -1) {
                return true;
            }

            if (
                !editor ||
                !editor->m_editorLayer ||
                !editor->m_editorLayer->m_objectLayer
            ) {
                return true;
            }

            state.shapeTouchID = touch->getID();

            addPresetPointAtTouch(
                editor,
                touch,
                true
            );

            return true;
        }

        // Lasso Tool.
        if (lasso_tool::isActive()) {
            if (state.lassoTouchID != -1) {
                return true;
            }

            if (
                !editor ||
                !editor->m_editorLayer ||
                !editor->m_editorLayer->m_objectLayer
            ) {
                return true;
            }

            state.lassoTouchID = touch->getID();

            addLassoPointAtTouch(
                editor,
                touch,
                true
            );

            return true;
        }

        // Editing an existing shape.
        if (g_shapeEditorEditing) {
            if (state.shapeTouchID != -1) {
                return true;
            }

            cocos2d::CCPoint point;

            if (!getObjectPoint(editor, touch, point)) {
                return false;
            }

            if (shapeEditorBeginEdit({
                point.x,
                point.y
            })) {
                state.shapeTouchID = touch->getID();
                return true;
            }

            return false;
        }

        // Creating a shape.
        if (g_shapeEditorActive) {
            if (state.shapeTouchID != -1) {
                return true;
            }

            state.shapeTouchID = touch->getID();

            addShapePointAtTouch(
                editor,
                touch
            );

            return true;
        }

        // Object Brush.
        if (!g_brushActive) {
            return false;
        }

        if (state.brushTouchID != -1) {
            return true;
        }

        state.brushTouchID = touch->getID();
        state.brushHasLastCell = false;

        paintAtTouch(
            editor,
            state,
            touch
        );

        return true;
    }


    // --------------------------------------------------------
    // TOUCH MOVED
    // --------------------------------------------------------

    bool touchMoved(
        EditorUI* editor,
        ArtStudioEditorInputState& state,
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        // Fill Tool: это инструмент одиночного нажатия.
        if (
            fill_tool::isActive() &&
            touch->getID() == state.fillTouchID
        ) {
            return true;
        }

        // Shape Presets.
        if (
            shape_presets::isActive() &&
            touch->getID() == state.shapeTouchID
        ) {
            addPresetPointAtTouch(
                editor,
                touch,
                false
            );

            return true;
        }

        // Lasso.
        if (
            lasso_tool::isActive() &&
            touch->getID() == state.lassoTouchID
        ) {
            addLassoPointAtTouch(
                editor,
                touch,
                false
            );

            return true;
        }

        // Shape Editor editing.
        if (
            g_shapeEditorEditing &&
            touch->getID() == state.shapeTouchID
        ) {
            cocos2d::CCPoint point;

            if (!getObjectPoint(editor, touch, point)) {
                return true;
            }

            shapeEditorMoveEdit({
                point.x,
                point.y
            });

            return true;
        }

        // Shape Editor creation.
        if (
            g_shapeEditorActive &&
            touch->getID() == state.shapeTouchID
        ) {
            return true;
        }

        // Object Brush.
        if (
            !g_brushActive ||
            touch->getID() != state.brushTouchID
        ) {
            return false;
        }

        paintAtTouch(
            editor,
            state,
            touch
        );

        return true;
    }


    // --------------------------------------------------------
    // TOUCH ENDED
    // --------------------------------------------------------

    bool touchEnded(
        EditorUI* editor,
        ArtStudioEditorInputState& state,
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        // Fill Tool.
        if (touch->getID() == state.fillTouchID) {
            state.fillTouchID = -1;

            if (!fill_tool::isActive()) {
                return true;
            }

            cocos2d::CCPoint point;

            if (!getObjectPoint(editor, touch, point)) {
                return true;
            }

            fill_tool::generateAt({
                point.x,
                point.y
            });

            return true;
        }

        // Shape Presets.
        if (
            shape_presets::isActive() &&
            touch->getID() == state.shapeTouchID
        ) {
            addPresetPointAtTouch(
                editor,
                touch,
                false
            );

            shape_presets::end();

            updatePresetButtonVisual();

            state.shapeTouchID = -1;

            return true;
        }

        // Lasso.
        if (
            lasso_tool::isActive() &&
            touch->getID() == state.lassoTouchID
        ) {
            addLassoPointAtTouch(
                editor,
                touch,
                false
            );

            state.lassoTouchID = -1;

            if (!lasso_tool::finish()) {
                log::warn(
                    "Allium Plus: Lasso could not create a valid shape"
                );
            }

            return true;
        }

        // Shape Editor editing.
        if (
            g_shapeEditorEditing &&
            touch->getID() == state.shapeTouchID
        ) {
            shapeEditorEndEdit();

            state.shapeTouchID = -1;

            return true;
        }

        if (touch->getID() == state.shapeTouchID) {
            state.shapeTouchID = -1;
            return true;
        }

        // Object Brush.
        if (
            !g_brushActive ||
            touch->getID() != state.brushTouchID
        ) {
            return false;
        }

        state.brushTouchID = -1;
        state.brushHasLastCell = false;

        clearBrushPreview(state);

        return true;
    }

}

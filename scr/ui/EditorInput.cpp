
#include "EditorInput.hpp"

#include "../LassoTool.hpp"
#include "../FillTool.hpp"
#include "../ShapePresets.hpp"
#include "../ShapeEditorCore.hpp"

#include "../tools/BrushToolUI.hpp"
#include "../GeometryBrush.hpp"

#include <cmath>
#include <set>

BrushMode g_brushMode = BrushMode::Stamp;
BrushSource g_brushSource = BrushSource::BlockSet;
float g_geometryBrushWidth = 30.f;
bool g_brushFreePlacement = false;

static bool s_hasLastFreeStamp = false;
static cocos2d::CCPoint s_lastFreeStampPosition = cocos2d::CCPointZero;

namespace editor_input {

    static std::vector<cocos2d::CCPoint> s_brushPath;


    // --------------------------------------------------------
    // BASIC STATE
    // --------------------------------------------------------

    void reset(ArtStudioEditorInputState& state) {
        state = ArtStudioEditorInputState{};
        s_hasLastFreeStamp = false;
        s_brushPath.clear();
    }

    void cancel(ArtStudioEditorInputState& state) {
        state.brushTouchID = -1;
        state.shapeTouchID = -1;
        state.lassoTouchID = -1;
        state.fillTouchID = -1;

        state.brushHasLastCell = false;
        s_hasLastFreeStamp = false;

        s_brushPath.clear();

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


    static float pointDistance(
        cocos2d::CCPoint a,
        cocos2d::CCPoint b
    ) {
        float dx = b.x - a.x;
        float dy = b.y - a.y;

        return std::sqrt(dx * dx + dy * dy);
    }


    static cocos2d::CCPoint snapPoint(
        EditorUI* editor,
        cocos2d::CCPoint point
    ) {
        if (g_brushFreePlacement) {
            return point;
        }

        if (
            !editor ||
            !editor->m_editorLayer ||
            !editor->m_editorLayer->m_drawGridLayer
        ) {
            return point;
        }

        return editor->getGridSnappedPos(point);
    }


    // --------------------------------------------------------
    // OBJECT STAMPING
    // --------------------------------------------------------

    static void stampBrushCell(
        EditorUI* editor,
        ArtStudioEditorInputState& state,
        cocos2d::CCPoint snappedPosition
    ) {
        if (!g_brushActive) return;
        if (g_brushSource == BrushSource::Geometry) return;
        if (g_brushSetData.empty()) return;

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

        auto rawAnchorPosition = ccp(
            snappedPosition.x,
            snappedPosition.y - gridSize * 3.f
        );

        auto anchorPosition = g_brushFreePlacement
            ? rawAnchorPosition
            : editor->getGridSnappedPos(rawAnchorPosition);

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


    // --------------------------------------------------------
    // ORIGINAL STAMP BRUSH
    // --------------------------------------------------------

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

        float gridSize =
            editor->m_editorLayer->m_drawGridLayer->m_gridSize;

        if (gridSize <= 0.f) return;

        // FREE PLACEMENT
        if (g_brushFreePlacement) {
            if (!s_hasLastFreeStamp) {
                stampBrushCell(editor, state, objectPoint);

                s_lastFreeStampPosition = objectPoint;
                s_hasLastFreeStamp = true;

                return;
            }

            auto previous = s_lastFreeStampPosition;

            float distance = pointDistance(
                previous,
                objectPoint
            );

            float spacing = std::max(2.f, gridSize);

            int steps = std::max(
                1,
                static_cast<int>(
                    std::ceil(distance / spacing)
                )
            );

            for (int i = 1; i <= steps; ++i) {
                float t =
                    static_cast<float>(i) /
                    static_cast<float>(steps);

                auto position = ccp(
                    previous.x + (objectPoint.x - previous.x) * t,
                    previous.y + (objectPoint.y - previous.y) * t
                );

                stampBrushCell(
                    editor,
                    state,
                    position
                );
            }

            s_lastFreeStampPosition = objectPoint;

            return;
        }

        // ORIGINAL GRID PLACEMENT
        auto snapped = editor->getGridSnappedPos(
            objectPoint
        );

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
    // PATH PREVIEW
    // --------------------------------------------------------

    static void updatePathPreview(
        ArtStudioEditorInputState& state,
        std::vector<cocos2d::CCPoint> const& points
    ) {
        auto node = state.brushPreviewNode;

        if (!node) return;

        node->clear();

        if (points.empty()) return;

        ccColor4F color = {
            0.25f,
            0.85f,
            1.f,
            0.85f
        };

        if (points.size() == 1) {
            node->drawDot(
                points.front(),
                5.f,
                color
            );

            return;
        }

        for (size_t i = 1; i < points.size(); i++) {
            node->drawSegment(
                points[i - 1],
                points[i],
                2.f,
                color
            );
        }

        for (auto const& point : points) {
            node->drawDot(
                point,
                4.f,
                color
            );
        }
    }


    // --------------------------------------------------------
    // CATMULL-ROM CURVE
    // --------------------------------------------------------

    static cocos2d::CCPoint catmullRom(
        cocos2d::CCPoint p0,
        cocos2d::CCPoint p1,
        cocos2d::CCPoint p2,
        cocos2d::CCPoint p3,
        float t
    ) {
        float t2 = t * t;
        float t3 = t2 * t;

        float x = 0.5f * (
            2.f * p1.x +
            (-p0.x + p2.x) * t +
            (2.f * p0.x - 5.f * p1.x + 4.f * p2.x - p3.x) * t2 +
            (-p0.x + 3.f * p1.x - 3.f * p2.x + p3.x) * t3
        );

        float y = 0.5f * (
            2.f * p1.y +
            (-p0.y + p2.y) * t +
            (2.f * p0.y - 5.f * p1.y + 4.f * p2.y - p3.y) * t2 +
            (-p0.y + 3.f * p1.y - 3.f * p2.y + p3.y) * t3
        );

        return ccp(x, y);
    }


    // --------------------------------------------------------
    // BUILD CURVE POINTS
    // --------------------------------------------------------

    static std::vector<cocos2d::CCPoint> buildCurve(
        std::vector<cocos2d::CCPoint> const& anchors,
        float gridSize
    ) {
        if (anchors.size() < 3) {
            return anchors;
        }

        std::vector<cocos2d::CCPoint> result;

        result.push_back(anchors.front());

        for (size_t i = 0; i + 1 < anchors.size(); i++) {
            auto p0 = i == 0
                ? anchors[i]
                : anchors[i - 1];

            auto p1 = anchors[i];
            auto p2 = anchors[i + 1];

            auto p3 = i + 2 < anchors.size()
                ? anchors[i + 2]
                : anchors[i + 1];

            float distance = pointDistance(p1, p2);

            int steps = std::max(
                4,
                static_cast<int>(
                    std::ceil(
                        distance / std::max(1.f, gridSize * 0.2f)
                    )
                )
            );

            for (int step = 1; step <= steps; step++) {
                float t =
                    static_cast<float>(step) /
                    static_cast<float>(steps);

                result.push_back(
                    catmullRom(p0, p1, p2, p3, t)
                );
            }
        }

        return result;
    }


    // --------------------------------------------------------
    // RESAMPLE PATH
    // --------------------------------------------------------

    static std::vector<cocos2d::CCPoint> resamplePath(
        std::vector<cocos2d::CCPoint> const& points,
        float spacing
    ) {
        std::vector<cocos2d::CCPoint> result;

        if (points.empty()) return result;

        if (points.size() == 1) {
            result.push_back(points.front());
            return result;
        }

        spacing = std::max(1.f, spacing);

        result.push_back(points.front());

        float distanceUntilNext = spacing;

        for (size_t i = 1; i < points.size(); i++) {
            auto start = points[i - 1];
            auto end = points[i];

            float segmentLength = pointDistance(start, end);

            if (segmentLength <= 0.001f) {
                continue;
            }

            float travelled = 0.f;

            while (
                travelled + distanceUntilNext <=
                segmentLength
            ) {
                travelled += distanceUntilNext;

                float t = travelled / segmentLength;

                result.push_back(
                    ccp(
                        start.x + (end.x - start.x) * t,
                        start.y + (end.y - start.y) * t
                    )
                );

                distanceUntilNext = spacing;
            }

            distanceUntilNext -=
                segmentLength - travelled;

            if (distanceUntilNext <= 0.001f) {
                distanceUntilNext = spacing;
            }
        }

        if (
            result.empty() ||
            pointDistance(result.back(), points.back()) > spacing * 0.35f
        ) {
            result.push_back(points.back());
        }

        return result;
    }


    // --------------------------------------------------------
    // STAMP ALONG PATH
    // --------------------------------------------------------

    static void stampAlongPath(
        EditorUI* editor,
        std::vector<cocos2d::CCPoint> const& path
    ) {
        if (!editor || path.empty()) return;
        if (!editor->m_editorLayer) return;

        if (g_brushSource == BrushSource::Geometry) {
            geometry_brush::draw(
                editor->m_editorLayer,
                path,
                g_geometryBrushWidth
            );

            if (g_brushPreviewNode) {
                g_brushPreviewNode->clear();
            }

            return;
        }

        if (!editor->m_editorLayer->m_drawGridLayer) return;

        float gridSize =
            editor->m_editorLayer->m_drawGridLayer->m_gridSize;

        if (gridSize <= 0.f) return;

        auto sampled = resamplePath(
            path,
            gridSize
        );

        ArtStudioEditorInputState temporaryState;
        temporaryState.brushPreviewNode = g_brushPreviewNode;

        std::set<std::pair<int, int>> usedCells;

        for (auto const& point : sampled) {
            auto placement = g_brushFreePlacement
                ? point
                : editor->getGridSnappedPos(point);

            int cellX = g_brushFreePlacement
                ? static_cast<int>(std::lround(placement.x * 10.f))
                : static_cast<int>(std::lround(
                    (placement.x - gridSize * 0.5f) / gridSize
                ));

            int cellY = g_brushFreePlacement
                ? static_cast<int>(std::lround(placement.y * 10.f))
                : static_cast<int>(std::lround(
                    (placement.y - gridSize * 0.5f) / gridSize
                ));

            if (!usedCells.insert({cellX, cellY}).second) {
                continue;
            }

            stampBrushCell(
                editor,
                temporaryState,
                placement
            );
        }

        if (g_brushPreviewNode) {
            g_brushPreviewNode->clear();
        }
    }


    // --------------------------------------------------------
    // ADD POINT TO ACTIVE PATH
    // --------------------------------------------------------

    static void addBrushPathPoint(
        EditorUI* editor,
        ArtStudioEditorInputState& state,
        cocos2d::CCTouch* touch,
        bool force
    ) {
        cocos2d::CCPoint point;

        if (!getObjectPoint(editor, touch, point)) {
            return;
        }

        point = snapPoint(editor, point);

        if (!s_brushPath.empty() && !force) {
            float distance = pointDistance(
                s_brushPath.back(),
                point
            );

            float gridSize = 30.f;

            if (
                editor &&
                editor->m_editorLayer &&
                editor->m_editorLayer->m_drawGridLayer
            ) {
                gridSize =
                    editor->m_editorLayer->m_drawGridLayer->m_gridSize;
            }

            float minimumDistance = g_brushFreePlacement
                ? 0.5f
                : std::max(2.f, gridSize * 0.25f);

            if (distance < minimumDistance) {
                return;
            }
        }

        s_brushPath.push_back(point);

        std::vector<cocos2d::CCPoint> previewPoints =
            s_brushPath;

        if (
            g_brushMode == BrushMode::CurvePoints &&
            s_brushPath.size() >= 3
        ) {
            float gridSize = 30.f;

            if (
                editor &&
                editor->m_editorLayer &&
                editor->m_editorLayer->m_drawGridLayer
            ) {
                gridSize =
                    editor->m_editorLayer->m_drawGridLayer->m_gridSize;
            }

            previewPoints = buildCurve(
                s_brushPath,
                gridSize
            );
        }

        updatePathPreview(
            state,
            previewPoints
        );
    }


    // --------------------------------------------------------
    // FINISH POINT PATH
    // --------------------------------------------------------

    static void finishPointPath(EditorUI* editor) {
        if (s_brushPath.empty()) {
            return;
        }

        float gridSize = 30.f;

        if (
            editor &&
            editor->m_editorLayer &&
            editor->m_editorLayer->m_drawGridLayer
        ) {
            gridSize =
                editor->m_editorLayer->m_drawGridLayer->m_gridSize;
        }

        std::vector<cocos2d::CCPoint> path =
            s_brushPath;

        if (
            g_brushMode == BrushMode::CurvePoints &&
            s_brushPath.size() >= 3
        ) {
            path = buildCurve(
                s_brushPath,
                gridSize
            );
        }

        stampAlongPath(
            editor,
            path
        );

        s_brushPath.clear();

        if (g_brushPreviewNode) {
            g_brushPreviewNode->clear();
        }
    }


    // --------------------------------------------------------
    // BRUSH BUTTON
    // --------------------------------------------------------

    void toggleBrushTool(EditorUI* editor) {
        if (g_brushActive) {
            if (
                g_brushMode == BrushMode::LinearPoints ||
                g_brushMode == BrushMode::CurvePoints
            ) {
                finishPointPath(editor);
            }
            else {
                s_brushPath.clear();

                if (g_brushPreviewNode) {
                    g_brushPreviewNode->clear();
                }
            }

            g_brushActive = false;
        }
        else {
            s_brushPath.clear();

            if (g_brushPreviewNode) {
                g_brushPreviewNode->clear();
            }

            g_brushSequentialIndex = 0;
            g_brushActive = true;
        }

        updateBrushButtonVisual();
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
        s_hasLastFreeStamp = false;

        if (
            g_brushMode == BrushMode::Stamp &&
            g_brushSource == BrushSource::Geometry
        ) {
            s_brushPath.clear();
            addBrushPathPoint(editor, state, touch, true);
        }
        else if (g_brushMode == BrushMode::Stamp) {
            paintAtTouch(
                editor,
                state,
                touch
            );
        }
        else if (g_brushMode == BrushMode::Line) {
            s_brushPath.clear();

            addBrushPathPoint(
                editor,
                state,
                touch,
                true
            );
        }
        else {
            addBrushPathPoint(
                editor,
                state,
                touch,
                true
            );
        }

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
        // Fill Tool.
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

        if (
            g_brushMode == BrushMode::Stamp &&
            g_brushSource == BrushSource::Geometry
        ) {
            addBrushPathPoint(editor, state, touch, false);
        }
        else if (g_brushMode == BrushMode::Stamp) {
            paintAtTouch(
                editor,
                state,
                touch
            );
        }
        else if (
            g_brushMode == BrushMode::Line ||
            g_brushMode == BrushMode::CurvePoints
        ) {
            if (g_brushMode == BrushMode::Line) {
                addBrushPathPoint(
                    editor,
                    state,
                    touch,
                    false
                );
            }
        }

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

        if (
            g_brushMode == BrushMode::Line ||
            (
                g_brushMode == BrushMode::Stamp &&
                g_brushSource == BrushSource::Geometry
            )
        ) {
            addBrushPathPoint(
                editor,
                state,
                touch,
                false
            );

            stampAlongPath(
                editor,
                s_brushPath
            );

            s_brushPath.clear();

            if (g_brushPreviewNode) {
                g_brushPreviewNode->clear();
            }
        }

        state.brushTouchID = -1;
        state.brushHasLastCell = false;
        s_hasLastFreeStamp = false;

        if (g_brushMode == BrushMode::Stamp) {
            clearBrushPreview(state);
        }

        return true;
    }

}

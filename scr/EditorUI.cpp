#include "ArtStudioCore.hpp"
#include "ArtStudioPopup.hpp"
#include "ObjectBrushPopup.hpp"
#include "ShapePresets.hpp"
#include "ShapePresetsPopup.hpp"
#include "ShapeEditorCore.hpp"
#include "LassoTool.hpp"
#include "ShapeEditorPopup.hpp"
#include "TextStudioPopup.hpp"

// ============================================================
// SHAPE EDITOR PREVIEW
// ============================================================

void updateShapeEditorPreview() {
    auto preview = g_shapePreviewNode;
    if (!preview) return;

    preview->clear();

    auto const& vertices = g_shapePolygon.vertices;
    if (vertices.empty()) return;

    auto outline = shapeEditorBuildOutline();

    if (g_shapePolygon.closed && outline.size() >= 3) {
        auto triangles = shape_editor::triangulate(outline);

        for (auto const& triangle : triangles) {
            CCPoint points[3] = {
                ccp(triangle.points[0].x, triangle.points[0].y),
                ccp(triangle.points[1].x, triangle.points[1].y),
                ccp(triangle.points[2].x, triangle.points[2].y)
            };

            preview->drawPolygon(
                points,
                3,
                ccc4f(0.15f, 0.65f, 1.f, 0.30f),
                1.5f,
                ccc4f(0.15f, 0.85f, 1.f, 1.f)
            );
        }
    }

    for (size_t i = 1; i < outline.size(); i++) {
        preview->drawSegment(
            ccp(outline[i - 1].x, outline[i - 1].y),
            ccp(outline[i].x, outline[i].y),
            2.f,
            ccc4f(0.15f, 0.85f, 1.f, 1.f)
        );
    }

    for (auto const& point : vertices) {
        preview->drawDot(
            ccp(point.x, point.y),
            5.f,
            ccc4f(1.f, 1.f, 1.f, 1.f)
        );
    }

    if (g_shapeEditorEditing && g_shapePolygon.closed) {
        for (size_t i = 0; i < g_shapePolygon.edgeControls.size(); i++) {
            size_t next = (i + 1) % vertices.size();

            auto const& control = g_shapePolygon.edgeControls[i];
            auto const& start = vertices[i];
            auto const& end = vertices[next];

            preview->drawSegment(
                ccp(start.x, start.y),
                ccp(control.x, control.y),
                1.f,
                ccc4f(1.f, 0.75f, 0.15f, 0.8f)
            );

            preview->drawSegment(
                ccp(control.x, control.y),
                ccp(end.x, end.y),
                1.f,
                ccc4f(1.f, 0.75f, 0.15f, 0.8f)
            );

            preview->drawDot(
                ccp(control.x, control.y),
                4.f,
                ccc4f(1.f, 0.65f, 0.1f, 1.f)
            );
        }
    }
}


static CCSprite* g_lassoButtonBackground = nullptr;
static CCSprite* g_presetButtonBackground = nullptr;

void updateLassoButtonVisual() {
    if (!g_lassoButtonBackground) return;

    g_lassoButtonBackground->setColor(
        lasso_tool::isActive()
            ? ccc3(75, 75, 75)
            : ccc3(155, 220, 255)
    );
}

void updatePresetButtonVisual() {
    if (!g_presetButtonBackground) return;

    g_presetButtonBackground->setColor(
        shape_presets::isActive()
            ? ccc3(75, 75, 75)
            : ccc3(155, 220, 255)
    );
}

// ============================================================
// EDITOR UI
// ============================================================

class $modify(ArtStudioEditorUI, EditorUI) {
    struct Fields {
        int m_brushTouchID = -1;
        int m_shapeTouchID = -1;
        int m_lassoTouchID = -1;

        int m_brushLastCellX = 0;
        int m_brushLastCellY = 0;
        bool m_brushHasLastCell = false;

        CCDrawNode* m_brushPreviewNode = nullptr;

        geode::Ref<CCArray> m_savedSelection = nullptr;
    };


    // ========================================================
    // SELECTION
    // ========================================================

    void captureTabSelection() {
        auto saved = CCArray::create();
        if (!saved) return;

        auto addUnique = [saved](GameObject* object) {
            if (!object) return;

            if (saved->indexOfObject(object) == UINT_MAX) {
                saved->addObject(object);
            }
        };

        if (m_selectedObject) {
            addUnique(m_selectedObject);
        }

        if (m_selectedObjects) {
            for (int i = 0; i < m_selectedObjects->count(); i++) {
                auto object = static_cast<GameObject*>(
                    m_selectedObjects->objectAtIndex(i)
                );

                addUnique(object);
            }
        }

        m_fields->m_savedSelection = saved;
    }


    void restoreTabSelection() {
        auto saved = m_fields->m_savedSelection;

        if (!saved || saved->count() == 0) return;
        if (!m_editorLayer || !m_editorLayer->m_objectLayer) return;

        auto validObjects = CCArray::create();
        if (!validObjects) return;

        for (int i = 0; i < saved->count(); i++) {
            auto object = static_cast<GameObject*>(
                saved->objectAtIndex(i)
            );

            if (!object) continue;

            if (object->getParent() != m_editorLayer->m_objectLayer) {
                continue;
            }

            validObjects->addObject(object);
        }

        if (validObjects->count() > 0) {
            this->changeSelectedObjects(validObjects, true);
        }
    }


    // ========================================================
    // OBJECT BRUSH PREVIEW
    // ========================================================

    void drawBrushPreview(
        cocos2d::CCPoint snappedPosition,
        size_t selected
    ) {
        if (!m_fields->m_brushPreviewNode) return;
        if (selected >= g_brushStampGroups.size()) return;

        auto preview = m_fields->m_brushPreviewNode;
        preview->clear();

        auto const& stamp = g_brushStampGroups[selected];

        auto outlineColor = ccc4f(0.15f, 0.85f, 1.f, 0.95f);

        for (auto objectIndex : stamp) {
            if (objectIndex >= g_brushSetBounds.size()) continue;

            auto const& bounds = g_brushSetBounds[objectIndex];

            float centerX =
                snappedPosition.x +
                bounds.relativeX +
                bounds.offsetX;

            float centerY =
                snappedPosition.y +
                bounds.relativeY +
                bounds.offsetY;

            float halfWidth = bounds.width * 0.5f;
            float halfHeight = bounds.height * 0.5f;

            CCPoint points[4] = {
                ccp(centerX - halfWidth, centerY - halfHeight),
                ccp(centerX + halfWidth, centerY - halfHeight),
                ccp(centerX + halfWidth, centerY + halfHeight),
                ccp(centerX - halfWidth, centerY + halfHeight)
            };

            for (int i = 0; i < 4; i++) {
                preview->drawSegment(
                    points[i],
                    points[(i + 1) % 4],
                    1.5f,
                    outlineColor
                );
            }
        }
    }


    void clearBrushPreview() {
        if (m_fields->m_brushPreviewNode) {
            m_fields->m_brushPreviewNode->clear();
        }
    }


    // ========================================================
    // OBJECT BRUSH PLACEMENT
    // ========================================================

    void stampBrushCell(cocos2d::CCPoint snappedPosition) {
        if (!g_brushActive || g_brushSetData.empty()) return;
        if (g_brushStampGroups.empty()) return;

        if (!m_editorLayer || !m_editorLayer->m_objectLayer) return;
        if (!m_editorLayer->m_drawGridLayer) return;

        size_t selected = 0;

        if (g_brushRandomMode) {
            std::uniform_int_distribution<size_t> pick(
                0,
                g_brushStampGroups.size() - 1
            );

            selected = pick(g_brushRandom);
        }
        else {
            selected =                g_brushSequentialIndex % g_brushStampGroups.size();

            g_brushSequentialIndex++;
        }

        auto const& stamp = g_brushStampGroups[selected];

        if (stamp.empty()) return;

        drawBrushPreview(snappedPosition, selected);

        float gridSize = m_editorLayer->m_drawGridLayer->m_gridSize;
        if (gridSize <= 0.f) return;

        auto anchorPosition = this->getGridSnappedPos(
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

        if (m_selectedObjects) {
            for (int i = 0; i < m_selectedObjects->count(); i++) {
                auto object = static_cast<GameObject*>(
                    m_selectedObjects->objectAtIndex(i)
                );

                if (object) oldSelection.push_back(object);
            }
        }

        if (m_selectedObject &&
            std::find(
                oldSelection.begin(),
                oldSelection.end(),
                m_selectedObject
            ) == oldSelection.end()) {
            oldSelection.push_back(m_selectedObject);
        }

        this->pasteObjects(objectData, false, false);

        std::vector<GameObject*> pastedObjects;

        if (m_selectedObjects) {
            for (int i = 0; i < m_selectedObjects->count(); i++) {
                auto object = static_cast<GameObject*>(
                    m_selectedObjects->objectAtIndex(i)
                );

                if (!object) continue;

                if (std::find(
                    oldSelection.begin(),
                    oldSelection.end(),
                    object
                ) != oldSelection.end()) {
                    continue;
                }

                if (std::find(
                    pastedObjects.begin(),
                    pastedObjects.end(),
                    object
                ) == pastedObjects.end()) {
                    pastedObjects.push_back(object);
                }
            }
        }

        if (pastedObjects.empty() && m_selectedObject) {
            if (std::find(
                oldSelection.begin(),
                oldSelection.end(),
                m_selectedObject
            ) == oldSelection.end()) {
                pastedObjects.push_back(m_selectedObject);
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
                    m_editorLayer->groupStickyObjects(linkedObjects);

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


    void paintAtTouch(
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        if (!m_editorLayer ||
            !m_editorLayer->m_objectLayer ||
            !m_editorLayer->m_drawGridLayer) {
            return;
        }

        auto glPoint = CCDirector::get()->convertToGL(
            touch->getLocationInView()
        );

        auto editorWorld = this->convertToWorldSpace(glPoint);

        auto objectPoint =
            m_editorLayer->m_objectLayer->convertToNodeSpace(editorWorld);

        auto snapped = this->getGridSnappedPos(objectPoint);

        float gridSize = m_editorLayer->m_drawGridLayer->m_gridSize;
        if (gridSize <= 0.f) return;

        int cellX = static_cast<int>(
            std::lround((snapped.x - gridSize * 0.5f) / gridSize)
        );

        int cellY = static_cast<int>(
            std::lround((snapped.y - gridSize * 0.5f) / gridSize)
        );

        if (!m_fields->m_brushHasLastCell) {
            stampBrushCell(snapped);

            m_fields->m_brushLastCellX = cellX;
            m_fields->m_brushLastCellY = cellY;
            m_fields->m_brushHasLastCell = true;
            return;
        }

        int x0 = m_fields->m_brushLastCellX;
        int y0 = m_fields->m_brushLastCellY;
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

            stampBrushCell(this->getGridSnappedPos(cellPosition));
        }

        m_fields->m_brushLastCellX = cellX;
        m_fields->m_brushLastCellY = cellY;
    }


    // ========================================================
    // SHAPE EDITOR INPUT
    // ========================================================

    void addShapePointAtTouch(cocos2d::CCTouch* touch) {
        if (!m_editorLayer || !m_editorLayer->m_objectLayer) return;

        auto glPoint = CCDirector::get()->convertToGL(
            touch->getLocationInView()
        );

        auto editorWorld = this->convertToWorldSpace(glPoint);

        auto objectPoint =
            m_editorLayer->m_objectLayer->convertToNodeSpace(editorWorld);

        shapeEditorAddPoint({
            objectPoint.x,
            objectPoint.y
        });
    }


    void addPresetPointAtTouch(
        cocos2d::CCTouch* touch,
        bool firstPoint
    ) {
        if (!m_editorLayer || !m_editorLayer->m_objectLayer) {
            return;
        }

        auto glPoint = CCDirector::get()->convertToGL(
            touch->getLocationInView()
        );

        auto editorWorld = this->convertToWorldSpace(glPoint);

        auto objectPoint =
            m_editorLayer->m_objectLayer->convertToNodeSpace(
                editorWorld
            );

        ShapePoint point = {
            objectPoint.x,
            objectPoint.y
        };

        if (firstPoint) {
            shape_presets::begin(point);
        }
        else {
            shape_presets::move(point);
        }
    }


    // ========================================================
    // LASSO TOOL INPUT
    // ========================================================

    void addLassoPointAtTouch(
        cocos2d::CCTouch* touch,
        bool firstPoint
    ) {
        if (!m_editorLayer || !m_editorLayer->m_objectLayer) return;

        auto glPoint = CCDirector::get()->convertToGL(
            touch->getLocationInView()
        );

        auto editorWorld = this->convertToWorldSpace(glPoint);        auto objectPoint =
            m_editorLayer->m_objectLayer->convertToNodeSpace(editorWorld);

        ShapePoint point = {
            objectPoint.x,
            objectPoint.y
        };

        if (firstPoint) {
            lasso_tool::begin(point);
        }
        else {
            lasso_tool::move(point);
        }
    }


    // ========================================================
    // TOUCH HANDLING
    // ========================================================

    bool ccTouchBegan(
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        // Shape Presets.
        if (shape_presets::isActive()) {
            if (m_fields->m_shapeTouchID != -1) {
                return true;
            }

            if (!m_editorLayer || !m_editorLayer->m_objectLayer) {
                return true;
            }

            m_fields->m_shapeTouchID = touch->getID();

            addPresetPointAtTouch(touch, true);

            return true;
        }

        // Lasso Tool.
        if (lasso_tool::isActive()) {
            if (m_fields->m_lassoTouchID != -1) return true;
            if (!m_editorLayer || !m_editorLayer->m_objectLayer) return true;

            m_fields->m_lassoTouchID = touch->getID();
            addLassoPointAtTouch(touch, true);

            return true;
        }

        // Редактирование готовой фигуры.
        if (g_shapeEditorEditing) {
            if (m_fields->m_shapeTouchID != -1) return true;

            if (!m_editorLayer || !m_editorLayer->m_objectLayer) {
                return EditorUI::ccTouchBegan(touch, event);
            }

            auto glPoint = CCDirector::get()->convertToGL(
                touch->getLocationInView()
            );

            auto editorWorld = this->convertToWorldSpace(glPoint);

            auto objectPoint =
                m_editorLayer->m_objectLayer->convertToNodeSpace(editorWorld);

            if (shapeEditorBeginEdit({
                objectPoint.x,
                objectPoint.y
            })) {
                m_fields->m_shapeTouchID = touch->getID();
                return true;
            }

            return EditorUI::ccTouchBegan(touch, event);
        }

        // Создание фигуры.
        if (g_shapeEditorActive) {
            if (m_fields->m_shapeTouchID != -1) return true;

            m_fields->m_shapeTouchID = touch->getID();
            addShapePointAtTouch(touch);

            return true;
        }

        if (!g_brushActive) {
            return EditorUI::ccTouchBegan(touch, event);
        }

        if (m_fields->m_brushTouchID != -1) return true;

        m_fields->m_brushTouchID = touch->getID();
        m_fields->m_brushHasLastCell = false;

        paintAtTouch(touch, event);

        return true;
    }


    void ccTouchMoved(
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        // Shape Presets.
        if (
            shape_presets::isActive() &&
            touch->getID() == m_fields->m_shapeTouchID
        ) {
            addPresetPointAtTouch(touch, false);
            return;
        }

        // Lasso Tool.
        if (
            lasso_tool::isActive() &&
            touch->getID() == m_fields->m_lassoTouchID
        ) {
            addLassoPointAtTouch(touch, false);
            return;
        }

        // Перетаскивание вершины или контрольной точки.
        if (
            g_shapeEditorEditing &&
            touch->getID() == m_fields->m_shapeTouchID
        ) {
            if (!m_editorLayer || !m_editorLayer->m_objectLayer) return;

            auto glPoint = CCDirector::get()->convertToGL(
                touch->getLocationInView()
            );

            auto editorWorld = this->convertToWorldSpace(glPoint);

            auto objectPoint =
                m_editorLayer->m_objectLayer->convertToNodeSpace(editorWorld);

            shapeEditorMoveEdit({
                objectPoint.x,
                objectPoint.y
            });

            return;
        }

        if (
            g_shapeEditorActive &&
            touch->getID() == m_fields->m_shapeTouchID
        ) {
            return;
        }

        if (
            !g_brushActive ||
            touch->getID() != m_fields->m_brushTouchID
        ) {
            EditorUI::ccTouchMoved(touch, event);
            return;
        }

        paintAtTouch(touch, event);
    }


    void ccTouchEnded(
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        // Shape Presets.
        if (
            shape_presets::isActive() &&
            touch->getID() == m_fields->m_shapeTouchID
        ) {
            addPresetPointAtTouch(touch, false);

            shape_presets::end();
            updatePresetButtonVisual();

            m_fields->m_shapeTouchID = -1;

            return;
        }

        // Lasso Tool.
        if (
            lasso_tool::isActive() &&
            touch->getID() == m_fields->m_lassoTouchID
        ) {
            addLassoPointAtTouch(touch, false);
            m_fields->m_lassoTouchID = -1;

            if (!lasso_tool::finish()) {
                log::warn(
                    "Allium Plus: Lasso could not create a valid shape"
                );
            }

            return;
        }

        if (
            g_shapeEditorEditing &&
            touch->getID() == m_fields->m_shapeTouchID
        ) {
            shapeEditorEndEdit();
            m_fields->m_shapeTouchID = -1;

            return;
        }

        if (touch->getID() == m_fields->m_shapeTouchID) {
            m_fields->m_shapeTouchID = -1;
            return;
        }

        if (
            !g_brushActive ||
            touch->getID() != m_fields->m_brushTouchID
        ) {
            EditorUI::ccTouchEnded(touch, event);
            return;
        }

        m_fields->m_brushTouchID = -1;
        m_fields->m_brushHasLastCell = false;

        clearBrushPreview();
    }


    // ========================================================
    // INITIALIZATION
    // ========================================================

    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) return false;

        g_brushActive = false;
        g_shapeEditorActive = false;
        g_shapeEditorEditing = false;

        g_brushButtonBackground = nullptr;
        g_brushPreviewNode = nullptr;
        g_shapePreviewNode = nullptr;

        m_fields->m_brushTouchID = -1;
        m_fields->m_shapeTouchID = -1;
        m_fields->m_lassoTouchID = -1;
        m_fields->m_brushHasLastCell = false;
        m_fields->m_brushPreviewNode = nullptr;
        m_fields->m_savedSelection = nullptr;

        // Сбрасываем ссылки preview от предыдущего редактора.
        lasso_tool::setPreviewNode(nullptr);
        lasso_tool::setActive(false);

        shape_presets::setPreviewNode(nullptr);
        shape_presets::setActive(false);
        shape_presets::cancel();
        updateLassoButtonVisual();
        updatePresetButtonVisual();

        if (m_editorLayer && m_editorLayer->m_objectLayer) {
            // Object Brush preview.
            auto preview = CCDrawNode::create();

            if (preview) {
                m_fields->m_brushPreviewNode = preview;
                g_brushPreviewNode = preview;

                m_editorLayer->m_objectLayer->addChild(
                    preview,
                    1000000
                );
            }

            // Shape Editor preview.
            auto shapePreview = CCDrawNode::create();

            if (shapePreview) {
                g_shapePreviewNode = shapePreview;

                m_editorLayer->m_objectLayer->addChild(
                    shapePreview,
                    1000001
                );
            }

            // Shape Presets preview.
            auto presetPreview = CCDrawNode::create();

            if (presetPreview) {
                shape_presets::setPreviewNode(presetPreview);

                m_editorLayer->m_objectLayer->addChild(
                    presetPreview,
                    1000002
                );
            }

            // Lasso preview.
            auto lassoPreview = CCDrawNode::create();

            if (lassoPreview) {
                lasso_tool::setPreviewNode(lassoPreview);

                m_editorLayer->m_objectLayer->addChild(
                    lassoPreview,
                    1000003
                );
            }
        }

        auto buildMode = alpha::editor_tabs::BuildTab::get();
        if (!buildMode) {
            log::warn("Allium Plus: Build mode not found");
            return true;
        }

        for (auto const& tab : buildMode->getAllTabs()) {
            if (!tab) continue;

            auto tabNode = tab->getNode();
            if (!tabNode) continue;

            tabNode->addEventListener(
                alpha::editor_tabs::Tab::SwitchTabEvent(tab.get()),
                [this](bool show) {
                    if (!show) {
                        captureTabSelection();
                    }
                }
            );
        }

        std::vector<geode::Ref<CCNode>> buttons;

        auto addToolButton = [&buttons](
            char const* iconName,
            char const* buttonID,
            std::function<void(CCMenuItemSpriteExtra*)> callback
        ) {
            auto background = CCSprite::create(
                "alk.allium/NeutralButton.png"
            );

            auto icon = CCSprite::createWithSpriteFrameName(iconName);

            if (!background || !icon) {
                log::warn(
                    "Allium Plus: failed to load toolbar sprite '{}'",
                    iconName
                );
                return;
            }

            background->setColor(ccc3(155, 220, 255));
            icon->setScale(0.82f);

            background->addChildAtPosition(
                icon,
                Anchor::Center,
                ccp(0.f, 0.f)
            );

            if (std::string(buttonID) == "allium-plus-object-brush") {
                g_brushButtonBackground = background;
            }
            else if (std::string(buttonID) == "allium-plus-lasso-tool") {
                g_lassoButtonBackground = background;
            }
            else if (std::string(buttonID) == "allium-plus-shape-presets") {
                g_presetButtonBackground = background;
            }

            auto button = CCMenuItemExt::createSpriteExtra(
                background,
                [callback](CCMenuItemSpriteExtra* sender) {
                    callback(sender);
                }
            );

            button->setID(buttonID);
            buttons.push_back(button);
        };


        // Object Settings.
        addToolButton(
            "alk.allium/SettingIcon.png",
            "allium-plus-object-settings",
            [](CCMenuItemSpriteExtra*) {
                if (auto popup = ArtStudioPopup::create()) {
                    popup->show();
                }
            }
        );


        // Object Brush.
        addToolButton(
            "alk.allium/BrushIcon.png",
            "allium-plus-object-brush",
            [this](CCMenuItemSpriteExtra*) {
                if (!g_brushActive) {
                    if (!loadSelectedBrushSet()) {
                        if (auto popup = ObjectBrushPopup::create()) {
                            popup->show();
                        }
                        return;
                    }

                    g_brushSequentialIndex = 0;
                    g_brushActive = true;
                }
                else {
                    g_brushActive = false;
                    clearBrushPreview();
                }

                updateBrushButtonVisual();
            }
        );


        // Object Brush Settings.
        addToolButton(
            "alk.allium/SettingIcon.png",
            "allium-plus-brush-settings",
            [](CCMenuItemSpriteExtra*) {
                if (auto popup = ObjectBrushPopup::create()) {
                    popup->show();
                }
            }
        );


        // Shape Editor.
        addToolButton(
            "alk.allium/BezierIcon.png",
            "allium-plus-shape-editor",
            [](CCMenuItemSpriteExtra*) {
                if (auto popup = ShapeEditorPopup::create()) {
                    popup->show();
                }
            }
        );


        // Shape Presets.
        addToolButton(
            "alk.allium/BezierIcon.png",
            "allium-plus-shape-presets",
            [](CCMenuItemSpriteExtra*) {
                if (shape_presets::isActive()) {
                    shape_presets::setActive(false);
                    shape_presets::cancel();
                    updatePresetButtonVisual();
                    return;
                }

                if (auto popup = ShapePresetsPopup::create()) {
                    popup->show();
                }
            }
        );


        // Lasso Tool.
        addToolButton(
            "alk.allium/BezierIcon.png",
            "allium-plus-lasso-tool",
            [this](CCMenuItemSpriteExtra*) {
                bool enable = !lasso_tool::isActive();

                if (enable) {
                    g_brushActive = false;
                    clearBrushPreview();
                    updateBrushButtonVisual();

                    shape_presets::setActive(false);
                    shape_presets::cancel();
                }

                lasso_tool::setActive(enable);
                updateLassoButtonVisual();
                updatePresetButtonVisual();
            }
        );


        // Text Studio.
        addToolButton(
            "alk.allium/TextIcon.png",
            "allium-plus-text-studio",
            [](CCMenuItemSpriteExtra*) {
                if (auto popup = TextStudioPopup::create()) {
                    popup->show();
                }
            }
        );


        // Create toolbar.
        auto tabNode = alpha::editor_tabs::EditorTab::create(buttons);

        if (!tabNode) {
            log::warn("Allium Plus: failed to create toolbar tab");
            return true;
        }

        tabNode->setID("allium-plus-tab-bar");

        CCNode* icon = CCSprite::create(
            "allium-plus-tab.png"_spr
        );

        if (icon) {
            icon->setScale(0.65f);
        }
        else {
            log::warn("Allium Plus: failed to load custom tab icon");
            icon = geode::Label::create("AP", "bigFont.fnt");
        }

        auto artStudioTab = buildMode->createTab(
            "allium-plus-tab",
            tabNode,
            icon,
            100
        );

        tabNode->addEventListener(
            alpha::editor_tabs::Tab::SwitchTabEvent(artStudioTab),
            [this](bool show) {
                if (show) {
                    restoreTabSelection();
                }
                else {
                    g_brushActive = false;
                    g_shapeEditorActive = false;
                    g_shapeEditorEditing = false;

                    lasso_tool::setActive(false);
                    updateLassoButtonVisual();

                    m_fields->m_brushTouchID = -1;
                    m_fields->m_lassoTouchID = -1;
                    m_fields->m_shapeTouchID = -1;

                    shape_presets::setActive(false);
                    shape_presets::cancel();
                    updatePresetButtonVisual();

                    m_fields->m_brushHasLastCell = false;

                    clearBrushPreview();

                    updateBrushButtonVisual();
                }
            }
        );

        updateBrushButtonVisual();
        updateLassoButtonVisual();
        updatePresetButtonVisual();

        log::info("Allium Plus toolbar initialized!");

        return true;
    }
};            auto shapePreview = CCDrawNode::create();

            if (shapePreview) {
                g_shapePreviewNode = shapePreview;

                m_editorLayer->m_objectLayer->addChild(
                    shapePreview,
                    1000001
                );
            }

            // Lasso Tool preview.
            auto lassoPreview = CCDrawNode::create();

            if (lassoPreview) {
                m_editorLayer->m_objectLayer->addChild(
                    lassoPreview,
                    1000002
                );

                lasso_tool::setPreviewNode(lassoPreview);
            }

            // Shape Presets preview.
            auto presetPreview = CCDrawNode::create();

            if (presetPreview) {
                m_editorLayer->m_objectLayer->addChild(
                    presetPreview,
                    1000003
                );

                shape_presets::setPreviewNode(presetPreview);
            }
        }

        auto buildMode = alpha::editor_tabs::getMode(
            alpha::editor_tabs::Build
        );

        if (!buildMode) {
            log::warn("Allium Plus: Build mode not found");
            return true;
        }

        for (auto const& tab : buildMode->getAllTabs()) {
            if (!tab) continue;

            auto tabNode = tab->getNode();
            if (!tabNode) continue;

            tabNode->addEventListener(
                alpha::editor_tabs::Tab::SwitchTabEvent(tab.get()),
                [this](bool show) {
                    if (!show) {
                        captureTabSelection();
                    }
                }
            );
        }

        std::vector<geode::Ref<CCNode>> buttons;

        auto addToolButton = [&buttons](
            char const* iconName,
            char const* buttonID,
            std::function<void(CCMenuItemSpriteExtra*)> callback
        ) {
            auto background = CCSprite::create(
                "alk.allium/NeutralButton.png"
            );

            auto icon = CCSprite::createWithSpriteFrameName(iconName);

            if (!background || !icon) {
                log::warn(
                    "Allium Plus: failed to load toolbar sprite '{}'",
                    iconName
                );
                return;
            }

            background->setColor(ccc3(155, 220, 255));
            icon->setScale(0.82f);

            background->addChildAtPosition(
                icon,
                Anchor::Center,
                ccp(0.f, 0.f)
            );

            if (std::string(buttonID) == "allium-plus-object-brush") {
                g_brushButtonBackground = background;
            }
            else if (std::string(buttonID) == "allium-plus-lasso-tool") {
                g_lassoButtonBackground = background;
            }
            else if (std::string(buttonID) == "allium-plus-shape-presets") {
                g_presetButtonBackground = background;
            }

            auto button = CCMenuItemExt::createSpriteExtra(
                background,
                [callback](CCMenuItemSpriteExtra* sender) {
                    callback(sender);
                }
            );

            button->setID(buttonID);
            buttons.push_back(button);
        };


        // Object Settings.
        addToolButton(
            "alk.allium/SettingIcon.png",
            "allium-plus-object-settings",
            [](CCMenuItemSpriteExtra*) {
                if (auto popup = ArtStudioPopup::create()) {
                    popup->show();
                }
            }
        );


        // Object Brush.
        addToolButton(
            "alk.allium/BrushIcon.png",
            "allium-plus-object-brush",
            [this](CCMenuItemSpriteExtra*) {
                if (!g_brushActive) {
                    if (!loadSelectedBrushSet()) {
                        if (auto popup = ObjectBrushPopup::create()) {
                            popup->show();
                        }
                        return;
                    }

                    g_brushSequentialIndex = 0;
                    g_brushActive = true;
                }
                else {
                    g_brushActive = false;
                    clearBrushPreview();
                }

                updateBrushButtonVisual();
            }
        );


        // Object Brush Settings.
        addToolButton(
            "alk.allium/SettingIcon.png",
            "allium-plus-brush-settings",
            [](CCMenuItemSpriteExtra*) {
                if (auto popup = ObjectBrushPopup::create()) {
                    popup->show();
                }
            }
        );


        // Shape Editor.
        addToolButton(
            "alk.allium/BezierIcon.png",
            "allium-plus-shape-editor",
            [](CCMenuItemSpriteExtra*) {
                if (auto popup = ShapeEditorPopup::create()) {
                    popup->show();
                }
            }
        );


        // Shape Presets.
        addToolButton(
            "alk.allium/BezierIcon.png",
            "allium-plus-shape-presets",
            [](CCMenuItemSpriteExtra*) {
                if (shape_presets::isActive()) {
                    shape_presets::setActive(false);
                    shape_presets::cancel();
                    updatePresetButtonVisual();
                    return;
                }

                if (auto popup = ShapePresetsPopup::create()) {
                    popup->show();
                }
            }
        );


        // Lasso Tool.
        addToolButton(
            "alk.allium/BezierIcon.png",
            "allium-plus-lasso-tool",
            [this](CCMenuItemSpriteExtra*) {
                bool enable = !lasso_tool::isActive();

                if (enable) {
                    g_brushActive = false;
                    clearBrushPreview();
                    updateBrushButtonVisual();

                    shape_presets::setActive(false);
                    shape_presets::cancel();
                }

                lasso_tool::setActive(enable);
                updateLassoButtonVisual();
                updatePresetButtonVisual();
            }
        );


        // Text Studio.
        addToolButton(
            "alk.allium/TextIcon.png",
            "allium-plus-text-studio",
            [](CCMenuItemSpriteExtra*) {
                if (auto popup = TextStudioPopup::create()) {
                    popup->show();
                }
            }
        );


        // Create toolbar.
        auto tabNode = alpha::editor_tabs::EditorTab::create(buttons);

        if (!tabNode) {
            log::warn("Allium Plus: failed to create toolbar tab");
            return true;
        }

        tabNode->setID("allium-plus-tab-bar");

        CCNode* icon = CCSprite::create(
            "allium-plus-tab.png"_spr
        );

        if (icon) {
            icon->setScale(0.65f);
        }
        else {
            log::warn("Allium Plus: failed to load custom tab icon");
            icon = geode::Label::create("AP", "bigFont.fnt");
        }

        auto artStudioTab = buildMode->createTab(
            "allium-plus-tab",
            tabNode,
            icon,
            100
        );

        tabNode->addEventListener(
            alpha::editor_tabs::Tab::SwitchTabEvent(artStudioTab),
            [this](bool show) {
                if (show) {
                    restoreTabSelection();
                }
                else {
                    g_brushActive = false;
                    g_shapeEditorActive = false;
                    g_shapeEditorEditing = false;

                    lasso_tool::setActive(false);
                    updateLassoButtonVisual();

                    m_fields->m_brushTouchID = -1;
                    m_fields->m_lassoTouchID = -1;
                    m_fields->m_shapeTouchID = -1;

                    shape_presets::setActive(false);
                    shape_presets::cancel();
                    updatePresetButtonVisual();

                    m_fields->m_brushHasLastCell = false;

                    clearBrushPreview();

                    updateBrushButtonVisual();
                }
            }
        );

        updateBrushButtonVisual();
        updateLassoButtonVisual();
        updatePresetButtonVisual();

        log::info("Allium Plus toolbar initialized!");

        return true;
    }
};
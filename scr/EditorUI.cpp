#include "ArtStudioCore.hpp"
#include "ArtStudioPopup.hpp"
#include "ObjectBrushPopup.hpp"
#include "LayoutBrushPopup.hpp"

class $modify(ArtStudioEditorUI, EditorUI) {
    struct Fields {
        int m_brushTouchID = -1;

        int m_brushLastCellX = 0;
        int m_brushLastCellY = 0;
        bool m_brushHasLastCell = false;

        int m_layoutLastCellX = 0;
        int m_layoutLastCellY = 0;
        bool m_layoutHasLastCell = false;
        bool m_layoutLastWasDiagonal = false;

        cocos2d::CCPoint m_layoutLastRawPoint =
            cocos2d::CCPointZero;

        std::set<std::pair<int, int>> m_layoutPaintedCells;

        CCDrawNode* m_brushPreviewNode = nullptr;

        geode::Ref<CCArray> m_savedSelection = nullptr;
    };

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
            selected =
                g_brushSequentialIndex % g_brushStampGroups.size();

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

    void addLayoutCellToBatch(
        std::string& objectData,
        int cellX,
        int cellY,
        int directionX,
        int directionY,
        float gridSize
    ) {
        auto cell = std::make_pair(cellX, cellY);

        if (!m_fields->m_layoutPaintedCells.insert(cell).second) {
            return;
        }

        bool diagonal = directionX != 0 && directionY != 0;

        bool useSlope = diagonal && !g_layoutSlopeTemplate.empty();

        std::string const& source = useSlope
            ? g_layoutSlopeTemplate
            : g_layoutBlockTemplate;

        if (source.empty()) return;

        float turn = 0.f;

        if (useSlope) {
            if (directionX < 0 && directionY > 0) {
                turn = 90.f;
            }
            else if (directionX < 0 && directionY < 0) {
                turn = 180.f;
            }
            else if (directionX > 0 && directionY < 0) {
                turn = 270.f;
            }
        }

        float offsetX = useSlope
            ? g_layoutSlopeOffsetX
            : g_layoutBlockOffsetX;

        float offsetY = useSlope
            ? g_layoutSlopeOffsetY
            : g_layoutBlockOffsetY;

        float radians = turn * (3.14159265f / 180.f);

        float rotatedOffsetX =
            offsetX * std::cos(radians) -
            offsetY * std::sin(radians);

        float rotatedOffsetY =
            offsetX * std::sin(radians) +
            offsetY * std::cos(radians);

        auto visualCenter = ccp(
            (cellX + 0.5f) * gridSize,
            (cellY + 0.5f) * gridSize
        );

        auto objectPosition = ccp(
            visualCenter.x - rotatedOffsetX,
            visualCenter.y - rotatedOffsetY
        );

        auto object = setBrushObjectPosition(
            source,
            objectPosition
        );

        if (useSlope) {
            object = setLayoutObjectRotation(
                object,
                std::fmod(
                    g_layoutSlopeBaseRotation + turn + 360.f,
                    360.f
                )
            );
        }

        objectData += object + ";";
    }

    void paintLayoutAtTouch(
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        if (!m_editorLayer ||
            !m_editorLayer->m_objectLayer ||
            !m_editorLayer->m_drawGridLayer) {
            return;
        }

        float gridSize = m_editorLayer->m_drawGridLayer->m_gridSize;
        if (gridSize <= 0.f) return;

        auto glPoint = CCDirector::get()->convertToGL(
            touch->getLocationInView()
        );

        auto editorWorld = this->convertToWorldSpace(glPoint);

        auto objectPoint =
            m_editorLayer->m_objectLayer->convertToNodeSpace(editorWorld);

        auto snapped = this->getGridSnappedPos(objectPoint);

        int cellX = static_cast<int>(
            std::lround((snapped.x - gridSize * 0.5f) / gridSize)
        );

        int cellY = static_cast<int>(
            std::lround((snapped.y - gridSize * 0.5f) / gridSize)
        );

        std::string objectData;

        if (!m_fields->m_layoutHasLastCell) {
            addLayoutCellToBatch(
                objectData,
                cellX,
                cellY,
                0,
                0,
                gridSize
            );

            m_fields->m_layoutLastCellX = cellX;
            m_fields->m_layoutLastCellY = cellY;
            m_fields->m_layoutLastRawPoint = objectPoint;
            m_fields->m_layoutHasLastCell = true;
            m_fields->m_layoutLastWasDiagonal = false;
        }
        else {
            int x0 = m_fields->m_layoutLastCellX;
            int y0 = m_fields->m_layoutLastCellY;
            int x1 = cellX;
            int y1 = cellY;

            if (x0 == x1 && y0 == y1) {
                return;
            }

            float rawDX =
                objectPoint.x - m_fields->m_layoutLastRawPoint.x;

            float rawDY =
                objectPoint.y - m_fields->m_layoutLastRawPoint.y;

            float absDX = std::fabs(rawDX);
            float absDY = std::fabs(rawDY);

            float dominant = std::max(absDX, absDY);
            float minor = std::min(absDX, absDY);

            float ratio = dominant > 0.001f
                ? minor / dominant
                : 0.f;

            if (ratio >= 0.30f) {
                m_fields->m_layoutLastWasDiagonal = true;
            }
            else if (ratio <= 0.12f) {
                m_fields->m_layoutLastWasDiagonal = false;
            }

            bool segmentIsDiagonal =
                dominant > gridSize * 0.02f &&
                minor > gridSize * 0.015f &&
                m_fields->m_layoutLastWasDiagonal;

            int directionX = segmentIsDiagonal
                ? (rawDX > 0.f ? 1 : -1)
                : 0;

            int directionY = segmentIsDiagonal
                ? (rawDY > 0.f ? 1 : -1)
                : 0;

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

                addLayoutCellToBatch(
                    objectData,
                    x0,
                    y0,
                    directionX,
                    directionY,
                    gridSize
                );
            }

            m_fields->m_layoutLastCellX = cellX;
            m_fields->m_layoutLastCellY = cellY;
            m_fields->m_layoutLastRawPoint = objectPoint;
        }

        if (!objectData.empty()) {
            this->pasteObjects(objectData, false, false);
        }
    }

    bool ccTouchBegan(
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        if (!g_brushActive && !g_layoutBrushActive) {
            return EditorUI::ccTouchBegan(touch, event);
        }

        if (m_fields->m_brushTouchID != -1) return true;

        m_fields->m_brushTouchID = touch->getID();
        m_fields->m_brushHasLastCell = false;
        m_fields->m_layoutHasLastCell = false;
        m_fields->m_layoutLastWasDiagonal = false;
        m_fields->m_layoutPaintedCells.clear();

        if (g_layoutBrushActive) {
            paintLayoutAtTouch(touch, event);
        }
        else {
            paintAtTouch(touch, event);
        }

        return true;
    }

    void ccTouchMoved(
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        if ((!g_brushActive && !g_layoutBrushActive) ||
            touch->getID() != m_fields->m_brushTouchID) {
            EditorUI::ccTouchMoved(touch, event);
            return;
        }

        if (g_layoutBrushActive) {
            paintLayoutAtTouch(touch, event);
        }
        else {
            paintAtTouch(touch, event);
        }
    }

    void ccTouchEnded(
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        if ((!g_brushActive && !g_layoutBrushActive) ||
            touch->getID() != m_fields->m_brushTouchID) {
            EditorUI::ccTouchEnded(touch, event);
            return;
        }

        m_fields->m_brushTouchID = -1;
        m_fields->m_brushHasLastCell = false;
        m_fields->m_layoutHasLastCell = false;
        m_fields->m_layoutLastWasDiagonal = false;
        m_fields->m_layoutPaintedCells.clear();

        clearBrushPreview();
    }

    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) return false;

        g_brushActive = false;
        g_layoutBrushActive = false;

        g_brushButtonBackground = nullptr;
        g_layoutBrushButtonBackground = nullptr;
        g_brushPreviewNode = nullptr;

        loadLayoutBrushTemplates();

        m_fields->m_brushTouchID = -1;
        m_fields->m_brushHasLastCell = false;
        m_fields->m_layoutHasLastCell = false;
        m_fields->m_layoutLastWasDiagonal = false;
        m_fields->m_brushPreviewNode = nullptr;
        m_fields->m_savedSelection = nullptr;

        if (m_editorLayer && m_editorLayer->m_objectLayer) {
            auto preview = CCDrawNode::create();

            if (preview) {
                m_fields->m_brushPreviewNode = preview;
                g_brushPreviewNode = preview;

                m_editorLayer->m_objectLayer->addChild(
                    preview,
                    1000000
                );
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
            else if (
                std::string(buttonID) == "allium-plus-layout-brush"
            ) {
                g_layoutBrushButtonBackground = background;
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

        addToolButton(
            "alk.allium/SettingIcon.png",
            "allium-plus-object-settings",
            [](CCMenuItemSpriteExtra*) {
                if (auto popup = ArtStudioPopup::create()) {
                    popup->show();
                }
            }
        );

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

                    g_layoutBrushActive = false;
                    g_brushSequentialIndex = 0;
                    g_brushActive = true;
                }
                else {
                    g_brushActive = false;
                    clearBrushPreview();
                }

                updateBrushButtonVisual();
                updateLayoutBrushButtonVisual();
            }
        );

        addToolButton(
            "alk.allium/SettingIcon.png",
            "allium-plus-brush-settings",
            [](CCMenuItemSpriteExtra*) {
                if (auto popup = ObjectBrushPopup::create()) {
                    popup->show();
                }
            }
        );

        addToolButton(
            "alk.allium/BrushIcon.png",
            "allium-plus-layout-brush",
            [this](CCMenuItemSpriteExtra*) {
                loadLayoutBrushTemplates();

                if (!g_layoutBrushActive) {
                    if (g_layoutBlockTemplate.empty()) {
                        if (auto popup = LayoutBrushPopup::create()) {
                            popup->show();
                        }
                        return;
                    }

                    g_brushActive = false;
                    g_layoutBrushActive = true;
                    m_fields->m_layoutPaintedCells.clear();
                }
                else {
                    g_layoutBrushActive = false;
                    m_fields->m_layoutPaintedCells.clear();
                }

                clearBrushPreview();

                updateBrushButtonVisual();
                updateLayoutBrushButtonVisual();
            }
        );

        addToolButton(
            "alk.allium/SettingIcon.png",
            "allium-plus-layout-settings",
            [](CCMenuItemSpriteExtra*) {
                if (auto popup = LayoutBrushPopup::create()) {
                    popup->show();
                }
            }
        );

        auto tabNode = alpha::editor_tabs::EditorTab::create(buttons);

        if (!tabNode) {
            log::warn("Allium Plus: failed to create toolbar tab");
            return true;
        }

        tabNode->setID("allium-plus-tab-bar");

        auto icon = geode::Label::create("AP", "bigFont.fnt");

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
                    g_layoutBrushActive = false;

                    m_fields->m_brushTouchID = -1;
                    m_fields->m_brushHasLastCell = false;
                    m_fields->m_layoutHasLastCell = false;
                    m_fields->m_layoutLastWasDiagonal = false;
                    m_fields->m_layoutPaintedCells.clear();

                    clearBrushPreview();

                    updateBrushButtonVisual();
                    updateLayoutBrushButtonVisual();
                }
            }
        );

        updateBrushButtonVisual();
        updateLayoutBrushButtonVisual();

        log::info("Allium Plus compact toolbar initialized!");

        return true;
    }
};

#include "ArtStudioCore.hpp"

#include "ArtStudioPopup.hpp"
#include "ObjectBrushPopup.hpp"
#include "ShapePresets.hpp"
#include "ShapePresetsPopup.hpp"
#include "ShapeEditorCore.hpp"
#include "LassoTool.hpp"
#include "FillTool.hpp"
#include "ShapeEditorPopup.hpp"
#include "TextStudioPopup.hpp"

#include "ui/ToolBar.hpp"
#include "ui/EditorInput.hpp"


class $modify(ArtStudioEditorUI, EditorUI) {
    struct Fields {
        ArtStudioEditorInputState input;

        geode::Ref<CCArray> savedSelection = nullptr;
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
            for (
                int i = 0;
                i < m_selectedObjects->count();
                i++
            ) {
                auto object = static_cast<GameObject*>(
                    m_selectedObjects->objectAtIndex(i)
                );

                addUnique(object);
            }
        }

        m_fields->savedSelection = saved;
    }


    void restoreTabSelection() {
        auto saved = m_fields->savedSelection;

        if (!saved || saved->count() == 0) return;

        if (
            !m_editorLayer ||
            !m_editorLayer->m_objectLayer
        ) {
            return;
        }

        auto validObjects = CCArray::create();
        if (!validObjects) return;

        for (int i = 0; i < saved->count(); i++) {
            auto object = static_cast<GameObject*>(
                saved->objectAtIndex(i)
            );

            if (!object) continue;

            if (
                object->getParent() !=
                m_editorLayer->m_objectLayer
            ) {
                continue;
            }

            validObjects->addObject(object);
        }

        if (validObjects->count() > 0) {
            this->changeSelectedObjects(
                validObjects,
                true
            );
        }
    }


    // ========================================================
    // TOUCH HANDLING
    // ========================================================

    bool ccTouchBegan(
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        if (
            editor_input::touchBegan(
                this,
                m_fields->input,
                touch,
                event
            )
        ) {
            return true;
        }

        return EditorUI::ccTouchBegan(
            touch,
            event
        );
    }


    void ccTouchMoved(
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        if (
            editor_input::touchMoved(
                this,
                m_fields->input,
                touch,
                event
            )
        ) {
            return;
        }

        EditorUI::ccTouchMoved(
            touch,
            event
        );
    }


    void ccTouchEnded(
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        if (
            editor_input::touchEnded(
                this,
                m_fields->input,
                touch,
                event
            )
        ) {
            return;
        }

        EditorUI::ccTouchEnded(
            touch,
            event
        );
    }


    // ========================================================
    // INITIALIZATION
    // ========================================================

    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) {
            return false;
        }

        // Reset tool states.
        g_brushActive = false;

        g_shapeEditorActive = false;
        g_shapeEditorEditing = false;

        g_brushButtonBackground = nullptr;
        g_brushPreviewNode = nullptr;
        g_shapePreviewNode = nullptr;

        m_fields->savedSelection = nullptr;

        editor_input::reset(
            m_fields->input
        );

        // Reset Lasso.
        lasso_tool::setPreviewNode(nullptr);
        lasso_tool::setActive(false);

        updateLassoButtonVisual();

        // Reset Fill Tool.
        fill_tool::setActive(false);
        fill_tool::setButtonBackground(nullptr);

        // Reset Shape Presets.
        shape_presets::setPreviewNode(nullptr);
        shape_presets::setActive(false);
        shape_presets::cancel();

        updatePresetButtonVisual();


        // ----------------------------------------------------
        // CREATE PREVIEW NODES
        // ----------------------------------------------------

        if (
            m_editorLayer &&
            m_editorLayer->m_objectLayer
        ) {
            // Object Brush preview.
            auto brushPreview = CCDrawNode::create();

            if (brushPreview) {
                g_brushPreviewNode = brushPreview;

                editor_input::setBrushPreviewNode(
                    m_fields->input,
                    brushPreview
                );

                m_editorLayer->m_objectLayer->addChild(
                    brushPreview,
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

            // Lasso preview.
            auto lassoPreview = CCDrawNode::create();

            if (lassoPreview) {
                m_editorLayer->m_objectLayer->addChild(
                    lassoPreview,
                    1000002
                );

                lasso_tool::setPreviewNode(
                    lassoPreview
                );
            }

            // Shape Presets preview.
            auto presetPreview = CCDrawNode::create();

            if (presetPreview) {
                m_editorLayer->m_objectLayer->addChild(
                    presetPreview,
                    1000003
                );

                shape_presets::setPreviewNode(
                    presetPreview
                );
            }
        }


        // ----------------------------------------------------
        // FIND BUILD MODE
        // ----------------------------------------------------

        auto buildMode = alpha::editor_tabs::getMode(
            alpha::editor_tabs::Build
        );

        if (!buildMode) {
            log::warn(
                "Allium Plus: Build mode not found"
            );

            return true;
        }


        // ----------------------------------------------------
        // SAVE SELECTION WHEN LEAVING OTHER TABS
        // ----------------------------------------------------

        for (auto const& tab : buildMode->getAllTabs()) {
            if (!tab) continue;

            auto tabNode = tab->getNode();
            if (!tabNode) continue;

            tabNode->addEventListener(
                alpha::editor_tabs::Tab::SwitchTabEvent(
                    tab.get()
                ),
                [this](bool show) {
                    if (!show) {
                        captureTabSelection();
                    }
                }
            );
        }


        // ----------------------------------------------------
        // CREATE TOOLBAR
        // ----------------------------------------------------

        auto buttons = art_studio_ui::createToolButtons();

        auto tabNode = alpha::editor_tabs::EditorTab::create(
            buttons
        );

        if (!tabNode) {
            log::warn(
                "Allium Plus: failed to create toolbar tab"
            );

            return true;
        }

        tabNode->setID(
            "allium-plus-tab-bar"
        );


        // ----------------------------------------------------
        // TAB ICON
        // ----------------------------------------------------

        CCNode* icon = CCSprite::create(
            "allium-plus-tab.png"_spr
        );

        if (icon) {
            icon->setScale(0.65f);
        }
        else {
            log::warn(
                "Allium Plus: failed to load custom tab icon"
            );

            icon = geode::Label::create(
                "AP",
                "bigFont.fnt"
            );
        }


        // ----------------------------------------------------
        // REGISTER ALLIUM PLUS TAB
        // ----------------------------------------------------

        auto artStudioTab = buildMode->createTab(
            "allium-plus-tab",
            tabNode,
            icon,
            100
        );

        tabNode->addEventListener(
            alpha::editor_tabs::Tab::SwitchTabEvent(
                artStudioTab
            ),
            [this](bool show) {
                if (show) {
                    restoreTabSelection();
                }
                else {
                    // Disable active tools.
                    g_brushActive = false;

                    g_shapeEditorActive = false;
                    g_shapeEditorEditing = false;

                    lasso_tool::setActive(false);
                    fill_tool::setActive(false);

                    shape_presets::setActive(false);
                    shape_presets::cancel();

                    // Reset touch state and preview.
                    editor_input::cancel(
                        m_fields->input
                    );

                    // Update button visuals.
                    updateBrushButtonVisual();
                    updateLassoButtonVisual();
                    updatePresetButtonVisual();
                    fill_tool::updateButtonVisual();
                }
            }
        );


        // ----------------------------------------------------
        // INITIAL BUTTON VISUALS
        // ----------------------------------------------------

        updateBrushButtonVisual();
        updateLassoButtonVisual();
        updatePresetButtonVisual();
        fill_tool::updateButtonVisual();

        log::info(
            "Allium Plus toolbar initialized!"
        );

        return true;
    }
};

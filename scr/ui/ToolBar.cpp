
#include "ToolBar.hpp"
#include "UIHelpers.hpp"

#include "../ArtStudioPopup.hpp"
#include "../ObjectBrushPopup.hpp"
#include "../ShapeEditorPopup.hpp"
#include "../ShapePresetsPopup.hpp"
#include "../TextStudioPopup.hpp"

#include "../LassoTool.hpp"
#include "../FillTool.hpp"
#include "../ShapePresets.hpp"

#include "../tools/LassoToolUI.hpp"
#include "../tools/ShapePresetsUI.hpp"

namespace art_studio_ui {

    std::vector<geode::Ref<CCNode>> createToolButtons() {
        std::vector<geode::Ref<CCNode>> buttons;

        auto addButton = [&](
            const char* icon,
            const char* id,
            std::function<void(CCMenuItemSpriteExtra*)> callback
        ) {
            CCSprite* background = nullptr;

            auto button = createIconButton(
                icon,
                id,
                callback,
                &background
            );

            if (!button) {
                return;
            }

            if (std::string(id) == "allium-plus-object-brush") {
                g_brushButtonBackground = background;
            }
            else if (std::string(id) == "allium-plus-lasso-tool") {
                lasso_tool_ui::setButtonBackground(background);
            }
            else if (std::string(id) == "allium-plus-shape-presets") {
                shape_presets_ui::setButtonBackground(background);
            }
            else if (std::string(id) == "allium-plus-fill-tool") {
                fill_tool::setButtonBackground(background);
            }

            buttons.push_back(button);
        };

        // Object Settings.
        addButton(
            "ParameterTool.png"_spr,
            "allium-plus-object-settings",
            [](CCMenuItemSpriteExtra*) {
                if (auto popup = ArtStudioPopup::create()) {
                    popup->show();
                }
            }
        );

        // Object Brush.
        addButton(
            "BrushTool.png"_spr,
            "allium-plus-object-brush",
            [](CCMenuItemSpriteExtra*) {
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
                    clearGlobalBrushPreview();
                }

                updateBrushButtonVisual();
            }
        );

        // Object Brush Settings.
        addButton(
            "Settings.png"_spr,
            "allium-plus-brush-settings",
            [](CCMenuItemSpriteExtra*) {
                if (auto popup = ObjectBrushPopup::create()) {
                    popup->show();
                }
            }
        );

        // Shape Editor.
        addButton(
            "PolygonTool.png"_spr,
            "allium-plus-shape-editor",
            [](CCMenuItemSpriteExtra*) {
                if (auto popup = ShapeEditorPopup::create()) {
                    popup->show();
                }
            }
        );

        // Shape Presets.
        addButton(
            "ShapeTool.png"_spr,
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
        addButton(
            "LassoTool.png"_spr,
            "allium-plus-lasso-tool",
            [](CCMenuItemSpriteExtra*) {
                bool enable = !lasso_tool::isActive();

                if (enable) {
                    g_brushActive = false;
                    clearGlobalBrushPreview();
                    updateBrushButtonVisual();

                    fill_tool::setActive(false);

                    shape_presets::setActive(false);
                    shape_presets::cancel();
                }

                lasso_tool::setActive(enable);

                updateLassoButtonVisual();
                updatePresetButtonVisual();
                fill_tool::updateButtonVisual();
            }
        );

        // Fill Tool.
        addButton(
            "FillTool.png"_spr,
            "allium-plus-fill-tool",
            [](CCMenuItemSpriteExtra*) {
                bool enable = !fill_tool::isActive();

                if (enable) {
                    // Выключаем инструменты, которые тоже
                    // перехватывают касания редактора.
                    g_brushActive = false;
                    clearGlobalBrushPreview();
                    updateBrushButtonVisual();

                    lasso_tool::setActive(false);
                    updateLassoButtonVisual();

                    shape_presets::setActive(false);
                    shape_presets::cancel();
                    updatePresetButtonVisual();
                }

                fill_tool::setActive(enable);
            }
        );

        // Text Studio.
        addButton(
            "TextTool.png"_spr,
            "allium-plus-text-studio",
            [](CCMenuItemSpriteExtra*) {
                if (auto popup = TextStudioPopup::create()) {
                    popup->show();
                }
            }
        );

        return buttons;
    }

}

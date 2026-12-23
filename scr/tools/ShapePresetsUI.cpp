
#include "ShapePresetsUI.hpp"
#include "../ShapePresets.hpp"

static CCSprite* g_presetButtonBackground = nullptr;

namespace shape_presets_ui {

    void setButtonBackground(CCSprite* background) {
        g_presetButtonBackground = background;
        updatePresetButtonVisual();
    }

}

void updatePresetButtonVisual() {
    if (!g_presetButtonBackground) return;

    g_presetButtonBackground->setColor(
        shape_presets::isActive()
            ? ccc3(75, 75, 75)
            : ccc3(155, 220, 255)
    );
}

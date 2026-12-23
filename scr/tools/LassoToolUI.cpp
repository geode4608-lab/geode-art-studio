
#include "LassoToolUI.hpp"
#include "../LassoTool.hpp"

static CCSprite* g_lassoButtonBackground = nullptr;

namespace lasso_tool_ui {

    void setButtonBackground(CCSprite* background) {
        g_lassoButtonBackground = background;
        updateLassoButtonVisual();
    }

}

void updateLassoButtonVisual() {
    if (!g_lassoButtonBackground) return;

    g_lassoButtonBackground->setColor(
        lasso_tool::isActive()
            ? ccc3(75, 75, 75)
            : ccc3(155, 220, 255)
    );
}


#include "BrushToolUI.hpp"

namespace brush_tool_ui {

    void drawPreview(
        CCDrawNode* preview,
        cocos2d::CCPoint snappedPosition,
        size_t selected
    ) {
        if (!preview) return;
        if (selected >= g_brushStampGroups.size()) return;

        preview->clear();

        auto const& stamp = g_brushStampGroups[selected];

        auto outlineColor = ccc4f(
            0.15f,
            0.85f,
            1.f,
            0.95f
        );

        for (auto objectIndex : stamp) {
            if (objectIndex >= g_brushSetBounds.size()) {
                continue;
            }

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

    void clearPreview(CCDrawNode* preview) {
        if (preview) {
            preview->clear();
        }
    }

}

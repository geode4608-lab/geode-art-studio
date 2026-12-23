
#pragma once

#include "../ArtStudioCore.hpp"

namespace art_studio_ui {

    CCMenuItemSpriteExtra* createIconButton(
        const char* iconResource,
        const char* buttonID,
        std::function<void(CCMenuItemSpriteExtra*)> callback,
        CCSprite** outBackground = nullptr
    );

}

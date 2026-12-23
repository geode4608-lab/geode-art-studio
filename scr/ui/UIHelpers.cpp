
#include "UIHelpers.hpp"

namespace art_studio_ui {

    CCMenuItemSpriteExtra* createIconButton(
        const char* iconResource,
        const char* buttonID,
        std::function<void(CCMenuItemSpriteExtra*)> callback,
        CCSprite** outBackground
    ) {
        if (outBackground) {
            *outBackground = nullptr;
        }

        auto background = CCSprite::create(
            "NeutralButton.png"_spr
        );

        auto icon = CCSprite::create(iconResource);

        if (!background || !icon) {
            log::warn(
                "Allium Plus: failed to load button resources for '{}'",
                buttonID
            );

            return nullptr;
        }

        background->setColor(ccc3(155, 220, 255));

        icon->setScale(0.82f);

        background->addChildAtPosition(
            icon,
            Anchor::Center,
            ccp(0.f, 0.f)
        );

        auto button = CCMenuItemExt::createSpriteExtra(
            background,
            [callback](CCMenuItemSpriteExtra* sender) {
                if (callback) {
                    callback(sender);
                }
            }
        );

        if (!button) {
            return nullptr;
        }

        button->setID(buttonID);

        if (outBackground) {
            *outBackground = background;
        }

        return button;
    }

}

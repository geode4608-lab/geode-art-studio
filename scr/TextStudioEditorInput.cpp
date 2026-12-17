
#include "TextStudioShape.hpp"
#include <Geode/modify/EditorUI.hpp>

using namespace geode::prelude;

class $modify(TextStudioEditorInput, EditorUI) {
    struct Fields {
        int m_textStudioTouchID = -1;
    };

    bool ccTouchBegan(
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        if (!textStudioIsActive()) {
            return EditorUI::ccTouchBegan(touch, event);
        }

        // Не блокируем дополнительные касания редактора.
        if (m_fields->m_textStudioTouchID != -1) {
            return EditorUI::ccTouchBegan(touch, event);
        }

        if (!m_editorLayer || !m_editorLayer->m_objectLayer) {
            return EditorUI::ccTouchBegan(touch, event);
        }

        auto glPoint = CCDirector::get()->convertToGL(
            touch->getLocationInView()
        );

        auto editorWorld = this->convertToWorldSpace(glPoint);

        auto objectPoint =
            m_editorLayer->m_objectLayer->convertToNodeSpace(
                editorWorld
            );

        if (textStudioBeginEdit({
            objectPoint.x,
            objectPoint.y
        })) {
            m_fields->m_textStudioTouchID = touch->getID();
            return true;
        }

        // Касание не попало в угловые точки — работает обычный редактор.
        return EditorUI::ccTouchBegan(touch, event);
    }

    void ccTouchMoved(
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        if (
            textStudioIsActive() &&
            touch->getID() == m_fields->m_textStudioTouchID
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

            textStudioMoveEdit({
                objectPoint.x,
                objectPoint.y
            });

            return;
        }

        EditorUI::ccTouchMoved(touch, event);
    }

    void ccTouchEnded(
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        if (touch->getID() == m_fields->m_textStudioTouchID) {
            textStudioEndEdit();
            m_fields->m_textStudioTouchID = -1;
            return;
        }

        EditorUI::ccTouchEnded(touch, event);
    }
};

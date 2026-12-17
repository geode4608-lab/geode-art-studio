
void addShapePointAtTouch(cocos2d::CCTouch* touch) {
    if (!m_editorLayer ||
        !m_editorLayer->m_objectLayer) {
        return;
    }

    auto glPoint = CCDirector::get()->convertToGL(
        touch->getLocationInView()
    );

    auto editorWorld = this->convertToWorldSpace(glPoint);

    auto objectPoint =
        m_editorLayer->m_objectLayer->convertToNodeSpace(editorWorld);

    // ВАЖНО: больше не используем getGridSnappedPos().
    // Вершина ставится точно в месте касания.
    shapeEditorAddPoint({
        objectPoint.x,
        objectPoint.y
    });
}

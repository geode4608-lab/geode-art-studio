#pragma once

#include <Geode/Geode.hpp>
#include "ShapeEditorCore.hpp"

namespace lasso_tool {

    // Передаём отдельный узел для временного предпросмотра.
    void setPreviewNode(cocos2d::CCDrawNode* node);

    // Включение и выключение инструмента.
    void setActive(bool active);
    bool isActive();

    // Обработка касаний в координатах Object Layer.
    void begin(ShapePoint point);
    void move(ShapePoint point);

    // Завершает контур и передаёт его в Shape Editor.
    bool finish();

    // Отмена текущего рисования.
    void cancel();

    // Обновление временного предпросмотра.
    void updatePreview();
}
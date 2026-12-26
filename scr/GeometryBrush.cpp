
#include "GeometryBrush.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

using namespace geode::prelude;

namespace geometry_brush {

    namespace {

        constexpr int SQUARE_OBJECT_ID = 211;
        constexpr int CIRCLE_OBJECT_ID = 725;

        constexpr float SQUARE_BASE_SIZE = 30.f;
        constexpr float CIRCLE_BASE_SIZE = 9.f;

        constexpr float PI = 3.14159265358979323846f;

        float length(cocos2d::CCPoint const& p) {
            return std::sqrt(p.x * p.x + p.y * p.y);
        }

        cocos2d::CCPoint normalize(cocos2d::CCPoint const& p) {
            float len = length(p);
            if (len <= 0.0001f) return ccp(0.f, 0.f);

            return ccp(p.x / len, p.y / len);
        }

        float dot(
            cocos2d::CCPoint const& a,
            cocos2d::CCPoint const& b
        ) {
            return a.x * b.x + a.y * b.y;
        }

        float cross(
            cocos2d::CCPoint const& a,
            cocos2d::CCPoint const& b
        ) {
            return a.x * b.y - a.y * b.x;
        }

        float distanceToSegment(
            cocos2d::CCPoint const& point,
            cocos2d::CCPoint const& start,
            cocos2d::CCPoint const& end
        ) {
            auto segment = end - start;
            float segmentLengthSquared = dot(segment, segment);

            if (segmentLengthSquared <= 0.0001f) {
                return point.getDistance(start);
            }

            auto relative = point - start;

            float t = dot(relative, segment) / segmentLengthSquared;
            t = std::clamp(t, 0.f, 1.f);

            auto projection = start + segment * t;

            return point.getDistance(projection);
        }

        std::vector<cocos2d::CCPoint> simplifyPath(
            std::vector<cocos2d::CCPoint> const& input,
            float tolerance
        ) {
            if (input.size() <= 2) {
                return input;
            }

            std::vector<bool> keep(input.size(), false);

            keep.front() = true;
            keep.back() = true;

            std::vector<std::pair<size_t, size_t>> stack;
            stack.emplace_back(0, input.size() - 1);

            while (!stack.empty()) {
                auto range = stack.back();
                stack.pop_back();

                size_t first = range.first;
                size_t last = range.second;

                if (last <= first + 1) {
                    continue;
                }

                float maximumDistance = tolerance;
                size_t farthestIndex = first;

                for (size_t i = first + 1; i < last; ++i) {
                    float distance = distanceToSegment(
                        input[i],
                        input[first],
                        input[last]
                    );

                    if (distance > maximumDistance) {
                        maximumDistance = distance;
                        farthestIndex = i;
                    }
                }

                if (farthestIndex != first) {
                    keep[farthestIndex] = true;

                    stack.emplace_back(first, farthestIndex);
                    stack.emplace_back(farthestIndex, last);
                }
            }

            std::vector<cocos2d::CCPoint> result;
            result.reserve(input.size());

            for (size_t i = 0; i < input.size(); ++i) {
                if (keep[i]) {
                    result.push_back(input[i]);
                }
            }

            return result;
        }

        // Получаем свободный ID для новой группы.
        int getNextLinkedGroupID(LevelEditorLayer* layer) {
            int maximumID = 0;

            if (!layer || !layer->m_objectLayer) {
                return 1;
            }

            auto children = layer->m_objectLayer->getChildren();

            if (!children) {
                return 1;
            }

            for (int i = 0; i < children->count(); i++) {
                auto object = static_cast<GameObject*>(
                    children->objectAtIndex(i)
                );

                if (!object) continue;

                maximumID = std::max(
                    maximumID,
                    object->m_linkedGroup
                );
            }

            return maximumID + 1;
        }

        GameObject* createDecorativeObject(
            LevelEditorLayer* layer,
            int objectID,
            cocos2d::CCPoint const& position
        ) {
            if (!layer) return nullptr;

            auto object = layer->createObject(
                objectID,
                position,
                false
            );

            if (!object) return nullptr;

            if (layer->m_undoObjects && layer->m_undoObjects->count() > 0) {
                layer->m_undoObjects->removeLastObject();
            }

            return object;
        }

        // Создаёт прямоугольник строго вдоль направления start -> end.
        void createRectangle(
            LevelEditorLayer* layer,
            cocos2d::CCPoint const& start,
            cocos2d::CCPoint const& end,
            float width,
            std::vector<GameObject*>& created
        ) {
            auto direction = end - start;
            float segmentLength = length(direction);

            if (segmentLength < 0.5f) {
                return;
            }

            float directionAngle = std::atan2(
                direction.y,
                direction.x
            );

            float rotation = 90.f - directionAngle * 180.f / PI;

            auto center = (start + end) / 2.f;

            auto object = createDecorativeObject(
                layer,
                SQUARE_OBJECT_ID,
                center
            );

            if (!object) return;

            object->updateCustomScaleX(
                width / SQUARE_BASE_SIZE
            );

            object->updateCustomScaleY(
                segmentLength / SQUARE_BASE_SIZE
            );

            object->setRotation(rotation);

            created.push_back(object);
        }

        void createCircle(
            LevelEditorLayer* layer,
            cocos2d::CCPoint const& center,
            float radius,
            std::vector<GameObject*>& created
        ) {
            if (radius <= 0.5f) return;

            auto object = createDecorativeObject(
                layer,
                CIRCLE_OBJECT_ID,
                center
            );

            if (!object) return;

            float scale = radius * 2.f / CIRCLE_BASE_SIZE;

            object->updateCustomScaleX(scale);
            object->updateCustomScaleY(scale);

            created.push_back(object);
        }

    }


    void draw(
        LevelEditorLayer* layer,
        std::vector<cocos2d::CCPoint> const& inputPoints,
        float width
    ) {
        if (!layer || !layer->m_undoObjects) return;
        if (inputPoints.empty()) return;

        width = std::clamp(width, 3.f, 300.f);

        std::vector<cocos2d::CCPoint> points;
        points.reserve(inputPoints.size());

        // Удаляем почти совпадающие точки.
        for (auto const& point : inputPoints) {
            if (
                points.empty() ||
                points.back().getDistance(point) > 0.5f
            ) {
                points.push_back(point);
            }
        }

        if (points.empty()) return;

        // Сокращаем количество точек на почти прямых участках.
        const float simplifyTolerance = std::clamp(
            width * 0.10f,
            2.f,
            6.f
        );

        points = simplifyPath(points, simplifyTolerance);

        if (points.empty()) return;

        std::vector<GameObject*> created;

        // Одиночное касание.
        if (points.size() == 1) {
            auto object = createDecorativeObject(
                layer,
                SQUARE_OBJECT_ID,
                points.front()
            );

            if (object) {
                object->updateCustomScaleX(
                    width / SQUARE_BASE_SIZE
                );

                object->updateCustomScaleY(
                    width / SQUARE_BASE_SIZE
                );

                created.push_back(object);
            }
        }
        else {
            const size_t segmentCount = points.size() - 1;

            std::vector<cocos2d::CCPoint> directions(segmentCount);

            // Сначала вычисляем направления всех сегментов.
            for (size_t i = 0; i < segmentCount; ++i) {
                directions[i] = normalize(
                    points[i + 1] - points[i]
                );
            }

            // Создаём по одному длинному прямоугольнику на сегмент.
            for (size_t i = 0; i < segmentCount; ++i) {
                if (length(directions[i]) <= 0.0001f) {
                    continue;
                }

                createRectangle(
                    layer,
                    points[i],
                    points[i + 1],
                    width,
                    created
                );
            }

            // Закрываем стыки кругами только там, где есть поворот.
            for (size_t i = 1; i + 1 < points.size(); ++i) {
                auto const& previous = directions[i - 1];
                auto const& next = directions[i];

                if (
                    length(previous) <= 0.0001f ||
                    length(next) <= 0.0001f
                ) {
                    continue;
                }

                float turn = std::atan2(
                    cross(previous, next),
                    dot(previous, next)
                );

                if (std::abs(turn) > PI / 36.f) {
                    createCircle(
                        layer,
                        points[i],
                        width * 0.5f,
                        created
                    );
                }
            }
        }

        if (created.empty()) return;

        // Все объекты одного мазка получают общий Link ID.
        int linkedGroupID = getNextLinkedGroupID(layer);

        auto objects = CCArray::create();

        for (auto object : created) {
            if (!object) continue;

            object->m_linkedGroup = linkedGroupID;
            objects->addObject(object);
        }

        // Один мазок — одна операция Undo.
        if (objects->count() > 0) {
            layer->m_undoObjects->addObject(
                UndoObject::createWithArray(
                    objects,
                    UndoCommand::Paste
                )
            );
        }
    }

}

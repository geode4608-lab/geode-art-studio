#include "GeometryBrush.hpp"

#include <algorithm>
#include <cmath>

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

        cocos2d::CCPoint normalOf(
            cocos2d::CCPoint const& direction,
            float halfWidth
        ) {
            return ccp(
                -direction.y * halfWidth,
                direction.x * halfWidth
            );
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

            // Все части линии будут одним действием Undo.
            if (layer->m_undoObjects && layer->m_undoObjects->count() > 0) {
                layer->m_undoObjects->removeLastObject();
            }

            return object;
        }

        void createRectangle(
            LevelEditorLayer* layer,
            cocos2d::CCPoint const& start,
            cocos2d::CCPoint const& end,
            cocos2d::CCPoint const& startOffset,
            cocos2d::CCPoint const& endOffset,
            std::vector<GameObject*>& created
        ) {
            auto p1 = start + startOffset;
            auto p2 = start - startOffset;
            auto p3 = end - endOffset;
            auto p4 = end + endOffset;

            auto rectangleWidth = length(p2 - p1);
            auto rectangleHeight = length(p4 - p1);

            if (rectangleWidth < 0.5f || rectangleHeight < 0.5f) {
                return;
            }

            auto center = (p1 + p3) / 2.f;

            auto angle = std::atan2(
                p2.y - p1.y,
                p2.x - p1.x
            );

            auto object = createDecorativeObject(
                layer,
                SQUARE_OBJECT_ID,
                center
            );

            if (!object) return;

            object->setRotation(-angle * 180.f / PI);

            object->updateCustomScaleX(
                rectangleWidth / SQUARE_BASE_SIZE
            );

            object->updateCustomScaleY(
                rectangleHeight / SQUARE_BASE_SIZE
            );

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

        const float halfWidth = width * 0.5f;

        std::vector<cocos2d::CCPoint> points;
        points.reserve(inputPoints.size());

        // Убираем повторяющиеся точки.
        for (auto const& point : inputPoints) {
            if (
                points.empty() ||
                points.back().getDistance(point) > 0.5f
            ) {
                points.push_back(point);
            }
        }

        if (points.empty()) return;

        std::vector<GameObject*> created;

        // Одиночное касание создаёт декоративный квадрат.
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
            std::vector<cocos2d::CCPoint> normals(segmentCount);

            for (size_t i = 0; i < segmentCount; ++i) {
                directions[i] = normalize(points[i + 1] - points[i]);

                if (length(directions[i]) <= 0.0001f) {
                    continue;
                }

                normals[i] = normalOf(
                    directions[i],
                    halfWidth
                );
            }

            std::vector<cocos2d::CCPoint> startOffsets(segmentCount);
            std::vector<cocos2d::CCPoint> endOffsets(segmentCount);

            for (size_t i = 0; i < segmentCount; ++i) {
                startOffsets[i] = normals[i];
                endOffsets[i] = normals[i];
            }

            // Плавные повороты соединяются через miter,
            // резкие — круглыми декоративными объектами.
            for (size_t i = 1; i + 1 < points.size(); ++i) {
                auto const& previousDirection = directions[i - 1];
                auto const& nextDirection = directions[i];

                if (
                    length(previousDirection) <= 0.0001f ||
                    length(nextDirection) <= 0.0001f
                ) {
                    continue;
                }

                float turn = std::atan2(
                    cross(previousDirection, nextDirection),
                    dot(previousDirection, nextDirection)
                );

                if (std::abs(turn) <= PI * 0.25f) {
                    auto miter = normalize(
                        normals[i - 1] + normals[i]
                    );

                    float denominator =
                        dot(miter, normals[i]) / halfWidth;

                    if (std::abs(denominator) > 0.25f) {
                        auto miterOffset =
                            miter * (halfWidth / denominator);

                        if (length(miterOffset) <= halfWidth * 4.f) {
                            endOffsets[i - 1] = miterOffset;
                            startOffsets[i] = miterOffset;
                            continue;
                        }
                    }
                }

                createCircle(
                    layer,
                    points[i],
                    halfWidth,
                    created
                );
            }

            for (size_t i = 0; i < segmentCount; ++i) {
                if (length(directions[i]) <= 0.0001f) continue;

                createRectangle(
                    layer,
                    points[i],
                    points[i + 1],
                    startOffsets[i],
                    endOffsets[i],
                    created
                );
            }
        }

        if (created.empty()) return;

        auto objects = CCArray::create();

        for (auto object : created) {
            if (object) {
                objects->addObject(object);
            }
        }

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
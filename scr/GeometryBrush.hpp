#pragma once

#include <Geode/Geode.hpp>
#include <vector>

namespace geometry_brush {

    void draw(
        LevelEditorLayer* layer,
        std::vector<cocos2d::CCPoint> const& points,
        float width
    );

}
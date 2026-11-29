
#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <alphalaneous.editortab_api/API.hpp>

using namespace geode::prelude;

class $modify(ArtStudioEditorUI, EditorUI) {
    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) {
            return false;
        }

        auto buildMode = alpha::editor_tabs::getMode(
            alpha::editor_tabs::Build
        );

        if (!buildMode) {
            log::warn("Geode Art Studio: Build mode not found");
            return true;
        }

        auto tabNode = alpha::editor_tabs::EditorTab::create();

        if (!tabNode) {
            return true;
        }

        tabNode->addChild(
            geode::Label::create(
                "GEODE ART STUDIO",
                "bigFont.fnt"
            )
        );

        auto icon = geode::Label::create(
            "AS",
            "bigFont.fnt"
        );

        buildMode->createTab(
            "geode-art-studio-tab",
            tabNode,
            icon,
            100
        );

        log::info("Geode Art Studio tab initialized!");

        return true;
    }
};

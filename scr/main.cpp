
#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <alphalaneous.editortab_api/API.hpp>

#include <random>
#include <vector>
#include <algorithm>

using namespace geode::prelude;

class TransformPanel : public CCNode {
protected:
    float m_rotationRange = 30.f;
    float m_scaleVariation = 30.f;

    CCLabelBMFont* m_rotationLabel = nullptr;
    CCLabelBMFont* m_scaleLabel = nullptr;
    CCLabelBMFont* m_statusLabel = nullptr;

    std::mt19937 m_random{ std::random_device{}() };

    void updateLabels() {
        m_rotationLabel->setString(
            fmt::format("ROTATION: -{:.0f} / +{:.0f}",
                m_rotationRange, m_rotationRange).c_str()
        );

        m_scaleLabel->setString(
            fmt::format("SCALE: {:.0f}% / {:.0f}%",
                100.f - m_scaleVariation,
                100.f + m_scaleVariation).c_str()
        );
    }

    void addButton(
        const char* text,
        float x,
        float y,
        std::function<void()> callback
    ) {
        auto menu = CCMenu::create();
        menu->setPosition({ x, y });

        auto sprite = ButtonSprite::create(
            text,
            35,
            0,
            0.6f,
            false,
            "bigFont.fnt",
            "GJ_button_01.png",
            0.f
        );

        auto item = CCMenuItemExt::createSpriteExtra(
            sprite,
            [callback](CCMenuItemSpriteExtra*) {
                callback();
            }
        );

        menu->addChild(item);
        addChild(menu);
    }

    void applyTransform() {
        auto editor = EditorUI::get();

        if (!editor) {
            m_statusLabel->setString("EDITOR NOT FOUND");
            return;
        }

        std::vector<GameObject*> objects;

        if (editor->m_selectedObjects &&
            editor->m_selectedObjects->count() > 0) {

            for (int i = 0;
                 i < editor->m_selectedObjects->count();
                 i++) {

                auto object = static_cast<GameObject*>(
                    editor->m_selectedObjects->objectAtIndex(i)
                );

                if (object) {
                    objects.push_back(object);
                }
            }
        }
        else if (editor->m_selectedObject) {
            objects.push_back(editor->m_selectedObject);
        }

        if (objects.empty()) {
            m_statusLabel->setString("SELECT OBJECTS FIRST");
            return;
        }

        std::uniform_real_distribution<float> rotationDist(
            -m_rotationRange,
            m_rotationRange
        );

        std::uniform_real_distribution<float> scaleDist(
            (100.f - m_scaleVariation) / 100.f,
            (100.f + m_scaleVariation) / 100.f
        );

        for (auto object : objects) {
            object->addRotation(rotationDist(m_random), 0.f);

            float factor = scaleDist(m_random);

            object->updateCustomScaleX(
                object->getScaleX() * factor
            );

            object->updateCustomScaleY(
                object->getScaleY() * factor
            );
        }

        m_statusLabel->setString(
            fmt::format("APPLIED: {}", objects.size()).c_str()
        );

        log::info(
            "Geode Art Studio: transformed {} objects",
            objects.size()
        );
    }

public:
    bool init() {
        if (!CCNode::init()) {
            return false;
        }

        auto title = CCLabelBMFont::create(
            "GEODE ART STUDIO",
            "bigFont.fnt"
        );
        title->setScale(0.55f);
        title->setPosition({ 0.f, 37.f });
        addChild(title);

        m_rotationLabel = CCLabelBMFont::create(
            "",
            "bigFont.fnt"
        );
        m_rotationLabel->setScale(0.42f);
        m_rotationLabel->setPosition({ -20.f, 15.f });
        addChild(m_rotationLabel);

        m_scaleLabel = CCLabelBMFont::create(
            "",
            "bigFont.fnt"
        );
        m_scaleLabel->setScale(0.42f);
        m_scaleLabel->setPosition({ -20.f, -7.f });
        addChild(m_scaleLabel);

        m_statusLabel = CCLabelBMFont::create(
            "READY",
            "bigFont.fnt"
        );
        m_statusLabel->setScale(0.35f);
        m_statusLabel->setPosition({ 0.f, -44.f });
        addChild(m_statusLabel);

        addButton("-", 65.f, 15.f, [this]() {
            m_rotationRange = std::max(
                0.f, m_rotationRange - 5.f
            );
            updateLabels();
        });

        addButton("+", 95.f, 15.f, [this]() {
            m_rotationRange = std::min(
                180.f, m_rotationRange + 5.f
            );
            updateLabels();
        });

        addButton("-", 65.f, -7.f, [this]() {
            m_scaleVariation = std::max(
                0.f, m_scaleVariation - 5.f
            );
            updateLabels();
        });

        addButton("+", 95.f, -7.f, [this]() {
            m_scaleVariation = std::min(
                90.f, m_scaleVariation + 5.f
            );
            updateLabels();
        });

        auto applyMenu = CCMenu::create();
        applyMenu->setPosition({ 0.f, -30.f });

        auto applySprite = ButtonSprite::create(
            "APPLY",
            90,
            0,
            0.7f,
            false,
            "bigFont.fnt",
            "GJ_button_01.png",
            0.f
        );

        auto applyButton = CCMenuItemExt::createSpriteExtra(
            applySprite,
            [this](CCMenuItemSpriteExtra*) {
                applyTransform();
            }
        );

        applyMenu->addChild(applyButton);
        addChild(applyMenu);

        updateLabels();

        return true;
    }

    CREATE_FUNC(TransformPanel);
};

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

        auto panel = TransformPanel::create();

        if (panel) {
            tabNode->addChild(panel);
        }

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

        log::info("Geode Art Studio panel initialized!");

        return true;
    }
};

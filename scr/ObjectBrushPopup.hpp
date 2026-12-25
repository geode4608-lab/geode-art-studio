#pragma once

#include "ArtStudioCore.hpp"
#include "BrushSetNamePopup.hpp"
#include "ui/EditorInput.hpp"

class ObjectBrushPopup : public geode::Popup {
protected:
    CCLabelBMFont* m_status = nullptr;
    CCLabelBMFont* m_setLabel = nullptr;

    bool m_deleteArmed = false;

    std::vector<GameObject*> getSelectedObjects() {
        std::vector<GameObject*> objects;
        auto editor = EditorUI::get();

        if (!editor) return objects;

        if (editor->m_selectedObjects &&
            editor->m_selectedObjects->count() > 0) {
            for (int i = 0; i < editor->m_selectedObjects->count(); i++) {
                auto object = static_cast<GameObject*>(
                    editor->m_selectedObjects->objectAtIndex(i)
                );

                if (object) objects.push_back(object);
            }
        }
        else if (editor->m_selectedObject) {
            objects.push_back(editor->m_selectedObject);
        }

        std::vector<GameObject*> uniqueObjects;

        for (auto object : objects) {
            if (object && std::find(
                uniqueObjects.begin(), uniqueObjects.end(), object
            ) == uniqueObjects.end()) {
                uniqueObjects.push_back(object);
            }
        }

        return uniqueObjects;
    }

    void addActionButton(
        const char* text,
        float x,
        std::function<void()> callback
    ) {
        auto menu = CCMenu::create();
        menu->setPosition({x, 210.f});

        auto sprite = ButtonSprite::create(
            text, 90, 0, 0.42f, false,
            "bigFont.fnt", "GJ_button_02.png", 0.f
        );

        auto button = CCMenuItemExt::createSpriteExtra(
            sprite,
            [callback](CCMenuItemSpriteExtra*) {
                callback();
            }
        );

        menu->addChild(button);
        m_mainLayer->addChild(menu);
    }

    void saveSelectedSet(std::string const& name) {
        auto editor = EditorUI::get();

        if (!editor || !editor->m_editorLayer) {
            m_status->setString("EDITOR NOT READY");
            return;
        }

        auto objects = getSelectedObjects();

        if (objects.empty()) {
            m_status->setString("SELECT OBJECTS FIRST");
            return;
        }

        std::map<int, cocos2d::CCPoint> linkedAnchors;

        for (auto object : objects) {
            if (!object) continue;

            int linkedID = object->m_linkedGroup;

            if (linkedID > 0 &&
                linkedAnchors.find(linkedID) == linkedAnchors.end()) {
                linkedAnchors[linkedID] = object->getPosition();
            }
        }

        std::vector<std::string> serializedObjects;
        std::vector<std::string> serializedBounds;
        std::vector<std::string> serializedLinks;

        for (auto object : objects) {
            if (!object) continue;

            auto data = object->getSaveString(editor->m_editorLayer);

            if (data.empty()) continue;

            serializedObjects.push_back(normalizeBrushObject(data));

            int linkedID = object->m_linkedGroup;

            serializedLinks.push_back(std::to_string(linkedID));

            auto rect = object->getObjectRect();

            float width = std::max(1.f, rect.size.width);
            float height = std::max(1.f, rect.size.height);

            float offsetX =
                rect.origin.x + rect.size.width * 0.5f -
                object->getPositionX();

            float offsetY =
                rect.origin.y + rect.size.height * 0.5f -
                object->getPositionY();

            float relativeX = 0.f;
            float relativeY = 0.f;

            if (linkedID > 0) {
                auto anchor = linkedAnchors[linkedID];

                relativeX = object->getPositionX() - anchor.x;
                relativeY = object->getPositionY() - anchor.y;
            }

            serializedBounds.push_back(fmt::format(
                "{},{},{},{},{},{}",
                width,
                height,
                offsetX,
                offsetY,
                relativeX,
                relativeY
            ));
        }

        if (serializedObjects.empty()) {
            m_status->setString("NOTHING TO SAVE");
            return;
        }

        auto names = Mod::get()->getSavedValue<std::vector<std::string>>(
            "brush-set-names",
            {}
        );

        auto it = std::find(names.begin(), names.end(), name);
        size_t index = 0;

        if (it == names.end()) {
            index = names.size();
            names.push_back(name);
        }
        else {
            index = static_cast<size_t>(
                std::distance(names.begin(), it)
            );
        }

        Mod::get()->setSavedValue<std::vector<std::string>>(
            fmt::format("brush-set-data-{}", index),
            serializedObjects
        );

        Mod::get()->setSavedValue<std::vector<std::string>>(
            fmt::format("brush-set-bounds-{}", index),
            serializedBounds
        );

        Mod::get()->setSavedValue<std::vector<std::string>>(
            fmt::format("brush-set-links-{}", index),
            serializedLinks
        );

        Mod::get()->setSavedValue<std::vector<std::string>>(
            "brush-set-names",
            names
        );

        g_brushSetNames = names;
        g_brushSelectedSet = static_cast<int>(index);
        loadSelectedBrushSet();

        updateSetLabel(m_setLabel);

        m_status->setString(
            fmt::format("SAVED: {}", name).c_str()
        );

        log::info(
            "Allium Plus: saved brush set '{}' with {} objects",
            name,
            serializedObjects.size()
        );
    }

    void promptSaveSet() {
        if (getSelectedObjects().empty()) {
            m_status->setString("SELECT OBJECTS FIRST");
            return;
        }

        auto popup = BrushSetNamePopup::create(
            [this](std::string const& name) {
                saveSelectedSet(name);
            }
        );

        if (popup) popup->show();
    }

    void showSets() {
        auto names = Mod::get()->getSavedValue<std::vector<std::string>>(
            "brush-set-names",
            {}
        );

        if (names.empty()) {
            FLAlertLayer::create(
                "SAVED BRUSH SETS",
                "No brush sets saved yet.",
                "OK"
            )->show();

            return;
        }

        std::string message;

        for (size_t i = 0; i < names.size(); i++) {
            auto objects = Mod::get()->getSavedValue<std::vector<std::string>>(
                fmt::format("brush-set-data-{}", i),
                {}
            );

            message += fmt::format(
                "{}  ({} objects)\n",
                names[i],
                objects.size()
            );
        }

        FLAlertLayer::create(
            "SAVED BRUSH SETS",
            message.c_str(),
            "OK"
        )->show();
    }

    void deleteSelectedSet() {
        loadBrushSetNames();

        if (g_brushSelectedSet < 0 ||
            g_brushSelectedSet >= static_cast<int>(g_brushSetNames.size())) {
            m_status->setString("NO SET TO DELETE");
            return;
        }

        auto names = g_brushSetNames;
        size_t deletedIndex = static_cast<size_t>(g_brushSelectedSet);

        if (g_brushActive) {
            g_brushActive = false;
            updateBrushButtonVisual();
            clearGlobalBrushPreview();
        }

        for (size_t i = deletedIndex; i + 1 < names.size(); i++) {
            auto nextData =
                Mod::get()->getSavedValue<std::vector<std::string>>(
                    fmt::format("brush-set-data-{}", i + 1),
                    {}
                );

            auto nextBounds =
                Mod::get()->getSavedValue<std::vector<std::string>>(
                    fmt::format("brush-set-bounds-{}", i + 1),
                    {}
                );

            auto nextLinks =
                Mod::get()->getSavedValue<std::vector<std::string>>(
                    fmt::format("brush-set-links-{}", i + 1),
                    {}
                );

            Mod::get()->setSavedValue<std::vector<std::string>>(
                fmt::format("brush-set-data-{}", i),
                nextData
            );

            Mod::get()->setSavedValue<std::vector<std::string>>(
                fmt::format("brush-set-bounds-{}", i),
                nextBounds
            );

            Mod::get()->setSavedValue<std::vector<std::string>>(
                fmt::format("brush-set-links-{}", i),
                nextLinks
            );
        }

        size_t lastIndex = names.size() - 1;

        Mod::get()->setSavedValue<std::vector<std::string>>(
            fmt::format("brush-set-data-{}", lastIndex),
            {}
        );

        Mod::get()->setSavedValue<std::vector<std::string>>(
            fmt::format("brush-set-bounds-{}", lastIndex),
            {}
        );

        Mod::get()->setSavedValue<std::vector<std::string>>(
            fmt::format("brush-set-links-{}", lastIndex),
            {}
        );

        names.erase(names.begin() + deletedIndex);

        Mod::get()->setSavedValue<std::vector<std::string>>(
            "brush-set-names",
            names
        );

        g_brushSetNames = names;

        if (names.empty()) {
            g_brushSelectedSet = -1;
        }
        else {
            g_brushSelectedSet = std::min(
                static_cast<int>(deletedIndex),
                static_cast<int>(names.size()) - 1
            );
        }

        loadSelectedBrushSet();
        updateSetLabel(m_setLabel);

        m_status->setString("BRUSH SET DELETED");

        log::info("Allium Plus: deleted brush set");
    }

    void updateSetLabel(CCLabelBMFont* label) {
        loadBrushSetNames();

        if (!label) return;

        if (g_brushSelectedSet < 0 ||
            g_brushSelectedSet >= static_cast<int>(g_brushSetNames.size())) {
            label->setString("NO SET SELECTED");
            return;
        }

        label->setString(g_brushSetNames[g_brushSelectedSet].c_str());
    }


    // ----------------------------------------------------
    // BRUSH MODE LABEL
    // ----------------------------------------------------

    const char* getBrushModeName() {
        switch (g_brushMode) {
            case BrushMode::Stamp:
                return "STAMP";

            case BrushMode::Line:
                return "LINE";

            case BrushMode::LinearPoints:
                return "LINEAR POINTS";

            case BrushMode::CurvePoints:
                return "CURVE POINTS";

            default:
                return "STAMP";
        }
    }


    bool init() {
        if (!Popup::init(340.f, 250.f)) return false;

        setTitle("OBJECT BRUSH");

        int savedMode = Mod::get()->getSavedValue<int>(
            "brush-mode",
            0
        );

        savedMode = std::clamp(savedMode, 0, 3);
        g_brushMode = static_cast<BrushMode>(savedMode);

        int savedSource = Mod::get()->getSavedValue<int>(
            "brush-source",
            0
        );

        savedSource = std::clamp(savedSource, 0, 1);
        g_brushSource = static_cast<BrushSource>(savedSource);

        g_geometryBrushWidth = std::clamp(
            Mod::get()->getSavedValue<float>(
                "brush-geometry-width",
                30.f
            ),
            3.f,
            300.f
        );

        addActionButton("SAVE SET", 95.f, [this]() {
            promptSaveSet();
        });

        addActionButton("SAVED SETS", 245.f, [this]() {
            showSets();
        });

        auto setTitle = CCLabelBMFont::create("BRUSH SET", "bigFont.fnt");
        setTitle->setScale(0.27f);
        setTitle->setPosition({170.f, 145.f});
        m_mainLayer->addChild(setTitle);

        m_setLabel = CCLabelBMFont::create("", "bigFont.fnt");
        m_setLabel->setScale(0.34f);
        m_setLabel->setPosition({170.f, 119.f});
        m_mainLayer->addChild(m_setLabel);
        updateSetLabel(m_setLabel);


        auto makeSmallButton = [this](
            const char* text,
            float x,
            float y,
            std::function<void()> callback
        ) {
            auto menu = CCMenu::create();
            menu->setPosition({x, y});

            auto sprite = ButtonSprite::create(
                text, 48, 0, 0.30f, false,
                "bigFont.fnt", "GJ_button_01.png", 0.f
            );

            auto item = CCMenuItemExt::createSpriteExtra(
                sprite,
                [callback](CCMenuItemSpriteExtra*) {
                    callback();
                }
            );

            menu->addChild(item);
            m_mainLayer->addChild(menu);
        };


        // ----------------------------------------------------
        // BRUSH SOURCE: BLOCK SET OR GEOMETRY
        // ----------------------------------------------------

        auto brushSourceLabel = CCLabelBMFont::create(
            g_brushSource == BrushSource::Geometry
                ? "GEOMETRY"
                : "BLOCK SET",
            "bigFont.fnt"
        );

        brushSourceLabel->setScale(0.30f);
        brushSourceLabel->setPosition({170.f, 175.f});
        m_mainLayer->addChild(brushSourceLabel);

        auto updateBrushSource = [brushSourceLabel]() {
            brushSourceLabel->setString(
                g_brushSource == BrushSource::Geometry
                    ? "GEOMETRY"
                    : "BLOCK SET"
            );

            Mod::get()->setSavedValue<int>(
                "brush-source",
                static_cast<int>(g_brushSource)
            );
        };

        makeSmallButton("PREV", 75.f, 175.f, [updateBrushSource]() {
            g_brushSource = g_brushSource == BrushSource::BlockSet
                ? BrushSource::Geometry
                : BrushSource::BlockSet;

            updateBrushSource();
        });

        makeSmallButton("NEXT", 265.f, 175.f, [updateBrushSource]() {
            g_brushSource = g_brushSource == BrushSource::BlockSet
                ? BrushSource::Geometry
                : BrushSource::BlockSet;

            updateBrushSource();
        });


        // ----------------------------------------------------
        // BRUSH SET SELECTION
        // ----------------------------------------------------

        makeSmallButton("PREV", 75.f, 85.f, [this]() {
            m_deleteArmed = false;
            loadBrushSetNames();

            if (g_brushSetNames.empty()) return;

            g_brushSelectedSet =
                (g_brushSelectedSet - 1 +
                 static_cast<int>(g_brushSetNames.size())) %
                static_cast<int>(g_brushSetNames.size());

            loadSelectedBrushSet();
            updateSetLabel(m_setLabel);
        });

        makeSmallButton("NEXT", 265.f, 85.f, [this]() {
            m_deleteArmed = false;
            loadBrushSetNames();

            if (g_brushSetNames.empty()) return;

            g_brushSelectedSet =
                (g_brushSelectedSet + 1) %
                static_cast<int>(g_brushSetNames.size());

            loadSelectedBrushSet();
            updateSetLabel(m_setLabel);
        });


        // ----------------------------------------------------
        // RANDOM / SEQUENTIAL
        // ----------------------------------------------------

        auto distributionLabel = CCLabelBMFont::create(
            g_brushRandomMode ? "RANDOM" : "SEQUENTIAL",
            "bigFont.fnt"
        );

        distributionLabel->setScale(0.30f);
        distributionLabel->setPosition({170.f, 85.f});
        m_mainLayer->addChild(distributionLabel);

        makeSmallButton(
            "RND/SEQ",
            170.f,
            28.f,
            [this, distributionLabel]() {
                m_deleteArmed = false;

                g_brushRandomMode = !g_brushRandomMode;

                distributionLabel->setString(
                    g_brushRandomMode
                        ? "RANDOM"
                        : "SEQUENTIAL"
                );
            }
        );


        // ----------------------------------------------------
        // BRUSH MODE SELECTION
        // ----------------------------------------------------

        auto brushModeLabel = CCLabelBMFont::create(
            getBrushModeName(),
            "bigFont.fnt"
        );

        brushModeLabel->setScale(0.30f);
        brushModeLabel->setPosition({170.f, 55.f});
        m_mainLayer->addChild(brushModeLabel);

        auto updateMode = [this, brushModeLabel]() {
            brushModeLabel->setString(
                getBrushModeName()
            );

            Mod::get()->setSavedValue<int>(
                "brush-mode",
                static_cast<int>(g_brushMode)
            );
        };

        makeSmallButton("PREV", 75.f, 55.f, [this, updateMode]() {
            m_deleteArmed = false;

            int mode = static_cast<int>(g_brushMode);
            mode = (mode - 1 + 4) % 4;

            g_brushMode = static_cast<BrushMode>(mode);

            updateMode();
        });

        makeSmallButton("NEXT", 265.f, 55.f, [this, updateMode]() {
            m_deleteArmed = false;

            int mode = static_cast<int>(g_brushMode);
            mode = (mode + 1) % 4;

            g_brushMode = static_cast<BrushMode>(mode);

            updateMode();
        });


        // ----------------------------------------------------
        // GEOMETRY WIDTH
        // ----------------------------------------------------

        auto geometryWidthLabel = CCLabelBMFont::create(
            fmt::format("WIDTH: {:.0f}", g_geometryBrushWidth).c_str(),
            "bigFont.fnt"
        );

        geometryWidthLabel->setScale(0.25f);
        geometryWidthLabel->setPosition({170.f, 5.f});
        m_mainLayer->addChild(geometryWidthLabel);

        auto updateGeometryWidth = [geometryWidthLabel]() {
            g_geometryBrushWidth = std::clamp(
                g_geometryBrushWidth,
                3.f,
                300.f
            );

            geometryWidthLabel->setString(
                fmt::format("WIDTH: {:.0f}", g_geometryBrushWidth).c_str()
            );

            Mod::get()->setSavedValue<float>(
                "brush-geometry-width",
                g_geometryBrushWidth
            );
        };

        makeSmallButton("LESS", 75.f, 5.f, [updateGeometryWidth]() {
            g_geometryBrushWidth -= 5.f;
            updateGeometryWidth();
        });

        makeSmallButton("MORE", 265.f, 5.f, [updateGeometryWidth]() {
            g_geometryBrushWidth += 5.f;
            updateGeometryWidth();
        });


        // ----------------------------------------------------
        // DELETE SET
        // ----------------------------------------------------

        makeSmallButton("DELETE", 250.f, 28.f, [this]() {
            if (!m_deleteArmed) {
                m_deleteArmed = true;
                m_status->setString("TAP DELETE AGAIN");
                return;
            }

            m_deleteArmed = false;
            deleteSelectedSet();
        });


        // ----------------------------------------------------
        // STATUS
        // ----------------------------------------------------

        m_status = CCLabelBMFont::create(
            g_brushActive ? "BRUSH ACTIVE" : "READY",
            "bigFont.fnt"
        );

        m_status->setScale(0.25f);
        m_status->setPosition({95.f, 28.f});
        m_mainLayer->addChild(m_status);

        m_status->setString(
            g_brushActive
                ? "BRUSH ACTIVE"
                : "TAP BRUSH BUTTON TO PAINT"
        );

        return true;
    }

public:
    static ObjectBrushPopup* create() {
        auto ret = new ObjectBrushPopup();

        if (ret->init()) {
            ret->autorelease();
            return ret;
        }

        delete ret;
        return nullptr;
    }
};
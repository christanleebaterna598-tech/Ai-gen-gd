#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/web.hpp>
#include <algorithm>
#include <array>
#include <random>

using namespace geode::prelude;

static constexpr char SYSTEM_PROMPT[] =
    "You build Geometry Dash levels using objects available in the editor. "
    "Reply with ONLY a JSON array, no prose or code fences. Each item has "
    "{\"id\": integer, \"x\": integer, \"y\": integer, "
    "\"rot\": optional number, \"scale\": optional number}. "
    "Coordinates are grid cells, 30 editor units per cell. x increases right, "
    "y increases up. Use valid Geometry Dash 2.2 object IDs. Maximum 300 objects. "
    "Create coherent playable layouts. For platformer requests, design a route "
    "with platforms, gaps, hazards, safe landing areas, and varied paths. "
    "Do not invent song IDs or claim to configure music or trigger behavior.";

static void showMessage(char const* message) {
    FLAlertLayer::create("AI Builder", message, "OK")->show();
}

static void placeGeneratedObjects(LevelEditorLayer* editor, std::string response) {
    if (!editor || !editor->m_objectLayer) {
        showMessage("The level editor is no longer available.");
        return;
    }

    auto first = response.find('[');
    auto last = response.rfind(']');
    if (first == std::string::npos || last == std::string::npos || last < first) {
        showMessage("The AI response did not contain a JSON object list.");
        return;
    }

    auto parsed = matjson::parse(response.substr(first, last - first + 1));
    if (!parsed || !parsed.unwrap().isArray()) {
        showMessage("Could not parse the AI response as a JSON array.");
        return;
    }

    auto values = parsed.unwrap().asArray();
    if (!values) {
        showMessage("The AI response contained an invalid object list.");
        return;
    }

    CCPoint origin = -editor->m_objectLayer->getPosition();
    int placed = 0;
    int skipped = 0;

    for (auto const& item : values.unwrap()) {
        if (placed >= 300) break;

        int id = item["id"].asInt().unwrapOr(0);
        int x = item["x"].asInt().unwrapOr(0);
        int y = item["y"].asInt().unwrapOr(0);
        if (id <= 0) {
            ++skipped;
            continue;
        }

        auto object = editor->createObject(
            id,
            origin + ccp(static_cast<float>(x) * 30.f + 15.f,
                         static_cast<float>(y) * 30.f + 15.f),
            false
        );

        if (!object) {
            ++skipped;
            continue;
        }

        if (auto rotation = item["rot"].asDouble()) {
            object->setRotation(static_cast<float>(rotation.unwrap()));
        }
        if (auto scale = item["scale"].asDouble()) {
            float value = static_cast<float>(scale.unwrap());
            if (value >= 0.05f && value <= 10.f) {
                object->setScale(value);
            }
        }
        ++placed;
    }

    FLAlertLayer::create(
        "AI Builder",
        fmt::format("Placed {} objects. Skipped {} invalid objects.", placed, skipped).c_str(),
        "OK"
    )->show();
}

class BuildPopup : public geode::Popup {
protected:
    Ref<LevelEditorLayer> m_editor;
    TextInput* m_input = nullptr;
    async::TaskHolder<web::WebResponse> m_request;
    float m_popupWidth = 320.f;

    bool init(LevelEditorLayer* editor) {
        auto winSize = CCDirector::get()->getWinSize();
        m_popupWidth = std::max(260.f, std::min(360.f, winSize.width - 24.f));
        float popupHeight = std::max(170.f, std::min(210.f, winSize.height - 32.f));
        if (!Popup::init(m_popupWidth, popupHeight)) return false;

        m_editor = editor;
        this->setTitle("AI Builder");

        m_input = TextInput::create(m_popupWidth - 40.f, "Describe your level section...");
        m_mainLayer->addChildAtPosition(m_input, Anchor::Center, ccp(0.f, 24.f));

        auto generateButton = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Generate"),
            this,
            menu_selector(BuildPopup::onBuild)
        );
        auto surpriseButton = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Surprise Me"),
            this,
            menu_selector(BuildPopup::onSurprise)
        );

        auto menu = CCMenu::create();
        menu->addChild(generateButton);
        menu->addChild(surpriseButton);
        generateButton->setPosition(ccp(-62.f, 0.f));
        surpriseButton->setPosition(ccp(62.f, 0.f));
        menu->setPosition(ccp(m_popupWidth / 2.f, 48.f));
        m_mainLayer->addChild(menu);

        return true;
    }

    void onSurprise(CCObject*) {
        static constexpr std::array<char const*, 8> ideas = {
            "Create a surprising fast-paced classic mode section with alternating jumps, varied obstacle spacing, and a clear finish.",
            "Create a platformer adventure room with a winding route, multiple platforms, safe landing areas, hazards, and a small optional challenge.",
            "Create a mysterious cave-themed section with layered paths, compact jumps, wide platforms, and a dramatic final obstacle.",
            "Create a colorful neon section with alternating low and high routes, rhythmic obstacle patterns, and varied structure silhouettes.",
            "Create a difficult but readable challenge section with precise jumps, changing platform heights, and fair landing space.",
            "Create a relaxed beginner-friendly platformer section with broad platforms, gentle gaps, clear hazards, and an easy route to the exit.",
            "Create a chaotic-looking but playable classic section with varied obstacle patterns, short transitions, and a strong visual rhythm.",
            "Create a floating-island platformer section with separated platforms, vertical movement, hazards, and an optional route."
        };

        static std::mt19937 rng(std::random_device{}());
        std::uniform_int_distribution<size_t> pick(0, ideas.size() - 1);
        if (m_input) {
            m_input->setString(ideas[pick(rng)]);
            onBuild(nullptr);
        }
    }

    void onBuild(CCObject*) {
        if (!m_input || !m_editor) {
            showMessage("The editor is no longer available.");
            return;
        }

        auto prompt = m_input->getString();
        if (prompt.empty()) {
            showMessage("Describe what you want to build first.");
            return;
        }

        auto key = Mod::get()->getSettingValue<std::string>("api-key");
        if (key.empty()) {
            showMessage("Set your Anthropic API key in the mod settings first.");
            return;
        }

        matjson::Value body;
        body["model"] = "claude-sonnet-5-5";
        body["max_tokens"] = 4000;
        body["system"] = SYSTEM_PROMPT;
        body["messages"][0]["role"] = "user";
        body["messages"][0]["content"] = prompt.c_str();

        web::WebRequest request;
        request.header("x-api-key", key);
        request.header("anthropic-version", "2023-06-01");
        request.header("content-type", "application/json");
        request.bodyJSON(body);

        Ref<LevelEditorLayer> editor = m_editor;
        showMessage("Sending your build request. Please wait...");
        m_request.spawn(
            request.post("https://api.anthropic.com/v1/messages"),
            [editor](web::WebResponse response) {
                if (response.code() < 200 || response.code() >= 300) {
                    showMessage("The AI service returned an error. Check your API key and account usage.");
                    return;
                }

                auto json = response.json();
                if (!json || json.unwrap().contains("error")) {
                    showMessage("Could not read the AI service response.");
                    return;
                }

                auto content = json.unwrap()["content"].asArray();
                if (!content || content.unwrap().empty()) {
                    showMessage("The AI returned an empty response.");
                    return;
                }

                auto text = content.unwrap()[0]["text"].asString();
                if (!text || text.unwrap().empty()) {
                    showMessage("The AI returned no build instructions.");
                    return;
                }

                placeGeneratedObjects(editor, text.unwrap());
            }
        );
    }

public:
    static BuildPopup* create(LevelEditorLayer* editor) {
        auto popup = new BuildPopup();
        if (popup->init(editor)) {
            popup->autorelease();
            return popup;
        }
        delete popup;
        return nullptr;
    }
};

class $modify(AIEditorUI, EditorUI) {
    bool init(LevelEditorLayer* editor) {
        if (!EditorUI::init(editor)) return false;

        auto button = CCMenuItemExt::createSpriteExtra(
            ButtonSprite::create("AI"),
            [editor](CCObject*) {
                if (auto popup = BuildPopup::create(editor)) {
                    popup->show();
                }
            }
        );

        auto menu = CCMenu::create();
        menu->addChild(button);
        menu->setPosition(ccp(48.f, CCDirector::get()->getWinSize().height - 28.f));
        this->addChild(menu, 100);
        return true;
    }
};

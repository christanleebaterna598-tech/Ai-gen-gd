#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/utils/web.hpp>

using namespace geode::prelude;

static const char* SYSTEM_PROMPT =
    "You build Geometry Dash levels using objects available in the editor. "
    "Reply with ONLY a JSON array, no text and no code fences. Each item: "
    "{\"id\":int,\"x\":int,\"y\":int,\"rot\":int(optional, degrees),"
    "\"scale\":number(optional)}. x and y are grid cells (1 cell = 30 units), "
    "x starts at 0 going right, y starts at 0 going up. Use real Geometry Dash "
    "2.2 object IDs for blocks, spikes, saws, orbs, pads, portals, slopes, "
    "decorations and anything else the request needs. Only use IDs you are "
    "sure of. Maximum 300 objects.";

class BuildPopup : public Popup<LevelEditorLayer*> {
protected:
    LevelEditorLayer* m_lel = nullptr;
    TextInput* m_input = nullptr;
    EventListener<web::WebTask> m_listener;

    bool setup(LevelEditorLayer* lel) override {
        m_lel = lel;
        this->setTitle("AI Builder");

        m_input = TextInput::create(260.f, "e.g. a staircase with spikes");
        m_mainLayer->addChildAtPosition(m_input, Anchor::Center, {0, 10});

        auto btn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Build"),
            this,
            menu_selector(BuildPopup::onBuild)
        );
        m_buttonMenu->addChildAtPosition(btn, Anchor::Bottom, {0, 30});
        return true;
    }

    void place(std::string response) {
        // Accept a JSON array even if the API surrounds it with extra text.
        auto first = response.find('[');
        auto last = response.rfind(']');
        if (first == std::string::npos || last == std::string::npos || last < first) {
            FLAlertLayer::create("AI Builder", "The AI response did not contain a JSON object list.", "OK")->show();
            return;
        }

        response = response.substr(first, last - first + 1);
        auto parsed = matjson::parse(response);
        if (!parsed || !parsed.unwrap().isArray()) {
            FLAlertLayer::create("AI Builder", "Could not read the AI response as a JSON array.", "OK")->show();
            return;
        }

        auto objects = parsed.unwrap().asArray();
        if (!objects) {
            FLAlertLayer::create("AI Builder", "The AI response contained an invalid object list.", "OK")->show();
            return;
        }

        // Place generated objects near the current editor view.
        CCPoint origin = -m_lel->m_objectLayer->getPosition();
        auto toolbox = ObjectToolbox::sharedState();
        int placed = 0;
        int skipped = 0;

        for (auto& item : objects.unwrap()) {
            if (placed >= 300) break;

            int id = item["id"].asInt().unwrapOr(0);
            auto frame = id > 0 ? toolbox->intKeyToFrame(id) : nullptr;
            if (!frame || std::string(frame).empty()) {
                skipped++;
                continue;
            }

            int x = item["x"].asInt().unwrapOr(0);
            int y = item["y"].asInt().unwrapOr(0);

            auto object = m_lel->createObject(
                id,
                origin + ccp(x * 30.f + 15.f, y * 30.f + 15.f),
                false
            );

            if (!object) {
                skipped++;
                continue;
            }

            if (auto rotation = item["rot"].asInt()) {
                object->setRotation(static_cast<float>(rotation.unwrap()));
            }
            if (auto scale = item["scale"].asDouble()) {
                float value = static_cast<float>(scale.unwrap());
                if (value > 0.05f && value <= 10.f) {
                    object->setScale(value);
                }
            }
            placed++;
        }

        FLAlertLayer::create(
            "AI Builder",
            fmt::format("Placed {} objects. Skipped {} invalid objects.", placed, skipped).c_str(),
            "OK"
        )->show();
    }

    void onBuild(CCObject*) {
        auto prompt = m_input->getString();
        if (prompt.empty()) {
            FLAlertLayer::create("AI Builder", "Describe what you want to build first.", "OK")->show();
            return;
        }

        auto key = Mod::get()->getSettingValue<std::string>("api-key");
        if (key.empty()) {
            FLAlertLayer::create("AI Builder", "Set your Anthropic API key in the mod settings.", "OK")->show();
            return;
        }

        matjson::Value body;
        body["model"] = "claude-sonnet-5-5";
        body["max_tokens"] = 4000;
        body["system"] = SYSTEM_PROMPT;
        body["messages"][0]["role"] = "user";
        body["messages"][0]["content"] = prompt;

        Ref<BuildPopup> self = this;
        m_listener.bind([self](web::WebTask::Event* event) {
            if (auto* result = event->getValue()) {
                auto json = result->json().unwrapOr(matjson::Value());

                if (json.contains("error")) {
                    auto message = json["error"]["message"].asString().unwrapOr("The API request failed.");
                    FLAlertLayer::create("AI Builder", message.c_str(), "OK")->show();
                    return;
                }

                auto content = json["content"].asArray();
                if (!content || content.unwrap().empty()) {
                    FLAlertLayer::create("AI Builder", "The API returned an empty response.", "OK")->show();
                    return;
                }

                auto responseText = content.unwrap()[0]["text"].asString().unwrapOr("");
                if (responseText.empty()) {
                    FLAlertLayer::create("AI Builder", "The AI returned no build instructions.", "OK")->show();
                    return;
                }

                self->place(responseText);
            }
        });

        auto request = web::WebRequest();
        request.header("x-api-key", key);
        request.header("anthropic-version", "2023-06-01");
        request.header("content-type", "application/json");
        request.bodyJSON(body);
        m_listener.setFilter(request.post("https://api.anthropic.com/v1/messages"));
    }

public:
    static BuildPopup* create(LevelEditorLayer* lel) {
        auto popup = new BuildPopup();
        if (popup->initAnchored(300.f, 160.f, lel)) {
            popup->autorelease();
            return popup;
        }
        delete popup;
        return nullptr;
    }
};

class $modify(AIEditorUI, EditorUI) {
    bool init(LevelEditorLayer* lel) {
        if (!EditorUI::init(lel)) return false;

        auto button = CCMenuItemExt::createSpriteExtra(
            ButtonSprite::create("AI"),
            [lel](CCObject*) {
                BuildPopup::create(lel)->show();
            }
        );

        auto menu = CCMenu::create();
        menu->addChild(button);
        menu->setPosition({
            50.f,
            CCDirector::get()->getWinSize().height - 30.f
        });
        this->addChild(menu, 100);
        return true;
    }
};
#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <algorithm>
#include <string>

using namespace geode::prelude;

enum class GDControlMode { Cube, Ship, Ball, UFO, Wave, Robot, Spider, Swing };

// Offline adaptive spike-jump prototype with per-level JSON learning.
class $modify(GDAIPlayLayer, PlayLayer) {
    struct Fields {
        bool enabled = true;
        bool jumpHeld = false;
        bool initialized = false;
        bool pendingSpike = false;
        GDControlMode controlMode = GDControlMode::Cube;
        float releaseTimer = 0.f;
        float jumpHoldDuration = 0.075f;
        float estimatedSpeed = 0.f;
        float lastFrameX = 0.f;
        float cooldown = 0.f;
        float triggerDistance = 58.f;
        float pendingSpikeX = 0.f;
        float lastPlayerX = 0.f;
        int successfulJumps = 0;
        int failedJumps = 0;
        int levelID = 0;
        CCLabelBMFont* toggleLabel = nullptr;
    };

    // Not const: Geode's m_fields accessor is non-const.
    std::string levelKey() {
        return std::to_string(m_fields->levelID);
    }

    void loadLearning() {
        auto& f = m_fields;
        if (f->initialized) return;

        f->levelID = m_level ? m_level->m_levelID : 0;
        auto allLevels = Mod::get()->getSavedValue<matjson::Value>(
            "level-learning-json", matjson::Value()
        );
        auto key = levelKey();

        if (allLevels.contains(key)) {
            auto const& data = allLevels[key];
            f->triggerDistance = static_cast<float>(
                data["triggerDistance"].asDouble().unwrapOr(58.0)
            );
            f->successfulJumps = static_cast<int>(
                data["successfulJumps"].asInt().unwrapOr(0)
            );
            f->failedJumps = static_cast<int>(
                data["failedJumps"].asInt().unwrapOr(0)
            );
        }

        f->triggerDistance = std::clamp(f->triggerDistance, 42.f, 72.f);
        f->enabled = Mod::get()->getSavedValue<bool>("ai-enabled", true);
        f->initialized = true;
    }

    void saveLearning() {
        auto& f = m_fields;
        auto allLevels = Mod::get()->getSavedValue<matjson::Value>(
            "level-learning-json", matjson::Value()
        );

        matjson::Value data;
        data["levelID"] = f->levelID;
        data["triggerDistance"] = f->triggerDistance;
        data["successfulJumps"] = f->successfulJumps;
        data["failedJumps"] = f->failedJumps;
        allLevels[levelKey()] = data;

        Mod::get()->setSavedValue<matjson::Value>("level-learning-json", allLevels);
    }

    void refreshToggleLabel() {
        if (m_fields->toggleLabel) {
            m_fields->toggleLabel->setString(
                m_fields->enabled ? "GD-AI: ON" : "GD-AI: OFF"
            );
        }
    }

    void onToggleAI(CCObject*) {
        loadLearning();
        auto& f = m_fields;
        f->enabled = !f->enabled;
        Mod::get()->setSavedValue<bool>("ai-enabled", f->enabled);

        if (!f->enabled && f->jumpHeld && m_player1) {
            m_player1->releaseButton(PlayerButton::Jump);
            f->jumpHeld = false;
        }
        refreshToggleLabel();
    }

    void onEnter() {
        PlayLayer::onEnter();
        loadLearning();

        if (!m_fields->toggleLabel) {
            auto label = CCLabelBMFont::create(
                m_fields->enabled ? "GD-AI: ON" : "GD-AI: OFF",
                "bigFont.fnt"
            );
            label->setScale(1.35f);

            auto item = CCMenuItemLabel::create(
                label, this, menu_selector(GDAIPlayLayer::onToggleAI)
            );
            auto menu = CCMenu::create(item, nullptr);
            auto win = CCDirector::get()->getWinSize();
            menu->setPosition({win.width - 112.f, win.height - 82.f});
            this->addChild(menu, 10000);
            m_fields->toggleLabel = label;
        }
        refreshToggleLabel();
    }

    GDControlMode detectControlMode() {
        if (!m_player1) return GDControlMode::Cube;
        if (m_player1->m_isShip) return GDControlMode::Ship;
        if (m_player1->m_isBall) return GDControlMode::Ball;
        if (m_player1->m_isBird) return GDControlMode::UFO;
        if (m_player1->m_isDart) return GDControlMode::Wave;
        if (m_player1->m_isRobot) return GDControlMode::Robot;
        if (m_player1->m_isSpider) return GDControlMode::Spider;
        if (m_player1->m_isSwing) return GDControlMode::Swing;
        return GDControlMode::Cube;
    }

    float baseHoldForMode() {
        switch (m_fields->controlMode) {
            case GDControlMode::Ship: return 0.105f;
            case GDControlMode::Ball: return 0.060f;
            case GDControlMode::UFO: return 0.055f;
            case GDControlMode::Wave: return 0.035f;
            case GDControlMode::Robot: return 0.110f;
            case GDControlMode::Spider: return 0.045f;
            case GDControlMode::Swing: return 0.075f;
            default: return 0.075f;
        }
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        loadLearning();

        auto& f = m_fields;
        // Also pick up changes made from the pause menu.
        f->enabled = Mod::get()->getSavedValue<bool>("ai-enabled", f->enabled);
        refreshToggleLabel();

        if (!f->enabled || !m_player1 || !m_objects) return;

        // Track all standard movement modes so the controller never assumes cube physics.
        f->controlMode = detectControlMode();
        f->cooldown = std::max(0.f, f->cooldown - dt);

        if (f->jumpHeld && (f->releaseTimer -= dt) <= 0.f) {
            m_player1->releaseButton(PlayerButton::Jump);
            f->jumpHeld = false;
        }

        const float x = m_player1->getPositionX();
        if (dt > 0.0001f) {
            const float measuredSpeed = std::abs(x - f->lastFrameX) / dt;
            f->estimatedSpeed = f->estimatedSpeed == 0.f
                ? measuredSpeed
                : (f->estimatedSpeed * 0.8f + measuredSpeed * 0.2f);
        }
        f->lastFrameX = x;

        if (f->lastPlayerX > 100.f && x < f->lastPlayerX - 100.f) {
            f->pendingSpike = false;
        }
        f->lastPlayerX = x;

        if (f->pendingSpike && x > f->pendingSpikeX + 30.f) {
            f->pendingSpike = false;
            ++f->successfulJumps;

            if (f->successfulJumps % 3 == 0) {
                f->triggerDistance = std::max(42.f, f->triggerDistance - 0.5f);
            }
            saveLearning();
        }

        if (f->pendingSpike || f->cooldown > 0.f) return;

        float nearest = 100000.f;
        for (auto* obj : CCArrayExt<GameObject>(m_objects)) {
            if (!obj || obj->m_isDisabled || obj->m_objectID != 8) continue;
            const float dx = obj->getPositionX() - x;
            if (dx > 0.f && dx < nearest) nearest = dx;
        }

        if (nearest < f->triggerDistance && nearest > f->triggerDistance - 18.f) {
            m_player1->pushButton(PlayerButton::Jump);
            f->jumpHeld = true;
            // Variable hold time: maintain the press long enough to model a deliberate
            // human tap/hold, while scaling conservatively with observed scroll speed.
            f->jumpHoldDuration = std::clamp(
                baseHoldForMode() + f->estimatedSpeed * 0.00018f, 0.025f, 0.18f
            );
            f->releaseTimer = f->jumpHoldDuration;
            f->cooldown = 0.22f;
            f->pendingSpike = true;
            f->pendingSpikeX = x + nearest;
        }
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        loadLearning();
        auto& f = m_fields;

        if (player == m_player1 && f->pendingSpike) {
            f->pendingSpike = false;
            ++f->failedJumps;
            f->triggerDistance = std::min(72.f, f->triggerDistance + 1.5f);
            saveLearning();
        }

        PlayLayer::destroyPlayer(player, object);
    }

    void onQuit() {
        if (m_player1 && m_fields->jumpHeld) {
            m_player1->releaseButton(PlayerButton::Jump);
        }
        PlayLayer::onQuit();
    }
};

// A second large toggle is available on the pause screen.
class $modify(GDAIPauseLayer, PauseLayer) {
    struct Fields {
        CCLabelBMFont* toggleLabel = nullptr;
    };

    void refreshPauseToggle() {
        if (m_fields->toggleLabel) {
            bool enabled = Mod::get()->getSavedValue<bool>("ai-enabled", true);
            m_fields->toggleLabel->setString(enabled ? "GD-AI: ON" : "GD-AI: OFF");
        }
    }

    void onToggleAIFromPause(CCObject*) {
        bool enabled = Mod::get()->getSavedValue<bool>("ai-enabled", true);
        enabled = !enabled;
        Mod::get()->setSavedValue<bool>("ai-enabled", enabled);
        refreshPauseToggle();
    }

    void customSetup() {
        PauseLayer::customSetup();

        auto label = CCLabelBMFont::create(
            Mod::get()->getSavedValue<bool>("ai-enabled", true)
                ? "GD-AI: ON" : "GD-AI: OFF",
            "bigFont.fnt"
        );
        label->setScale(1.25f);

        auto item = CCMenuItemLabel::create(
            label, this, menu_selector(GDAIPauseLayer::onToggleAIFromPause)
        );
        auto menu = CCMenu::create(item, nullptr);
        auto win = CCDirector::get()->getWinSize();
        menu->setPosition({win.width - 105.f, 68.f});
        this->addChild(menu, 10000);

        m_fields->toggleLabel = label;
        refreshPauseToggle();
    }
};

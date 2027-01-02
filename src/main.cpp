#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <algorithm>
#include <cmath>
#include <string>

using namespace geode::prelude;

enum class GDControlMode { Cube, Ship, Ball, UFO, Wave, Robot, Spider, Swing };

class $modify(GDAIPlayLayer, PlayLayer) {
    struct Fields {
        bool enabled = true;
        bool jumpHeld = false;
        bool initialized = false;
        bool hasSpeedSample = false;
        bool pendingSpike = false;
        bool wasDual = false;
        bool wasPlatformer = false;
        bool orbHeld1 = false;
        bool orbHeld2 = false;
        GDControlMode controlMode = GDControlMode::Cube;
        GDControlMode controlMode2 = GDControlMode::Cube;
        float releaseTimer = 0.f;
        float orbRelease1 = 0.f;
        float orbRelease2 = 0.f;
        float orbCooldown1 = 0.f;
        float orbCooldown2 = 0.f;
        float jumpHoldDuration = 0.075f;
        float estimatedSpeed = 0.f;
        float lastFrameX = 0.f;
        float cooldown = 0.f;
        float triggerDistances[8] = {58.f,58.f,58.f,58.f,58.f,58.f,58.f,58.f};
        float pendingSpikeX = 0.f;
        float pendingTriggerX = 0.f;
        int pendingModeIndex = 0;
        int failureStreak[8] = {};
        float lastPlayerX = 0.f;
        float lastPortalX = -10000.f;
        float lastPlayerSpeed = 0.f;
        int successfulJumps = 0;
        int failedJumps = 0;
        int levelID = 0;
        int portalTransitions = 0;
        int orbActivations = 0;
        CCLabelBMFont* toggleLabel = nullptr;
    };

    std::string levelKey() { return std::to_string(m_fields->levelID); }

    int modeIndex(GDControlMode mode) {
        switch (mode) {
            case GDControlMode::Cube: return 0; case GDControlMode::Ship: return 1;
            case GDControlMode::Ball: return 2; case GDControlMode::UFO: return 3;
            case GDControlMode::Wave: return 4; case GDControlMode::Robot: return 5;
            case GDControlMode::Spider: return 6; case GDControlMode::Swing: return 7;
        }
        return 0;
    }
    const char* modeLearningKey(int index) {
        static const char* keys[] = {"trigger_Cube","trigger_Ship","trigger_Ball","trigger_UFO","trigger_Wave","trigger_Robot","trigger_Spider","trigger_Swing"};
        return keys[std::clamp(index,0,7)];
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
            for (int i=0;i<8;++i) f->triggerDistances[i]=static_cast<float>(data[modeLearningKey(i)].asDouble().unwrapOr(58.0));
            f->successfulJumps = static_cast<int>(data["successfulJumps"].asInt().unwrapOr(0));
            f->failedJumps = static_cast<int>(data["failedJumps"].asInt().unwrapOr(0));
            for (int i=0;i<8;++i) f->failureStreak[i]=static_cast<int>(data[std::string("failure_")+std::to_string(i)].asInt().unwrapOr(0));
        }
        for (int i=0;i<8;++i) f->triggerDistances[i]=std::clamp(f->triggerDistances[i],30.f,100.f);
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
        for (int i=0;i<8;++i) data[modeLearningKey(i)]=f->triggerDistances[i];
        data["successfulJumps"] = f->successfulJumps;
        data["failedJumps"] = f->failedJumps;
        for (int i=0;i<8;++i) data[std::string("failure_")+std::to_string(i)]=f->failureStreak[i];
        allLevels[levelKey()] = data;
        Mod::get()->setSavedValue<matjson::Value>("level-learning-json", allLevels);
    }

    void refreshToggleLabel() {
        if (m_fields->toggleLabel) {
            m_fields->toggleLabel->setString(m_fields->enabled ? "GD-AI: ON" : "GD-AI: OFF");
        }
    }

    void releaseAllAIInputs() {
        if (m_player1) {
            if (m_fields->jumpHeld || m_fields->orbHeld1)
                m_player1->releaseButton(PlayerButton::Jump);
        }
        if (m_player2 && m_fields->orbHeld2)
            m_player2->releaseButton(PlayerButton::Jump);
        m_fields->jumpHeld = false;
        m_fields->orbHeld1 = false;
        m_fields->orbHeld2 = false;
    }

    void onToggleAI(CCObject*) {
        loadLearning();
        m_fields->enabled = !m_fields->enabled;
        Mod::get()->setSavedValue<bool>("ai-enabled", m_fields->enabled);
        if (!m_fields->enabled) releaseAllAIInputs();
        refreshToggleLabel();
    }

    void onEnter() {
        PlayLayer::onEnter();
        loadLearning();
        if (!m_fields->toggleLabel) {
            auto label = CCLabelBMFont::create(
                m_fields->enabled ? "GD-AI: ON" : "GD-AI: OFF", "bigFont.fnt"
            );
            label->setScale(0.95f);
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

    GDControlMode detectControlMode(PlayerObject* player) {
        if (!player) return GDControlMode::Cube;
        if (player->m_isShip) return GDControlMode::Ship;
        if (player->m_isBall) return GDControlMode::Ball;
        if (player->m_isBird) return GDControlMode::UFO;
        if (player->m_isDart) return GDControlMode::Wave;
        if (player->m_isRobot) return GDControlMode::Robot;
        if (player->m_isSpider) return GDControlMode::Spider;
        if (player->m_isSwing) return GDControlMode::Swing;
        return GDControlMode::Cube;
    }

    float baseHoldForMode(GDControlMode mode) {
        switch (mode) {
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

    bool isHazardObject(int id) {
        switch (id) {
            case 2: case 3: case 8: case 9: case 39: case 88: case 89:
            case 98: case 103: case 137: case 138: case 139:
            case 144: case 145: case 154: case 155: case 156:
            case 177: case 178: case 179: case 180: case 181: case 182:
            case 183: case 184: case 185: case 186: case 187: case 188:
            case 189: case 205: case 216: case 217: case 218:
            case 363: case 364: case 365: case 366: case 367: case 368:
            case 392: case 397: case 398: case 399: case 421: case 422:
            case 446: case 447: case 448: case 449: case 458: case 459:
            case 991: case 1701: case 1702: case 1703:
            case 1705: case 1706: case 1707: case 1708: case 1709: case 1710:
            case 1711: case 1712: case 1713: case 1714: case 1715: case 1716:
            case 1717: case 1718: case 1719: case 1720: case 1721: case 1722:
            case 1723: case 1724: case 1725: case 1726: case 1727: case 1728:
            case 1729: case 1730: case 1731: case 1732: case 1733:
            case 1734: case 1735: case 1736: case 2012:
                return true;
            default:
                return false;
        }
    }

    bool isOrbObject(int id) {
        switch (id) {
            case 36: case 84: case 141: case 1022:
            case 1330: case 1333: case 1594: case 1704: case 1751:
                return true;
            default:
                return false;
        }
    }

    // Orbs only activate when a jump input overlaps the orb. Pads remain game-controlled.
    void updateOrbInput(PlayerObject* player, bool& held, float& release,
                        float& cooldown, float dt) {
        if (!player || !m_objects) return;
        cooldown = std::max(0.f, cooldown - dt);
        if (held) {
            release -= dt;
            if (release <= 0.f) {
                player->releaseButton(PlayerButton::Jump);
                held = false;
            }
        }
        if (held || cooldown > 0.f) return;

        auto pos = player->getPosition();
        for (auto* obj : CCArrayExt<GameObject>(m_objects)) {
            if (!obj || obj->m_isDisabled || !isOrbObject(obj->m_objectID)) continue;
            const float dx = obj->getPositionX() - pos.x;
            const float dy = obj->getPositionY() - pos.y;
            // Small contact window avoids firing at distant orbs on the same lane.
            if (std::abs(dx) <= 19.f && std::abs(dy) <= 24.f) {
                player->pushButton(PlayerButton::Jump);
                held = true;
                release = 0.045f;
                cooldown = 0.16f;
                ++m_fields->orbActivations;
                break;
            }
        }
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        loadLearning();
        auto& f = m_fields;
        f->enabled = Mod::get()->getSavedValue<bool>("ai-enabled", f->enabled);
        refreshToggleLabel();
        if (!f->enabled || !m_player1 || !m_objects) return;

        f->controlMode = detectControlMode(m_player1);
        f->controlMode2 = detectControlMode(m_player2);
        const bool dualNow = m_gameState.m_isDualMode;
        if (dualNow != f->wasDual) {
            f->wasDual = dualNow;
            f->pendingSpike = false;
            f->cooldown = 0.f;
        }
        if (m_isPlatformer != f->wasPlatformer) {
            f->wasPlatformer = m_isPlatformer;
            f->pendingSpike = false;
            f->cooldown = 0.f;
        }

        // Portal transitions are detected from the live player physics state.
        // The game itself performs portal collision, teleport and mode changes.
        const float playerSpeed = m_player1->m_playerSpeed;
        if (std::abs(playerSpeed - f->lastPlayerSpeed) > 0.001f ||
            f->controlMode != GDControlMode::Cube) {
            if (std::abs(m_player1->getPositionX() - f->lastPortalX) > 12.f) {
                ++f->portalTransitions;
                f->lastPortalX = m_player1->getPositionX();
            }
        }
        f->lastPlayerSpeed = playerSpeed;

        updateOrbInput(m_player1, f->orbHeld1, f->orbRelease1, f->orbCooldown1, dt);
        if (dualNow && m_player2) {
            updateOrbInput(m_player2, f->orbHeld2, f->orbRelease2, f->orbCooldown2, dt);
        } else if (m_player2 && f->orbHeld2) {
            m_player2->releaseButton(PlayerButton::Jump);
            f->orbHeld2 = false;
        }

        f->cooldown = std::max(0.f, f->cooldown - dt);
        if (f->jumpHeld && (f->releaseTimer -= dt) <= 0.f) {
            m_player1->releaseButton(PlayerButton::Jump);
            if (dualNow && m_player2) m_player2->releaseButton(PlayerButton::Jump);
            f->jumpHeld = false;
        }

        const float x = m_player1->getPositionX();
        if (!f->hasSpeedSample) {
            // Ignore the first position sample so the spawn offset is not mistaken for speed.
            f->lastFrameX = x;
            f->hasSpeedSample = true;
        } else if (dt > 0.0001f) {
            const float measuredSpeed = std::abs(x - f->lastFrameX) / dt;
            f->estimatedSpeed = f->estimatedSpeed == 0.f
                ? measuredSpeed : (f->estimatedSpeed * 0.8f + measuredSpeed * 0.2f);
            f->lastFrameX = x;
        }

        if (f->lastPlayerX > 100.f && x < f->lastPlayerX - 100.f)
            f->pendingSpike = false;
        f->lastPlayerX = x;

        if (f->pendingSpike && x > f->pendingSpikeX + 30.f) {
            f->pendingSpike = false;
            ++f->successfulJumps;
            const int learnedMode = f->pendingModeIndex;
            auto& learnedDistance=f->triggerDistances[learnedMode];
            learnedDistance=std::clamp(learnedDistance-1.25f,30.f,100.f);
            f->failureStreak[learnedMode]=0;
            saveLearning();
        }

        if (f->pendingSpike || f->cooldown > 0.f) return;

        float nearest = 100000.f;
        const float playerY = m_player1->getPositionY();
        for (auto* obj : CCArrayExt<GameObject>(m_objects)) {
            if (!obj || obj->m_isDisabled || !isHazardObject(obj->m_objectID)) continue;
            const float dx = obj->getPositionX() - x;
            const float dy = std::abs(obj->getPositionY() - playerY);
            const float verticalWindow = m_isPlatformer ? 85.f : 42.f;
            if (dx > 0.f && dx < nearest && dy < verticalWindow) nearest = dx;
        }

        // Use a speed-aware lookahead and accept the whole approach window.
        // The old narrow 18-unit band could be skipped entirely on fast frames,
        // leaving the player to pass a spike without ever issuing a jump.
        const float frameLead = f->estimatedSpeed * std::max(dt, 0.f) * 1.5f;
        auto& learnedDistance=f->triggerDistances[modeIndex(f->controlMode)];
        const float triggerThreshold=learnedDistance+frameLead;
        if (nearest > 0.f && nearest <= triggerThreshold) {
            m_player1->pushButton(PlayerButton::Jump);
            if (dualNow && m_player2) m_player2->pushButton(PlayerButton::Jump);
            f->jumpHeld = true;
            f->jumpHoldDuration = std::clamp(
                baseHoldForMode(f->controlMode) + f->estimatedSpeed * 0.00018f,
                0.025f, 0.18f
            );
            f->releaseTimer = f->jumpHoldDuration;
            f->cooldown = 0.22f;
            f->pendingSpike = true;
            f->pendingSpikeX = x + nearest;
            f->pendingTriggerX = x;
            f->pendingModeIndex = modeIndex(f->controlMode);
        }
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        loadLearning();
        auto& f = m_fields;
        if ((player == m_player1 || (m_gameState.m_isDualMode && player == m_player2))
            && f->pendingSpike) {
            const float impactX = object ? object->getPositionX()
                : (player ? player->getPositionX() : f->pendingSpikeX);
            const bool relatedImpact = !object ||
                (isHazardObject(object->m_objectID) &&
                 std::abs(impactX - f->pendingSpikeX) <= 90.f);
            f->pendingSpike = false;
            if (relatedImpact) {
                ++f->failedJumps;
                const int learnedMode = f->pendingModeIndex;
                auto& learnedDistance = f->triggerDistances[learnedMode];
                auto& streak = f->failureStreak[learnedMode];
                streak = std::min(streak + 1, 8);
                // Repeated misses move the next attempt noticeably earlier.
                // Use the collision object's X rather than the player's reset position.
                if (impactX <= f->pendingSpikeX + 20.f) {
                    const float correction = std::min(10.f, 3.f + streak * 1.5f);
                    learnedDistance = std::clamp(learnedDistance + correction, 30.f, 100.f);
                } else {
                    learnedDistance = std::clamp(learnedDistance - 1.f, 30.f, 100.f);
                }
                saveLearning();
            }
        }
        PlayLayer::destroyPlayer(player, object);
    }

    void onQuit() {
        releaseAllAIInputs();
        PlayLayer::onQuit();
    }
};

class $modify(GDAIPauseLayer, PauseLayer) {
    struct Fields { CCLabelBMFont* toggleLabel = nullptr; };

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
            Mod::get()->getSavedValue<bool>("ai-enabled", true) ? "GD-AI: ON" : "GD-AI: OFF",
            "bigFont.fnt"
        );
        label->setScale(0.95f);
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

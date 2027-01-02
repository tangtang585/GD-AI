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
        bool pendingOrb = false;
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
        float orbRanges[8] = {19.f,19.f,19.f,19.f,19.f,19.f,19.f,19.f};
        float holdAdjustments[8] = {};
        // Separate learned timing for classic/platformer and solo/dual contexts.
        float contextTriggerDistances[4][8] = {};
        float contextHoldAdjustments[4][8] = {};
        float pendingOrbX = 0.f;
        float pendingSpikeX = 0.f;
        float pendingTriggerX = 0.f;
        int pendingModeIndex = 0;
        int failureStreak[8] = {};
        int orbFailureStreak[8] = {};
        int portalModeTransitions[8] = {};
        int pendingOrbMode = 0;
        int lastObservedMode = 0;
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
    int learningContext() {
        return (m_isPlatformer ? 2 : 0) + (m_gameState.m_isDualMode ? 1 : 0);
    }
    const char* modeLearningKey(int index) {
        static const char* keys[] = {"trigger_Cube","trigger_Ship","trigger_Ball","trigger_UFO","trigger_Wave","trigger_Robot","trigger_Spider","trigger_Swing"};
        return keys[std::clamp(index,0,7)];
    }

    // Seed a conservative prior, then blend in experience gathered from other levels.
    // These are starting heuristics, not claims of simulated Geometry Dash physics.
    void applyPreLearning() {
        static const float triggerSeed[8] = {58.f,64.f,56.f,60.f,68.f,58.f,54.f,62.f};
        static const float orbSeed[8] = {19.f,20.f,18.f,20.f,21.f,19.f,18.f,20.f};
        static const float holdSeed[8] = {0.f,0.010f,0.f,0.005f,0.f,0.020f,0.f,0.015f};
        auto global = Mod::get()->getSavedValue<matjson::Value>("global-prelearning-json", matjson::Value());
        for (int i=0;i<8;++i) {
            m_fields->triggerDistances[i] = triggerSeed[i];
            m_fields->orbRanges[i] = orbSeed[i];
            m_fields->holdAdjustments[i] = holdSeed[i];
        }
        for (int c=0;c<4;++c) for (int i=0;i<8;++i) {
            const float contextOffset = ((c & 2) ? 4.f : 0.f) + ((c & 1) ? 2.f : 0.f);
            const auto suffix = std::to_string(c) + "_" + std::to_string(i);
            const auto triggerKey = std::string("trigger_") + suffix;
            const auto holdKey = std::string("hold_") + suffix;
            m_fields->contextTriggerDistances[c][i] = static_cast<float>(
                global[triggerKey].asDouble().unwrapOr(triggerSeed[i] + contextOffset));
            m_fields->contextHoldAdjustments[c][i] = static_cast<float>(
                global[holdKey].asDouble().unwrapOr(holdSeed[i] + ((c & 1) ? 0.005f : 0.f)));
        }
        for (int i=0;i<8;++i) {
            m_fields->orbRanges[i] = static_cast<float>(global[std::string("orb_")+std::to_string(i)].asDouble().unwrapOr(m_fields->orbRanges[i]));
            m_fields->holdAdjustments[i] = static_cast<float>(global[std::string("orb_hold_")+std::to_string(i)].asDouble().unwrapOr(m_fields->holdAdjustments[i]));
        }
    }

    void updateGlobalPreLearning(int context, int mode) {
        auto global = Mod::get()->getSavedValue<matjson::Value>("global-prelearning-json", matjson::Value());
        const auto suffix = std::to_string(std::clamp(context,0,3)) + "_" + std::to_string(std::clamp(mode,0,7));
        const auto triggerKey = std::string("trigger_") + suffix;
        const auto holdKey = std::string("hold_") + suffix;
        const auto countKey = std::string("samples_") + suffix;
        int count = static_cast<int>(global[countKey].asInt().unwrapOr(0));
        const float oldTrigger = static_cast<float>(global[triggerKey].asDouble().unwrapOr(m_fields->contextTriggerDistances[context][mode]));
        const float oldHold = static_cast<float>(global[holdKey].asDouble().unwrapOr(m_fields->contextHoldAdjustments[context][mode]));
        const float alpha = count < 32 ? 1.f / static_cast<float>(count + 1) : 0.03f;
        global[triggerKey] = oldTrigger + alpha * (m_fields->contextTriggerDistances[context][mode] - oldTrigger);
        global[holdKey] = oldHold + alpha * (m_fields->contextHoldAdjustments[context][mode] - oldHold);
        global[countKey] = count + 1;
        Mod::get()->setSavedValue<matjson::Value>("global-prelearning-json", global);
    }

    void updateGlobalOrbPreLearning(int mode) {
        auto global = Mod::get()->getSavedValue<matjson::Value>("global-prelearning-json", matjson::Value());
        mode = std::clamp(mode,0,7);
        const auto suffix = std::to_string(mode);
        const auto rangeKey = std::string("orb_") + suffix;
        const auto holdKey = std::string("orb_hold_") + suffix;
        const auto countKey = std::string("orb_samples_") + suffix;
        int count = static_cast<int>(global[countKey].asInt().unwrapOr(0));
        const float oldRange = static_cast<float>(global[rangeKey].asDouble().unwrapOr(m_fields->orbRanges[mode]));
        const float oldHold = static_cast<float>(global[holdKey].asDouble().unwrapOr(m_fields->holdAdjustments[mode]));
        const float alpha = count < 32 ? 1.f / static_cast<float>(count + 1) : 0.03f;
        global[rangeKey] = oldRange + alpha * (m_fields->orbRanges[mode] - oldRange);
        global[holdKey] = oldHold + alpha * (m_fields->holdAdjustments[mode] - oldHold);
        global[countKey] = count + 1;
        Mod::get()->setSavedValue<matjson::Value>("global-prelearning-json", global);
    }

    void loadLearning() {
        auto& f = m_fields;
        if (f->initialized) return;
        f->levelID = m_level ? m_level->m_levelID : 0;
        applyPreLearning();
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
            for (int i=0;i<8;++i) f->orbRanges[i]=static_cast<float>(data[std::string("orb_")+std::to_string(i)].asDouble().unwrapOr(19.0));
            for (int i=0;i<8;++i) f->holdAdjustments[i]=static_cast<float>(data[std::string("hold_")+std::to_string(i)].asDouble().unwrapOr(0.0));
            for (int i=0;i<8;++i) f->orbFailureStreak[i]=static_cast<int>(data[std::string("orb_fail_")+std::to_string(i)].asInt().unwrapOr(0));
            for (int i=0;i<8;++i) f->portalModeTransitions[i]=static_cast<int>(data[std::string("portal_mode_")+std::to_string(i)].asInt().unwrapOr(0));
            for (int c=0;c<4;++c) for (int i=0;i<8;++i) {
                const auto suffix = std::to_string(c) + "_" + std::to_string(i);
                f->contextTriggerDistances[c][i] = static_cast<float>(data[std::string("ctx_trigger_")+suffix].asDouble().unwrapOr(f->triggerDistances[i]));
                f->contextHoldAdjustments[c][i] = static_cast<float>(data[std::string("ctx_hold_")+suffix].asDouble().unwrapOr(f->holdAdjustments[i]));
            }
        }
        // Migrate older saves: initialize each context from the prior per-mode values.
        for (int c=0;c<4;++c) for (int i=0;i<8;++i) {
            if (f->contextTriggerDistances[c][i] <= 0.f)
                f->contextTriggerDistances[c][i] = f->triggerDistances[i];
            if (f->contextHoldAdjustments[c][i] == 0.f)
                f->contextHoldAdjustments[c][i] = f->holdAdjustments[i];
        }
        for (int i=0;i<8;++i) {
            f->triggerDistances[i]=std::clamp(f->triggerDistances[i],30.f,100.f);
            f->orbRanges[i]=std::clamp(f->orbRanges[i],12.f,34.f);
            f->holdAdjustments[i]=std::clamp(f->holdAdjustments[i],-0.04f,0.30f);
        }
        for (int c=0;c<4;++c) for (int i=0;i<8;++i) {
            f->contextTriggerDistances[c][i] = std::clamp(f->contextTriggerDistances[c][i], 30.f, 120.f);
            f->contextHoldAdjustments[c][i] = std::clamp(f->contextHoldAdjustments[c][i], -0.04f, 0.30f);
        }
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
        data["preLearningVersion"] = 1;
        for (int i=0;i<8;++i) data[modeLearningKey(i)]=f->triggerDistances[i];
        data["successfulJumps"] = f->successfulJumps;
        data["failedJumps"] = f->failedJumps;
        for (int i=0;i<8;++i) data[std::string("failure_")+std::to_string(i)]=f->failureStreak[i];
        for (int i=0;i<8;++i) data[std::string("orb_")+std::to_string(i)]=f->orbRanges[i];
        for (int i=0;i<8;++i) data[std::string("hold_")+std::to_string(i)]=f->holdAdjustments[i];
        for (int i=0;i<8;++i) data[std::string("orb_fail_")+std::to_string(i)]=f->orbFailureStreak[i];
        for (int i=0;i<8;++i) data[std::string("portal_mode_")+std::to_string(i)]=f->portalModeTransitions[i];
        for (int c=0;c<4;++c) for (int i=0;i<8;++i) {
            const auto suffix = std::to_string(c) + "_" + std::to_string(i);
            data[std::string("ctx_trigger_")+suffix] = f->contextTriggerDistances[c][i];
            data[std::string("ctx_hold_")+suffix] = f->contextHoldAdjustments[c][i];
        }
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
            // Longer holds give the controller room to make sustained inputs.
            case GDControlMode::Ship: return 0.380f;
            case GDControlMode::Ball: return 0.220f;
            case GDControlMode::UFO: return 0.240f;
            case GDControlMode::Wave: return 0.180f;
            case GDControlMode::Robot: return 0.480f;
            case GDControlMode::Spider: return 0.180f;
            case GDControlMode::Swing: return 0.340f;
            default: return 0.320f;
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
                        float& cooldown, float dt, int mode) {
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
            const float learnedRange = m_fields->orbRanges[std::clamp(mode, 0, 7)];
            if (std::abs(dx) <= learnedRange && std::abs(dy) <= 24.f) {
                player->pushButton(PlayerButton::Jump);
                held = true;
                release = std::clamp(0.090f + m_fields->holdAdjustments[std::clamp(mode, 0, 7)], 0.03f, 0.35f);
                cooldown = 0.16f;
                m_fields->pendingOrb = true;
                m_fields->pendingOrbX = obj->getPositionX();
                m_fields->pendingOrbMode = std::clamp(mode, 0, 7);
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
        const int currentModeIndex = modeIndex(f->controlMode);
        if (currentModeIndex != f->lastObservedMode) {
            ++f->portalModeTransitions[currentModeIndex];
            f->lastObservedMode = currentModeIndex;
            saveLearning();
        }
        f->lastPlayerSpeed = playerSpeed;

        updateOrbInput(m_player1, f->orbHeld1, f->orbRelease1, f->orbCooldown1, dt, modeIndex(f->controlMode));
        if (dualNow && m_player2) {
            updateOrbInput(m_player2, f->orbHeld2, f->orbRelease2, f->orbCooldown2, dt, modeIndex(f->controlMode2));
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

        if (f->pendingOrb && x > f->pendingOrbX + 30.f) {
            const int orbMode = f->pendingOrbMode;
            f->pendingOrb = false;
            f->orbFailureStreak[orbMode] = 0;
            f->orbRanges[orbMode] = std::clamp(f->orbRanges[orbMode] - 0.5f, 12.f, 34.f);
            f->holdAdjustments[orbMode] = std::clamp(f->holdAdjustments[orbMode] - 0.002f, -0.04f, 0.25f);
            updateGlobalOrbPreLearning(orbMode);
            saveLearning();
        }

        if (f->pendingSpike && x > f->pendingSpikeX + 30.f) {
            f->pendingSpike = false;
            ++f->successfulJumps;
            const int learnedMode = f->pendingModeIndex;
            const int context = learningContext();
            auto& learnedDistance = f->contextTriggerDistances[context][learnedMode];
            learnedDistance = std::clamp(learnedDistance - 1.25f, 30.f, 120.f);
            f->contextHoldAdjustments[context][learnedMode] = std::clamp(f->contextHoldAdjustments[context][learnedMode] - 0.005f, -0.04f, 0.30f);
            f->failureStreak[learnedMode]=0;
            updateGlobalPreLearning(context, learnedMode);
            saveLearning();
        }

        if (f->pendingSpike || f->cooldown > 0.f) return;

        float nearest = 100000.f;
        float nextNearest = 100000.f;
        const float playerY = m_player1->getPositionY();
        for (auto* obj : CCArrayExt<GameObject>(m_objects)) {
            if (!obj || obj->m_isDisabled || !isHazardObject(obj->m_objectID)) continue;
            const float dx = obj->getPositionX() - x;
            const float dy = std::abs(obj->getPositionY() - playerY);
            const float verticalWindow = m_isPlatformer ? 110.f : 42.f;
            if (dx > 0.f && dy < verticalWindow) {
                if (dx < nearest) {
                    nextNearest = nearest;
                    nearest = dx;
                } else if (dx > nearest + 30.f && dx < nextNearest) {
                    nextNearest = dx;
                }
            }
        }

        // Use a speed-aware lookahead and accept the whole approach window.
        // The old narrow 18-unit band could be skipped entirely on fast frames,
        // leaving the player to pass a spike without ever issuing a jump.
        const float frameLead = f->estimatedSpeed * std::max(dt, 0.f) * 1.5f;
        const int activeContext = learningContext();
        auto& learnedDistance = f->contextTriggerDistances[activeContext][modeIndex(f->controlMode)];
        const float triggerThreshold=learnedDistance+frameLead;
        if (nearest > 0.f && nearest <= triggerThreshold) {
            m_player1->pushButton(PlayerButton::Jump);
            if (dualNow && m_player2) m_player2->pushButton(PlayerButton::Jump);
            f->jumpHeld = true;
            const float normalHold = std::clamp(
                baseHoldForMode(f->controlMode) + f->estimatedSpeed * 0.00018f +
                    f->contextHoldAdjustments[activeContext][modeIndex(f->controlMode)],
                0.05f, 0.75f
            );
            f->jumpHoldDuration = normalHold;
            // Sustained-control modes can keep the input down across a long clear
            // gap, but only when a later detected hazard gives us a release target.
            const bool sustainedMode = f->controlMode == GDControlMode::Ship ||
                f->controlMode == GDControlMode::Wave ||
                f->controlMode == GDControlMode::Swing;
            if (sustainedMode && nextNearest < 100000.f && f->estimatedSpeed > 1.f) {
                const float releaseLead = std::max(35.f, f->estimatedSpeed * 0.18f);
                const float clearGap = std::max(0.f, nextNearest - nearest - releaseLead);
                const float adaptiveHold = clearGap / f->estimatedSpeed;
                f->jumpHoldDuration = std::clamp(
                    std::max(normalHold, adaptiveHold), normalHold, 12.0f
                );
            }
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
                const int context = learningContext();
                auto& learnedDistance = f->contextTriggerDistances[context][learnedMode];
                auto& holdAdjustment = f->contextHoldAdjustments[context][learnedMode];
                auto& streak = f->failureStreak[learnedMode];
                streak = std::min(streak + 1, 8);
                // Repeated misses move the next attempt noticeably earlier.
                // Use the collision object's X rather than the player's reset position.
                if (impactX <= f->pendingSpikeX + 20.f) {
                    const float correction = std::min(10.f, 3.f + streak * 1.5f);
                    learnedDistance = std::clamp(learnedDistance + correction, 30.f, 120.f);
                    holdAdjustment = std::clamp(holdAdjustment + 0.015f, -0.04f, 0.30f);
                } else {
                    learnedDistance = std::clamp(learnedDistance - 1.f, 30.f, 120.f);
                    holdAdjustment = std::clamp(holdAdjustment - 0.004f, -0.04f, 0.30f);
                }
                updateGlobalPreLearning(context, learnedMode);
                saveLearning();
            }
        }
        if (f->pendingOrb && player && (player == m_player1 || (m_gameState.m_isDualMode && player == m_player2))) {
            const bool orbRelated = !object || isHazardObject(object->m_objectID);
            f->pendingOrb = false;
            if (orbRelated) {
                const int orbMode = f->pendingOrbMode;
                auto& streak = f->orbFailureStreak[orbMode];
                streak = std::min(streak + 1, 8);
                f->orbRanges[orbMode] = std::clamp(f->orbRanges[orbMode] + std::min(4.f, 1.5f + streak * 0.5f), 12.f, 34.f);
                f->holdAdjustments[orbMode] = std::clamp(f->holdAdjustments[orbMode] + 0.003f, -0.04f, 0.25f);
                updateGlobalOrbPreLearning(orbMode);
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

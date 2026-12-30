// part: move_triggers.inc - Move / rotate / toggle triggers the forecast follows (scripted movers), and checks that the prediction matched.
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
    struct LevelTrigger {
        EffectGameObject* trigger;
        double x;
        TriggerKind kind;
        bool touch = false;  // v3.0 test 31: a touch trigger (goes off when the player touches it)
        CCRect rect {};
    };
    std::vector<LevelTrigger> levelTriggers;  // the level's position-activated triggers we predict, by x
    GJBaseGameLayer* levelTriggersLayer = nullptr;
    unsigned levelTriggersCount = 0;
    // move / rotate triggers the real game fired (any kind, spawn / touch too) and the step
    // they fired, so ones still in progress at your click follow their real eased path
    std::unordered_map<EffectGameObject*, int> firedMoves;

    struct ScriptedMove {
        TriggerKind kind = TriggerKind::Move;
        double x = 0.0;
        int fireStep = -1;  // prediction step the ghost reached the trigger (-1 = not yet)
        double dx = 0.0, dy = 0.0;  // move
        double angle = 0.0;         // rotate: degrees, clockwise
        bool hasCenter = false;
        double cx = 0.0, cy = 0.0;
        bool lockRot = false;
        double steps = 0.0;  // how many physics steps it lasts
        int easing = 0;
        double rate = 0.0;
        double from = 0.0;  // how far along it already was when the prediction started
        CCArray* group = nullptr;  // toggle: the group it switches off (or on)
        bool on = false;           // toggle: switches it on
        bool armed = false;        // v2.85: fired (fireStep is when it acts, maybe after a spawn delay)
        bool touch = false;        // v3.0 test 31: goes off when the ghost touches `rect`, not at x
        CCRect rect {};
        int delay = 0;             // v2.85: steps from the ghost reaching x to it acting (spawn delays)
        bool toggled = false;
    };
    struct ScriptedObject {
        GameObject* object;
        double x, y;     // m_positionX / Y before the prediction
        CCPoint node;    // and the node position, put back as it was
        float rotX, rotY;
        bool mover;      // also moved by placeMovers, which sets its base position every step
        bool placed = false;
        bool rotated = false;
        std::vector<int> moves;
        double lastX = 0.0, lastY = 0.0, lastSpin = 0.0;  // v2.84.5: where it was put last step
    };
    std::vector<ScriptedMove> scriptedMoves;
    std::vector<ScriptedObject> scriptedObjects;
    void forgetTriggerChecks();
    constexpr int SCRIPTED_TRIGGER_LIMIT = 48;
    // v3.0 test 31: autoplay's route looks up to 10 s ahead: room for many more
    int scriptedTriggerLimit() {
        return buf.offscreenFill ? 400 : SCRIPTED_TRIGGER_LIMIT;
    }
    // v2.85: groups the real game spawns after a delay, and the tick that happens
    struct PendingSpawn {
        int group;
        int at;
    };
    std::vector<PendingSpawn> pendingSpawns;
    constexpr int SCRIPTED_OBJECT_LIMIT = 160;
    size_t scriptedObjectLimit() {
        return buf.offscreenFill ? 1500 : SCRIPTED_OBJECT_LIMIT;
    }
    // v2.84.4: what collectScripted found, reused by every run of the same click (it used to
    // scan the trigger groups again for every run: on ORBIT that slowed each run so much that
    // orb searches stopped after 0-2 timings)
    struct ScriptedCache {
        GJBaseGameLayer* layer = nullptr;
        int tick = -1;
        double px = 0.0, reach = 0.0;
        std::vector<ScriptedMove> moves;
        std::vector<ScriptedObject> objects;
    } scriptedCache;

    void clearRunningSaves();
    void forgetTracks();
    int seenState(GameObject* o, double gx);  // v4.29 (tracks.inc)
    void tracksNewAttempt();
    void forgetMoveTriggers() {
        scriptedCache = {};
        pendingSpawns.clear();
        forgetTriggerChecks();  // v2.84: a new level starts the self-check over
        firedMoves.clear();
        levelTriggers.clear();
        clearRunningSaves();  // v4.22
        forgetTracks();  // v4.27
        levelTriggersLayer = nullptr;
        levelTriggersCount = 0;
    }

    // the game's easing curves (cocos2d's), by GD's easing number
    double easeMove(int type, double rate, double t) {
        constexpr double PI = 3.141592653589793;
        t = std::clamp(t, 0.0, 1.0);
        if (t <= 0.0 || t >= 1.0) {
            return t;
        }
        rate = rate > 0.0 ? rate : 2.0;
        auto bounce = [](double u) {
            if (u < 1.0 / 2.75) {
                return 7.5625 * u * u;
            }
            if (u < 2.0 / 2.75) {
                u -= 1.5 / 2.75;
                return 7.5625 * u * u + 0.75;
            }
            if (u < 2.5 / 2.75) {
                u -= 2.25 / 2.75;
                return 7.5625 * u * u + 0.9375;
            }
            u -= 2.625 / 2.75;
            return 7.5625 * u * u + 0.984375;
        };
        double period = rate > 0.0 && rate < 2.0 ? rate : 0.3;
        double s = period / 4.0;
        constexpr double BACK = 1.70158;
        switch (type) {
            case 1: {  // ease in out
                double u = t * 2.0;
                return u < 1.0 ? 0.5 * std::pow(u, rate) : 1.0 - 0.5 * std::pow(2.0 - u, rate);
            }
            case 2: return std::pow(t, rate);
            case 3: return std::pow(t, 1.0 / rate);
            case 4: {  // elastic in out
                double u = t * 2.0 - 1.0;
                return u < 0.0 ? -0.5 * std::pow(2.0, 10.0 * u) * std::sin((u - s) * 2.0 * PI / period)
                               : std::pow(2.0, -10.0 * u) * std::sin((u - s) * 2.0 * PI / period) * 0.5 + 1.0;
            }
            case 5: {
                double u = t - 1.0;
                return -std::pow(2.0, 10.0 * u) * std::sin((u - s) * 2.0 * PI / period);
            }
            case 6: return std::pow(2.0, -10.0 * t) * std::sin((t - s) * 2.0 * PI / period) + 1.0;
            case 7: return t < 0.5 ? (1.0 - bounce(1.0 - t * 2.0)) * 0.5 : bounce(t * 2.0 - 1.0) * 0.5 + 0.5;
            case 8: return 1.0 - bounce(1.0 - t);
            case 9: return bounce(t);
            case 10: {
                double u = t * 2.0;
                return u < 1.0 ? 0.5 * std::pow(2.0, 10.0 * (u - 1.0)) : 0.5 * (2.0 - std::pow(2.0, -10.0 * (u - 1.0)));
            }
            case 11: return std::pow(2.0, 10.0 * (t - 1.0));
            case 12: return 1.0 - std::pow(2.0, -10.0 * t);
            case 13: return -0.5 * (std::cos(PI * t) - 1.0);
            case 14: return 1.0 - std::cos(t * PI / 2.0);
            case 15: return std::sin(t * PI / 2.0);
            case 16: {
                double o = BACK * 1.525;
                double u = t * 2.0;
                if (u < 1.0) {
                    return u * u * ((o + 1.0) * u - o) / 2.0;
                }
                u -= 2.0;
                return u * u * ((o + 1.0) * u + o) / 2.0 + 1.0;
            }
            case 17: return t * t * ((BACK + 1.0) * t - BACK);
            case 18: {
                double u = t - 1.0;
                return u * u * ((BACK + 1.0) * u + BACK) + 1.0;
            }
            default: return t;
        }
    }

    bool plainTrigger(EffectGameObject* t, bool rotate) {
        if (t->m_targetGroupID <= 0 || t->m_isDynamicMode) {
            return false;
        }
        if (rotate) {
            return t->m_rotationTargetID <= 0 && !t->m_useMoveTarget && !t->m_isDirectionFollowSnap360 &&  // (aim / follow)
                (t->m_rotationDegrees != 0.f || t->m_times360 != 0);
        }
        if (t->m_lockToPlayerX || t->m_lockToPlayerY || t->m_lockToCameraX || t->m_lockToCameraY) {
            return false;
        }
        if (t->m_useMoveTarget) {
            return t->m_targetModCenterID > 0;  // v3.0 test 31: target mode (to another group's spot)
        }
        return t->m_moveOffset.x != 0.f || t->m_moveOffset.y != 0.f;
    }

    // v2.85: a spawn trigger the prediction can follow: no random delay, no remapped groups, not ordered
    bool plainSpawn(EffectGameObject* t) {
        auto* s = static_cast<SpawnTriggerGameObject*>(t);
        return t->m_targetGroupID > 0 && s->m_delayRange <= 0.f && s->m_remapObjects.empty() && !t->m_spawnOrdered;
    }

    int spawnSteps(EffectGameObject* t, float tickLength) {
        return static_cast<int>(std::lround(std::max(0.f, static_cast<SpawnTriggerGameObject*>(t)->m_spawnDelay) * 60.0 / tickLength));
    }

    // the level's move / rotate / toggle / spawn triggers, found once per level (and again if
    // objects were added)
    void scanMoveTriggers(GJBaseGameLayer* layer) {
        unsigned count = layer->m_objects ? layer->m_objects->count() : 0;
        if (layer == levelTriggersLayer && count == levelTriggersCount) {
            return;
        }
        // v4.22: objects added since the last look (a checkpoint you placed) are at the end: only those
        // are looked at. Every change used to go through the whole level again (221,205 objects in
        // Kyouki), in the middle of play.
        unsigned from = 0;
        if (layer == levelTriggersLayer) {
            from = std::min(levelTriggersCount, count);
        }
        else {
            levelTriggers.clear();
        }
        levelTriggersLayer = layer;
        levelTriggersCount = count;
        if (!layer->m_objects) {
            return;
        }
        size_t known = levelTriggers.size();
        for (unsigned i = from; i < count; ++i) {
            auto* object = static_cast<GameObject*>(layer->m_objects->objectAtIndex(i));
            if (!object) {
                continue;
            }
            int id = object->m_objectID;
            if (id != 901 && id != 1346 && id != 1049 && id != 1268) {
                continue;
            }
            auto* t = static_cast<EffectGameObject*>(object);
            if (t->m_isSpawnTriggered) {
                continue;
            }
            bool touch = t->m_isTouchTriggered;
            CCRect rect = touch ? t->getObjectRect() : CCRect {};
            if (id == 1049) {
                if (t->m_targetGroupID > 0) {
                    levelTriggers.push_back({ t, t->m_positionX, TriggerKind::Toggle, touch, rect });  // v2.85: on too
                }
                continue;
            }
            if (id == 1268) {
                if (plainSpawn(t)) {
                    levelTriggers.push_back({ t, t->m_positionX, TriggerKind::Spawn, touch, rect });
                }
                continue;
            }
            bool rotate = id == 1346;
            if (plainTrigger(t, rotate)) {
                levelTriggers.push_back({ t, t->m_positionX, rotate ? TriggerKind::Rotate : TriggerKind::Move, touch, rect });
            }
        }
        if (levelTriggers.size() == known) {
            return;
        }
        std::sort(levelTriggers.begin(), levelTriggers.end(), [](auto const& a, auto const& b) { return a.x < b.x; });
    }

    // a move / rotate trigger's motion: offset or angle (and center), duration, easing
    // a group's group parent (set in the editor), or nullptr
    GameObject* groupParentOf(GJBaseGameLayer* layer, int group) {
        if (group <= 0 || !layer->m_parentGroupsDict) {
            return nullptr;
        }
        return typeinfo_cast<GameObject*>(layer->m_parentGroupsDict->objectForKey(group));
    }

    void fillMove(GJBaseGameLayer* layer, EffectGameObject* t, TriggerKind kind, float tickLength, ScriptedMove& m) {
        m.kind = kind;
        m.steps = t->m_duration * 60.0 / tickLength;
        m.easing = static_cast<int>(t->m_easingType);
        m.rate = t->m_easingRate;
        if (kind == TriggerKind::Move) {
            m.dx = t->m_moveOffset.x;
            m.dy = t->m_moveOffset.y;
            if (t->m_useMoveTarget) {
                // v3.0 test 31: target mode: the group goes to where the target group is (its group
                // parent, or its first object), measured from the center group (or the group itself)
                auto spot = [&](int group) -> GameObject* {
                    // v4.30: (several objects and no parent: the game picks one at random)
                    return group > 0 ? layer->tryGetMainObject(group) : nullptr;
                };
                auto* target = spot(t->m_targetModCenterID);
                auto* from = spot(t->m_centerGroupID > 0 ? t->m_centerGroupID : t->m_targetGroupID);
                m.dx = m.dy = 0.0;
                if (target && from) {
                    if (t->m_moveTargetMode != MoveTargetType::YOnly) {
                        m.dx = target->m_positionX - from->m_positionX;
                    }
                    if (t->m_moveTargetMode != MoveTargetType::XOnly) {
                        m.dy = target->m_positionY - from->m_positionY;
                    }
                }
            }
            return;
        }
        m.angle = t->m_rotationDegrees + 360.0 * t->m_times360;
        m.lockRot = t->m_lockObjectRotation;
        // v2.84.5: the pivot is the center group's group parent (or its first object); with no
        // center group, the target group's group parent, and only without one does each object
        // turn in place (ORBIT's saws orbit their group parent: they were predicted spinning in place)
        GameObject* pivot = nullptr;
        if (t->m_centerGroupID > 0) {
            // v4.30: the game's own rule: the group's parent, or its only object. With several objects and no
            // parent there's no center and everything turns in place. The first object was taken then: the
            // forecast swung Kyouki's spinning saws around something far away (14 units a tick at 89.6%, 32 at
            // 19%), so it hit them where they weren't and flew through them where they were.
            pivot = layer->tryGetMainObject(t->m_centerGroupID);
        }
        else {
            pivot = groupParentOf(layer, t->m_targetGroupID);
        }
        if (pivot) {
            m.hasCenter = true;
            m.cx = pivot->m_positionX;
            m.cy = pivot->m_positionY;
        }
    }

    // fraction f of move m applied to a position (and an object's own turn)
    void applyMove(ScriptedMove const& m, double f, double& x, double& y, double& spin) {
        if (m.kind == TriggerKind::Move) {
            x += m.dx * f;
            y += m.dy * f;
            return;
        }
        if (m.kind != TriggerKind::Rotate) {
            return;
        }
        double a = m.angle * f;
        if (m.hasCenter) {
            // clockwise around the center (y up)
            double th = -a * 3.141592653589793 / 180.0;
            double rx = x - m.cx, ry = y - m.cy;
            x = m.cx + rx * std::cos(th) - ry * std::sin(th);
            y = m.cy + rx * std::sin(th) + ry * std::cos(th);
        }
        if (!m.lockRot) {
            spin += a;
        }
    }

    // v2.84 trigger self-check: when a real move / rotate trigger fires, one of its objects
    // near you is watched for up to half a second, and where it really ends up is compared with
    // where the prediction would have put it. If this level's triggers keep coming out wrong,
    // trigger prediction turns itself off for the level.
    // v2.84.2: the prediction for the watched object is the combined motion of EVERY move /
    // rotate trigger that acted on any of its groups in that time (ORBIT moves almost every
    // block with several triggers at once, so v2.84.1 skipped every check). Only when a trigger
    // the prediction can't model acted on it (follow, keyframes, target / lock moves...) is
    // the check left out.
    struct TriggerCheck {
        GameObject* object;
        int fired;
        int at;
        double x, y, rot;
    };
    std::vector<TriggerCheck> triggerChecks;
    int checksGood = 0, checksBad = 0, checksUnclear = 0;
    bool triggersDistrusted = false;

    // v4.4: objects a running move / rotate trigger moves (the forecast follows those exactly), per tick
    std::unordered_set<GameObject*> knownMoved;
    int knownMovedTick = -1;
    bool movedByKnownTrigger(GameObject* object) {
        if (knownMovedTick != tickCount) {
            knownMovedTick = tickCount;
            knownMoved.clear();
            auto* layer = GameManager::get()->m_playLayer;
            float tickLength = buf.tickLength > 0.001f && buf.tickLength < 2.f ? buf.tickLength : TICK;
            if (layer && buf.predictTriggers && !triggersDistrusted) {
                for (auto const& [t, at] : firedMoves) {
                    int elapsed = tickCount - at;
                    bool rotate = t->m_objectID == 1346;
                    if (elapsed < 0 || elapsed * tickLength > t->m_duration * 60.f + 1.f || !plainTrigger(t, rotate)) {
                        continue;
                    }
                    if (auto* group = layer->getGroup(t->m_targetGroupID)) {
                        for (auto* o : CCArrayExt<GameObject*>(group)) {
                            if (knownMoved.size() > 4000) {
                                break;
                            }
                            knownMoved.insert(o);
                        }
                    }
                }
            }
        }
        return knownMoved.contains(object);
    }

    int attemptStartTick = 0;  // v2.84.3
    // every trigger with a target group the real game fired lately, and when
    struct TriggerFire {
        EffectGameObject* trigger;
        int tick;
        ScriptedMove move;  // v2.84.5: filled when it fired (the pivot where it was then)
    };
    std::vector<TriggerFire> triggerFires;

    void noteTriggerFire(GJBaseGameLayer* layer, EffectGameObject* t) {
        if (t->m_targetGroupID <= 0) {
            return;
        }
        if (triggerFires.size() > 1024) {
            triggerFires.erase(triggerFires.begin(), triggerFires.begin() + 512);
        }
        ScriptedMove m;
        int id = t->m_objectID;
        if (layer && (id == 901 || id == 1346)) {
            float tickLength = buf.tickLength > 0.001f && buf.tickLength < 2.f ? buf.tickLength : TICK;
            fillMove(layer, t, id == 1346 ? TriggerKind::Rotate : TriggerKind::Move, tickLength, m);
        }
        triggerFires.push_back({ t, tickCount, m });
    }

    // triggers that move objects in ways the prediction doesn't model
    bool unmodeledMover(int id) {
        switch (id) {
            case 1347:  // follow
            case 1814:  // follow player Y
            case 2067:  // scale
            case 3016:  // advanced follow
            case 3033:  // keyframe animation
            case 3006: case 3007: case 3008: case 3009: case 3010:  // area move / rotate / scale / fade / tint
                return true;
            default:
                return false;
        }
    }

    bool inGroups(GameObject* object, int group) {
        auto* groups = object->m_groups;
        int count = std::clamp<int>(object->m_groupCount, 0, 10);
        if (!groups || group <= 0) {
            return false;
        }
        for (int i = 0; i < count; ++i) {
            if ((*groups)[i] == group) {
                return true;
            }
        }
        return false;
    }

    // v4.22: what's running in the level, by attempt and by checkpoint (see PlayLayer::createCheckpoint)
    void forgetRunning() {
        tracksNewAttempt();  // v4.27
        firedMoves.clear();
        triggerFires.clear();
        pendingSpawns.clear();
        triggerChecks.clear();
        scriptedCache = {};
        knownMoved.clear();
        knownMovedTick = -1;
        // objects jump back to where the checkpoint has them: that isn't a speed. Every watched object
        // used to count as moving at hundreds of units a tick right after a respawn.
        watched.clear();
        movingNow.clear();
        movers.clear();
        ++moversBuildId;
        moversBuilt = -1;
    }

    struct RunningSave {
        std::vector<std::pair<EffectGameObject*, int>> moves;  // and how long ago each started
        std::vector<TriggerFire> fires;                        // tick: counted from the checkpoint (<= 0)
        std::vector<PendingSpawn> spawns;                      // at: ticks after the checkpoint
        std::unordered_set<GameObject*> orbs[2];
    };
    std::unordered_map<void*, RunningSave> runningSaves;

    void clearRunningSaves() {
        runningSaves.clear();
    }

    void saveRunning(void* checkpoint) {
        float tickLength = buf.tickLength > 0.001f && buf.tickLength < 2.f ? buf.tickLength : TICK;
        if (runningSaves.size() > 400) {
            runningSaves.clear();  // (those checkpoints then start with nothing known, as at a restart)
        }
        auto& save = runningSaves[checkpoint];
        save = {};
        for (auto const& [t, at] : firedMoves) {
            int ago = tickCount - at;
            if (ago >= 0 && ago * tickLength <= t->m_duration * 60.f + 1.f) {
                save.moves.push_back({ t, ago });
            }
        }
        for (auto const& f : triggerFires) {
            int ago = tickCount - f.tick;
            if (ago >= 0 && (unmodeledMover(f.trigger->m_objectID) ? ago <= st(240) : ago <= f.move.steps + 1.0)) {
                save.fires.push_back(f);
                save.fires.back().tick = -ago;
            }
        }
        for (auto const& p : pendingSpawns) {
            if (p.at >= tickCount) {
                save.spawns.push_back({ p.group, p.at - tickCount });
            }
        }
        save.orbs[0] = buf.realOrbs[0];
        save.orbs[1] = buf.realOrbs[1];
    }

    void restoreRunning(void* checkpoint) {
        auto it = runningSaves.find(checkpoint);
        forgetRunning();
        if (it == runningSaves.end()) {
            return;
        }
        auto const& save = it->second;
        for (auto const& [t, ago] : save.moves) {
            firedMoves[t] = tickCount - ago;
        }
        for (auto f : save.fires) {
            f.tick += tickCount;
            triggerFires.push_back(f);
        }
        for (auto const& p : save.spawns) {
            pendingSpawns.push_back({ p.group, p.at + tickCount });
        }
        buf.realOrbs[0] = save.orbs[0];
        buf.realOrbs[1] = save.orbs[1];
    }

    void startTriggerCheck(GJBaseGameLayer* layer, EffectGameObject* t) {
        // v2.84.3: checks keep running while trigger prediction is off, so it can come back on;
        // triggers in the first quarter second of an attempt (level setup) aren't checked
        if (!buf.predictTriggers || triggerChecks.size() >= 16 || !layer || !layer->m_player1 || tickCount - attemptStartTick < st(60)) {
            return;
        }
        bool rotate = t->m_objectID == 1346;
        if (!plainTrigger(t, rotate) || t->m_duration * 60.f < TICK) {
            return;
        }
        auto* group = layer->getGroup(t->m_targetGroupID);
        if (!group) {
            return;
        }
        float tickLength = buf.tickLength > 0.001f && buf.tickLength < 2.f ? buf.tickLength : TICK;
        double px = layer->m_player1->getPositionX();
        // v4.22: a trigger moving a group of thousands of objects had all of them looked through the
        // moment it fired, in the middle of play, when none was near you
        int looked = 0;
        for (auto* object : CCArrayExt<GameObject*>(group)) {
            if (++looked > 300) {
                return;
            }
            if (!object || object == t || object->m_isDecoration || object->m_objectType == GameObjectType::Decoration ||
                object->m_positionX < px - 150.0 || object->m_positionX > px + 700.0) {
                continue;
            }
            for (auto const& c : triggerChecks) {
                if (c.object == object) {
                    return;  // already watched
                }
            }
            int span = std::min(static_cast<int>(std::lround(t->m_duration * 60.0 / tickLength)), st(120));
            triggerChecks.push_back({ object, tickCount, tickCount + std::max(span, 1), object->m_positionX, object->m_positionY,
                static_cast<double>(object->getRotationX()) });
            return;
        }
    }

    void forgetTriggerChecks() {
        triggerChecks.clear();
        triggerFires.clear();
        checksGood = checksBad = checksUnclear = 0;
        triggersDistrusted = false;
    }

    // where the prediction says the object is now: every modeled trigger on its groups, each
    // from when the check started (or it fired) to now. nullptr = predicted, else why not.
    char const* predictCheck(GJBaseGameLayer* layer, TriggerCheck const& c, double& x, double& y, double& spin, int& used,
        std::string* detail = nullptr) {
        float tickLength = buf.tickLength > 0.001f && buf.tickLength < 2.f ? buf.tickLength : TICK;
        x = c.x;
        y = c.y;
        spin = 0.0;
        used = 0;
        for (auto const& f : triggerFires) {
            if (f.tick > c.at || !inGroups(c.object, f.trigger->m_targetGroupID)) {
                continue;
            }
            int id = f.trigger->m_objectID;
            if (unmodeledMover(id)) {
                if (f.tick >= c.fired - st(240)) {
                    return "a follow / keyframe / area trigger moves it";
                }
                continue;
            }
            if (id != 901 && id != 1346) {
                continue;
            }
            ScriptedMove m = f.move;
            bool rotate = id == 1346;
            int start = std::max(c.fired, f.tick);
            if (m.steps >= 0.5 && f.tick + m.steps <= c.fired) {
                continue;  // finished before the check started
            }
            if (!plainTrigger(f.trigger, rotate)) {
                return "a target / lock-to-player move moves it";
            }
            double done = m.steps < 0.5 ? 1.0 : easeMove(m.easing, m.rate, (c.at - f.tick) / m.steps);
            double before = m.steps < 0.5 ? (f.tick < c.fired ? 1.0 : 0.0) : easeMove(m.easing, m.rate, (start - f.tick) / m.steps);
            applyMove(m, done - before, x, y, spin);
            ++used;
            if (detail) {
                // v2.84.4: what each trigger was, for misses: id, offset or angle, duration, easing
                auto* t = f.trigger;
                *detail += rotate ? fmt::format(" | rotate {:g}deg{}{} {:.2f}s e{}/{:g}", m.angle, m.hasCenter ? " around center" : " in place",
                                        m.lockRot ? " locked" : "", t->m_duration, m.easing, m.rate)
                                  : fmt::format(" | move {:g},{:g}{}{} {:.2f}s e{}/{:g}", m.dx, m.dy, t->m_smallStep ? " smallstep" : "",
                                        t->m_isSilent ? " silent" : "", t->m_duration, m.easing, m.rate);
                *detail += fmt::format(" from t{}", f.tick - c.fired);
            }
        }
        return nullptr;
    }

    void runTriggerChecks(GJBaseGameLayer* layer) {
        for (auto it = triggerChecks.begin(); it != triggerChecks.end();) {
            auto const& c = *it;
            if (tickCount < c.fired) {
                it = triggerChecks.erase(it);
                continue;
            }
            if (tickCount < c.at) {
                ++it;
                continue;
            }
            double x, y, spin;
            int used;
            std::string detail;
            char const* unclear = predictCheck(layer, c, x, y, spin, used, buf.explain ? &detail : nullptr);
            double moved = std::hypot(c.object->m_positionX - c.x, c.object->m_positionY - c.y);
            double turned = std::abs(std::remainder(c.object->getRotationX() - c.rot, 360.0));
            if (!unclear && moved < 0.5 && turned < 0.5) {
                unclear = "it didn't move";  // not updated yet, or a stop trigger
            }
            if (unclear) {
                ++checksUnclear;
                if (buf.explain && checksUnclear % 10 == 1) {
                    say("trigger check: unclear ({}), {} unclear so far", unclear, checksUnclear);
                }
                it = triggerChecks.erase(it);
                continue;
            }
            double err = std::hypot(c.object->m_positionX - x, c.object->m_positionY - y);
            double tol = std::max(3.0, std::hypot(x - c.x, y - c.y) * 0.1);
            double turnErr = std::abs(std::remainder(c.object->getRotationX() - (c.rot + spin), 360.0));
            bool ok = err <= tol && turnErr <= std::max(5.0, std::abs(spin) * 0.1);
            ok ? ++checksGood : ++checksBad;
            if (buf.explain) {
                say("trigger check: {} the prediction ({} trigger{}, off by {:.1f}u {:.0f} deg | {} hit / {} missed / {} unclear)",
                    ok ? "matches" : "DOESN'T match", used, used == 1 ? "" : "s", err, turnErr, checksGood, checksBad, checksUnclear);
                if (!ok) {
                    // v2.84.4: expected vs real movement and the triggers involved
                    say("  obj {} expected moved {:.1f},{:.1f} turned {:.0f} | really moved {:.1f},{:.1f} turned {:.0f} over {}t{}",
                        c.object->m_objectID, x - c.x, y - c.y, spin, c.object->m_positionX - c.x, c.object->m_positionY - c.y,
                        std::remainder(c.object->getRotationX() - c.rot, 360.0), c.at - c.fired, detail);
                }
            }
            // v2.84.3: decided on 10+ checks, and it comes back on if hits catch up (ORBIT went
            // off at 1 hit / 5 missed from level-start triggers, then ended at 9 hit / 8 missed)
            bool wrong = checksGood + checksBad >= 10 && checksBad > 2 * checksGood;
            if (wrong != triggersDistrusted) {
                triggersDistrusted = wrong;
                if (wrong) {
                    say("trigger check: {} of {} trigger predictions were wrong on this level, trigger prediction is off here", checksBad,
                        checksBad + checksGood);
                }
                else {
                    say("trigger check: {} of {} wrong now, trigger prediction is back on", checksBad, checksBad + checksGood);
                }
            }
            it = triggerChecks.erase(it);
        }
    }

    // v4.6: which triggered objects are also movers (was a search through all movers per object)
    void linkScriptedMovers() {
        if (scriptedObjects.empty()) {
            return;
        }
        static std::unordered_map<GameObject*, size_t> at;
        static long atBuild = -1;
        if (atBuild != moversBuildId) {
            at.clear();
            for (size_t i = 0; i < movers.size(); ++i) {
                at.emplace(movers[i].object, i);
            }
            atBuild = moversBuildId;
        }
        for (auto& o : scriptedObjects) {
            auto it = at.find(o.object);
            o.mover = it != at.end();
            if (o.mover) {
                movers[it->second].always = true;
            }
        }
    }

    // the triggers this prediction can reach, and the objects they move
    void collectScripted(GJBaseGameLayer* layer, int total) {
        scriptedMoves.clear();
        scriptedObjects.clear();
        buf.triggersAhead = 0;
        if (!buf.predictTriggers || triggersDistrusted || !buf.ghost1 || !layer->m_player1 || layer->m_player1->m_isGoingLeft) {
            return;
        }
        double px = buf.ghost1->getPositionX();
        double py = buf.ghost1->getPositionY();
        double pyLo = py, pyHi = py;
        if (buf.simFrom && layer->m_player1) {
            // v3.0 test 31: a route test from further along: the triggers from YOU on (test 27-30
            // only took them from the test's start, so ones between you and it never moved anything)
            double rx = layer->m_player1->getPositionX();
            double ry = layer->m_player1->getPositionY();
            px = std::min(px, rx);
            pyLo = std::min(py, ry);
            pyHi = std::max(py, ry);
        }
        double reach = (total + 2) * std::max(static_cast<double>(std::abs(buf.tickDx)), 2.0) + 30.0;
        auto& cache = scriptedCache;
        if (cache.layer == layer && cache.tick == tickCount && reach <= cache.reach && std::abs(px - cache.px) < 3.0) {
            scriptedMoves = cache.moves;
            scriptedObjects = cache.objects;
            buf.triggersAhead = static_cast<int>(scriptedMoves.size());
            return;
        }
        scanMoveTriggers(layer);
        float tickLength = buf.tickLength > 0.001f && buf.tickLength < 2.f ? buf.tickLength : TICK;
        std::unordered_map<GameObject*, size_t> index;
        // v2.84.4: only objects whose motion can come near the ghost's path (it was every object
        // within ~800 units either side, at any height)
        double pathMinX = px - 90.0, pathMaxX = px + reach + 90.0;
        double pathMinY = pyLo - 450.0, pathMaxY = pyHi + 450.0;
        auto nearPath = [&](GameObject* object, ScriptedMove const& m) {
            double x = object->m_positionX, y = object->m_positionY;
            double x0 = x, x1 = x, y0 = y, y1 = y;
            if (m.kind == TriggerKind::Move) {
                x0 = std::min(x, x + m.dx);
                x1 = std::max(x, x + m.dx);
                y0 = std::min(y, y + m.dy);
                y1 = std::max(y, y + m.dy);
            }
            else if (m.hasCenter) {
                double r = std::hypot(x - m.cx, y - m.cy);
                x0 = m.cx - r;
                x1 = m.cx + r;
                y0 = m.cy - r;
                y1 = m.cy + r;
            }
            constexpr double SIZE = 60.0;  // the object's own size
            return x1 + SIZE >= pathMinX && x0 - SIZE <= pathMaxX && y1 + SIZE >= pathMinY && y0 - SIZE <= pathMaxY;
        };
        // adds trigger t: armed = it fires at step `when` (negative: it fired that long ago),
        // else when the ghost gets to x, `when` steps later (a spawn delay)
        auto addMove = [&](EffectGameObject* t, double x, TriggerKind kind, bool armed, int when, bool touch = false,
                           CCRect touchRect = CCRect {}) {
            int elapsed = armed && when < 0 ? -when : -1;
            if (static_cast<int>(scriptedMoves.size()) >= scriptedTriggerLimit()) {
                return;
            }
            auto* group = layer->getGroup(t->m_targetGroupID);
            if (!group || group->count() == 0) {
                return;
            }
            ScriptedMove m;
            m.kind = kind;
            m.x = x;
            m.touch = touch && !armed;
            m.rect = touchRect;
            m.armed = armed;
            m.fireStep = armed ? when : -1;
            m.delay = armed ? 0 : when;
            if (kind == TriggerKind::Toggle) {
                m.group = group;
                m.on = t->m_activateGroup;
                scriptedMoves.push_back(m);
                return;
            }
            fillMove(layer, t, kind, tickLength, m);
            if (elapsed >= 0) {
                if (m.steps < 0.5 || elapsed >= m.steps) {
                    return;  // already finished
                }
                m.from = easeMove(m.easing, m.rate, elapsed / m.steps);
            }
            int move = static_cast<int>(scriptedMoves.size());
            bool any = false;
            for (auto* object : CCArrayExt<GameObject*>(group)) {
                if (!object || object == t || object->m_isDecoration || object->m_objectType == GameObjectType::Decoration ||
                    !nearPath(object, m)) {
                    continue;
                }
                auto [found, added] = index.try_emplace(object, scriptedObjects.size());
                if (added) {
                    if (scriptedObjects.size() >= scriptedObjectLimit()) {
                        index.erase(found);
                        continue;
                    }
                    scriptedObjects.push_back({ object, object->m_positionX, object->m_positionY, object->getPosition(),
                        object->getRotationX(), object->getRotationY(), false });  // mover: linkScriptedMovers
                }
                scriptedObjects[found->second].moves.push_back(move);
                any = true;
            }
            if (any) {
                scriptedMoves.push_back(m);
            }
        };
        // moves / rotations already running (with "predict moving objects" on, those are
        // extrapolated instead)
        if (!buf.predictMovers) {
            for (auto fired = firedMoves.begin(); fired != firedMoves.end();) {
                auto* t = fired->first;
                int elapsed = tickCount - fired->second;
                if (elapsed < 0 || elapsed * tickLength > t->m_duration * 60.f + 1.f) {
                    fired = firedMoves.erase(fired);
                    continue;
                }
                bool rotate = t->m_objectID == 1346;
                if (plainTrigger(t, rotate)) {
                    addMove(t, 0.0, rotate ? TriggerKind::Rotate : TriggerKind::Move, true, -elapsed);
                }
                ++fired;
            }
        }
        // v2.85: what spawning a group sets off: its spawn-triggered move / rotate / toggle
        // triggers, and its spawn triggers in turn (with their delays, 4 deep)
        std::function<void(int, double, bool, int, int)> spawnChain = [&](int groupID, double x, bool armed, int when, int depth) {
            auto* group = layer->getGroup(groupID);
            if (!group || depth > 4) {
                return;
            }
            int seen = 0;
            for (auto* object : CCArrayExt<GameObject*>(group)) {
                if (!object || ++seen > 600) {
                    break;
                }
                int id = object->m_objectID;
                if (id != 901 && id != 1346 && id != 1049 && id != 1268) {
                    continue;
                }
                auto* c = static_cast<EffectGameObject*>(object);
                if (!c->m_isSpawnTriggered) {
                    continue;
                }
                if (id == 1268) {
                    if (plainSpawn(c)) {
                        spawnChain(c->m_targetGroupID, x, armed, when + spawnSteps(c, tickLength), depth + 1);
                    }
                }
                else if (id == 1049) {
                    if (c->m_targetGroupID > 0) {
                        addMove(c, x, TriggerKind::Toggle, armed, when);
                    }
                }
                else if (plainTrigger(c, id == 1346)) {
                    addMove(c, x, id == 1346 ? TriggerKind::Rotate : TriggerKind::Move, armed, when);
                }
            }
        };
        // groups the real game will spawn shortly (a spawn trigger with a delay already fired)
        if (!pendingSpawns.empty()) {
            std::erase_if(pendingSpawns, [](PendingSpawn const& p) { return p.at < tickCount; });
            for (auto const& p : pendingSpawns) {
                spawnChain(p.group, 0.0, true, p.at - tickCount, 0);
            }
        }
        // the ones the ghost will set off
        auto it = std::lower_bound(levelTriggers.begin(), levelTriggers.end(), px - 2.0, [](auto const& m, double x) { return m.x < x; });
        for (; it != levelTriggers.end() && it->x <= px + reach; ++it) {
            if (it->trigger->m_activated) {
                continue;
            }
            if (it->kind == TriggerKind::Spawn) {
                if (!it->touch) {
                    spawnChain(it->trigger->m_targetGroupID, it->x, false, spawnSteps(it->trigger, tickLength), 0);
                }
            }
            else {
                addMove(it->trigger, it->x, it->kind, false, 0, it->touch, it->rect);
            }
        }
        buf.triggersAhead = static_cast<int>(scriptedMoves.size());
        if (scriptedMoves.empty()) {
            scriptedObjects.clear();
        }
        cache.layer = layer;
        cache.tick = tickCount;
        cache.px = px;
        cache.reach = reach;
        cache.moves = scriptedMoves;
        cache.objects = scriptedObjects;
    }

    // v2.85: a toggle in this prediction: off = the ghost stops colliding with the group, on =
    // switched-off objects in it collide again (see collisionCheckObjects)
    // v4.29: only what you can touch (the limits used to fill up with decoration), and an object that was seen
    // around there on an earlier attempt is in the state it was in then, whatever this trigger is thought to do.
    constexpr size_t SIM_ON_MOST = 1024;
    std::unordered_map<CCArray*, std::pair<unsigned, std::vector<GameObject*>>> toggleMembers;  // group -> count, those
    struct ToggleList {
        CCArray* group;
        bool on, seen;
        int cell;
        std::vector<GameObject*> wake, stop;
    };
    std::vector<ToggleList> toggleLists;  // worked out once for a click's forecasts
    int toggleTick = -1;

    void simWake(GameObject* object) {
        buf.simDisabled.erase(object);
        if (object->m_isGroupDisabled && buf.simEnabled.size() < SIM_ON_MOST && buf.simOn.insert(object).second) {
            buf.simEnabled.push_back(object);
        }
    }

    // seen: go by what was seen on earlier attempts (not for an orb: it depends on whether you used it then)
    void simToggle(CCArray* group, bool on, bool seen = true) {
        if (!group) {
            return;
        }
        double gx = buf.ghost1 ? buf.ghost1->getPositionX() : 0.0;
        int cell = static_cast<int>(std::floor(gx / 16.0));
        if (toggleTick != tickCount) {
            toggleTick = tickCount;
            toggleLists.clear();
        }
        ToggleList* list = nullptr;
        for (auto& l : toggleLists) {
            if (l.group == group && l.on == on && l.seen == seen && l.cell == cell) {
                list = &l;
                break;
            }
        }
        if (!list) {
            auto& members = toggleMembers[group];
            if (members.first != group->count() + 1) {
                members.first = group->count() + 1;
                members.second.clear();
                for (auto* object : CCArrayExt<GameObject*>(group)) {
                    if (object && object->m_objectType != GameObjectType::Decoration) {
                        members.second.push_back(object);
                    }
                }
            }
            if (toggleLists.size() >= 64) {
                toggleLists.clear();
            }
            list = &toggleLists.emplace_back(ToggleList { group, on, seen, cell, {}, {} });
            bool near_ = !buf.offscreenFill && members.second.size() > 600;
            for (auto* object : members.second) {
                if (near_ && (object->m_positionX < gx - 400.0 || object->m_positionX > gx + 1600.0)) {
                    continue;
                }
                int was = seen ? seenState(object, gx) : -1;
                (was < 0 ? on : was == 1) ? list->wake.push_back(object) : list->stop.push_back(object);
            }
        }
        for (auto* object : list->stop) {
            buf.simDisabled.insert(object);
        }
        for (auto* object : list->wake) {
            simWake(object);
        }
    }

    // the ghost reached x: triggers there go off (v2.85: after their spawn delay); a toggle
    // switches its group off (or on) for the rest of this prediction
    void fireScripted(double gx, CCRect const& ghostRect, int tick) {
        for (auto& m : scriptedMoves) {
            if (!m.armed && (m.touch ? ghostRect.intersectsRect(m.rect) : gx >= m.x)) {
                m.armed = true;
                m.fireStep = tick + m.delay;
            }
            if (m.kind == TriggerKind::Toggle && m.armed && !m.toggled && tick >= m.fireStep && m.group) {
                m.toggled = true;
                simToggle(m.group, m.on);
            }
        }
    }

    // where the triggered objects are `step` steps into the prediction
    void placeScripted(int step) {
        // v4.8: how far along each move is this step, worked out once (it was once per object, and a
        // big moving structure is hundreds of objects sharing the same few moves)
        static std::vector<double> moveF;
        static std::vector<char> moveOn;
        size_t count = scriptedMoves.size();
        moveF.assign(count, 0.0);
        moveOn.assign(count, 0);
        bool anyMove = false;
        for (size_t i = 0; i < count; ++i) {
            auto const& m = scriptedMoves[i];
            if (!m.armed || step <= m.fireStep) {
                continue;
            }
            double f = (m.steps < 0.5 ? 1.0 : easeMove(m.easing, m.rate, (step - m.fireStep) / m.steps)) - m.from;
            if (f == 0.0) {
                continue;
            }
            moveF[i] = f;
            moveOn[i] = 1;
            anyMove = true;
        }
        bool window = buf.simulating && buf.ghost1;
        double gx = window ? buf.ghost1->getPositionX() : 0.0;
        double gy = window ? buf.ghost1->getPositionY() : 0.0;
        for (auto& o : scriptedObjects) {
            if (!anyMove && !o.placed) {
                continue;
            }
            double x = o.mover ? o.object->m_positionX : o.x;
            double y = o.mover ? o.object->m_positionY : o.y;
            double spin = 0.0;
            bool any = false;
            for (int i : o.moves) {
                if (!moveOn[i]) {
                    continue;
                }
                any = true;
                applyMove(scriptedMoves[i], moveF[i], x, y, spin);
            }
            if (!any && !o.placed) {
                continue;
            }
            // v2.84.5: a finished (or instant) move leaves it where it was last step: nothing to do
            if (o.placed && !o.mover && x == o.lastX && y == o.lastY && spin == o.lastSpin) {
                continue;
            }
            if (!o.mover && window) {
                // v4.6: only near the ghost (see quickPlace)
                bool nearNow = std::abs(o.object->m_positionX - gx) < MOVE_NEAR && std::abs(o.object->m_positionY - gy) < MOVE_NEAR;
                bool nearThen = std::abs(x - gx) < MOVE_NEAR && std::abs(y - gy) < MOVE_NEAR;
                if (!nearNow && !nearThen) {
                    continue;
                }
            }
            o.lastX = x;
            o.lastY = y;
            o.lastSpin = spin;
            quickPlace(o.object, x, y);
            if (!o.mover && (spin != 0.0 || o.rotated)) {
                o.object->setRotationX(static_cast<float>(o.rotX + spin));
                o.object->setRotationY(static_cast<float>(o.rotY + spin));
                o.rotated = true;
            }
            o.object->setObjectRectDirty(true);
            o.object->m_isOrientedBoxDirty = true;
            o.placed = true;
        }
    }

    void restoreScripted() {
        for (auto& o : scriptedObjects) {
            if (o.placed && !o.mover) {
                o.object->setPosition(o.node);
                o.object->m_positionX = o.x;
                o.object->m_positionY = o.y;
                if (o.rotated) {
                    o.object->setRotationX(o.rotX);
                    o.object->setRotationY(o.rotY);
                }
                o.object->setObjectRectDirty(true);
                o.object->m_isOrientedBoxDirty = true;
            }
        }
        scriptedObjects.clear();
        scriptedMoves.clear();
    }


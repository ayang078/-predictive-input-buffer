// part: tracks.inc - Remembers where the level's objects really were on earlier attempts, and puts them there in a forecast.
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
    // v4.27: the forecast follows plain move / rotate / toggle triggers, 48 of them and 160 objects at most, and
    // carries on the motion of everything else in a line. Kyouki 19%: a saw still on its way when you clicked
    // ended up somewhere else than forecast, 27 deaths "it said you'd be fine" on Dec 27. This doesn't model
    // anything: it's where the object was the last time you were at that x (src/object_track.hpp).
    std::unordered_map<GameObject*, basu::ObjectTrack> tracks;
    std::unordered_map<int, std::vector<std::pair<GameObject*, basu::ObjectTrack*>>> trackBuckets;  // your x / 64 -> objects seen from there
    constexpr size_t TRACK_LIMIT = 40000;

    struct Tracked {
        GameObject* object;
        basu::ObjectTrack const* track;
        double lo, hi;  // the stretch it's known on
        double x, y;    // where it really is now
        CCPoint node;
        float rotX, rotY;
        bool placed = false, rotated = false;
    };
    std::vector<Tracked> tracked;  // the ones this tick's forecasts place
    // where they are at each of your positions, worked out once: every timing of a click goes past the same ones
    struct TrackedPlace {
        int index;
        float x, y, rot;
        bool off;
    };
    std::unordered_map<int, std::vector<TrackedPlace>> trackedPlaces;
    int trackedTick = -1;
    double trackedFrom = 0.0, trackedTo = 0.0;

    void forgetTracks() {
        tracks.clear();
        toggleMembers.clear();  // v4.29
        toggleLists.clear();
        trackBuckets.clear();
        tracked.clear();
        trackedPlaces.clear();
        trackedTick = -1;
        trackCount = trackedMost = 0;
        killSpots.clear();   // v4.29 (objects of the last level)
        orbMemory.clear();
        killSpotHits = wokeHits = 0;
    }

    void tracksNewAttempt() {
        for (auto& [object, track] : tracks) {
            if (!track.now.empty()) {
                track.commit();
            }
        }
        tracked.clear();
        trackedPlaces.clear();
        trackedTick = -1;
    }

    // from the real player's collision check: `objects` are the ones around you
    void recordTracks(PlayerObject* player, std::vector<GameObject*> const& objects, int count) {
        double px = player->getPositionX();
        int bucket = static_cast<int>(std::floor(px / 64.0));
        auto& list = trackBuckets[bucket];
        count = std::min(count, static_cast<int>(objects.size()));
        for (int i = 0; i < count; ++i) {
            auto* o = objects[i];
            if (!o || o->m_groupCount <= 0 || o->m_objectType == GameObjectType::Decoration) {
                continue;  // (without a group nothing moves it)
            }
            auto it = tracks.find(o);
            if (it == tracks.end()) {
                if (tracks.size() >= TRACK_LIMIT) {
                    continue;
                }
                it = tracks.try_emplace(o).first;
            }
            auto& t = it->second;
            if (t.now.empty() || static_cast<int>(std::floor(t.now.back().px / 64.0)) != bucket) {
                if (std::none_of(list.begin(), list.end(), [o](auto const& e) { return e.first == o; })) {
                    list.push_back({ o, &t });
                }
            }
            t.record({ px, static_cast<float>(o->m_positionX), static_cast<float>(o->m_positionY), o->getRotationX(), o->m_isGroupDisabled });
        }
        trackCount = static_cast<int>(tracks.size());
    }

    // v4.29: is it on (1) or off (0) when you get to it, from what was seen on earlier attempts? -1: not known
    int seenState(GameObject* o, double gx) {
        auto* layer = GameManager::get()->m_playLayer;
        if (buf.offscreenFill || buf.simFrom || !layer || !layer->m_player1 || layer->m_player1->m_isGoingLeft || layer->m_isPlatformer) {
            return -1;
        }
        auto it = tracks.find(o);
        if (it == tracks.end() || !it->second.usable()) {
            return -1;
        }
        basu::TrackPose p;
        if (it->second.at(layer->m_player1->getPositionX(), p) && p.off != o->m_isGroupDisabled) {
            return -1;  // not the way it was then
        }
        if (it->second.at(std::max(gx + 5.0, o->m_positionX - 60.0), p) || it->second.at(gx + 20.0, p)) {
            return p.off ? 0 : 1;
        }
        return -1;
    }

    // the remembered objects that will be somewhere else while the hidden player goes from `px` on
    void collectTracked(PlayLayer* layer, double px, int ticks) {
        bool use = buf.predictTriggers && !buf.simFrom && !buf.offscreenFill && !tracks.empty() && layer->m_player1 &&
            !layer->m_player1->m_isGoingLeft && !layer->m_isPlatformer;
        if (!use) {
            tracked.clear();
            trackedPlaces.clear();
            trackedTick = -1;
            return;
        }
        double to = px + (ticks + 2) * std::max(static_cast<double>(std::abs(buf.tickDx)), 2.0) + 30.0;
        if (trackedTick == tickCount && px >= trackedFrom && to <= trackedTo) {
            bool same = true;
            for (auto const& t : tracked) {
                same = same && t.object->m_positionX == t.x && t.object->m_positionY == t.y;
            }
            if (same) {
                return;
            }
        }
        tracked.clear();
        trackedPlaces.clear();
        trackedTick = tickCount;
        trackedFrom = px - 30.0;  // (a replay starts a few ticks back)
        trackedTo = to += 160.0;  // (later timings look further: one list for the whole click)
        static std::unordered_set<GameObject*> seen, moved;
        seen.clear();
        // v4.29: also the ones a trigger is thought to move: where they were seen goes before that, moving or not
        moved.clear();
        for (auto const& s : scriptedObjects) {
            moved.insert(s.object);
        }
        double real = layer->m_player1->getPositionX();
        for (int b = static_cast<int>(std::floor(trackedFrom / 64.0)); b <= static_cast<int>(std::floor(to / 64.0)); ++b) {
            auto found = trackBuckets.find(b);
            if (found == trackBuckets.end()) {
                continue;
            }
            for (auto const& [o, track] : found->second) {
                if (!track->usable() ||
                    (!moved.contains(o) && !track->changes(trackedFrom, to, static_cast<float>(o->m_positionX), static_cast<float>(o->m_positionY), o->m_isGroupDisabled)) ||
                    !seen.insert(o).second) {
                    continue;
                }
                // where you are now it has to be where it was the last time
                basu::TrackPose here, soon;
                if (track->at(real, here)) {
                    // v4.29: on or off as well (within 5 units of where it changed either will do)
                    auto off = [&](double at) {
                        return track->at(at, soon) && soon.off == o->m_isGroupDisabled;
                    };
                    if (here.off != o->m_isGroupDisabled && !off(real + 5.0) && !off(real - 5.0)) {
                        continue;
                    }
                    float slack = 4.f;
                    if (track->at(real + 5.0, soon) || track->at(real - 5.0, soon)) {
                        slack += 2.f * (std::abs(soon.x - here.x) + std::abs(soon.y - here.y));
                    }
                    if (std::abs(here.x - o->m_positionX) > slack || std::abs(here.y - o->m_positionY) > slack) {
                        continue;
                    }
                }
                auto [lo, hi] = track->seenFrom();
                tracked.push_back({ o, track, lo, hi, o->m_positionX, o->m_positionY, o->getPosition(), o->getRotationX(), o->getRotationY() });
            }
        }
        trackedMost = std::max(trackedMost, static_cast<int>(tracked.size()));
    }

    // where they were when you were at `gx`, for the ones that can touch the hidden player there
    void placeTracked(double gx, double gy) {
        auto [cell, added] = trackedPlaces.try_emplace(static_cast<int>(std::lround((gx - trackedFrom) * 8.0)));
        auto& places = cell->second;
        if (added) {
            for (int i = 0; i < static_cast<int>(tracked.size()); ++i) {
                auto const& t = tracked[i];
                basu::TrackPose p;
                if (gx >= t.lo && gx <= t.hi && t.track->at(gx, p)) {
                    places.push_back({ i, p.x, p.y, p.rot, p.off });
                }
            }
        }
        for (auto const& p : places) {
            auto& t = tracked[p.index];
            auto* o = t.object;
            constexpr double REACH = 200.0;
            bool then = std::abs(p.x - gx) < REACH && std::abs(p.y - gy) < REACH;
            if (!then && (std::abs(o->m_positionX - gx) > REACH || std::abs(o->m_positionY - gy) > REACH)) {
                continue;
            }
            if (p.off) {
                buf.simDisabled.insert(o);
                continue;
            }
            if (o->m_isGroupDisabled || !buf.simDisabled.empty()) {
                simWake(o);
            }
            if (std::abs(o->m_positionX - p.x) > 0.01 || std::abs(o->m_positionY - p.y) > 0.01) {
                quickPlace(o, p.x, p.y);
                t.placed = true;
            }
            if (std::abs(p.rot - o->getRotationX()) > 0.5f) {
                o->setRotationX(p.rot);
                o->setRotationY(t.rotY + (p.rot - t.rotX));
                o->setObjectRectDirty(true);
                o->m_isOrientedBoxDirty = true;
                t.placed = t.rotated = true;
            }
        }
    }

    // after restoreScripted and placeMovers(0): back to where they really are
    void restoreTracked() {
        for (auto& t : tracked) {
            if (!t.placed) {
                continue;
            }
            auto* o = t.object;
            o->setPosition(t.node);
            o->m_positionX = t.x;
            o->m_positionY = t.y;
            if (t.rotated) {
                o->setRotationX(t.rotX);
                o->setRotationY(t.rotY);
            }
            o->setObjectRectDirty(true);
            o->m_isOrientedBoxDirty = true;
            t.placed = t.rotated = false;
        }
    }

    // full log: what moves the object you died on, and whether the forecast knew
    // v4.29: what killed you is there on the next attempt too, whatever the forecast sees
    // true: it wasn't known yet
    bool noteKillSpot(PlayerObject* player, GameObject* o) {
        if (!player || !o || !hasType(HAZARD_TYPES, o)) {
            return false;
        }
        auto r = player->getObjectRect();
        auto const& b = o->getObjectRect();
        basu::KillSpot k;
        k.object = o;
        k.x = r.getMidX();
        k.reach = o->m_groupCount > 0 ? 6.f : 30.f;  // (one with groups can be somewhere else a moment later)
        k.left = b.getMinX(), k.right = b.getMaxX(), k.low = b.getMinY(), k.high = b.getMaxY();
        float turn = std::fmod(std::abs(o->getRotation()), 90.f);
        k.round = o->m_objectRadius > 0.f || (turn > 0.5f && turn < 89.5f);
        if (k.round) {
            float half = r.size.height / 2.f;
            k.cx = b.getMidX(), k.cy = b.getMidY();
            float dx = std::max(0.f, std::abs(static_cast<float>(k.x) - k.cx) - half), dy = std::max(0.f, std::abs(r.getMidY() - k.cy) - half);
            k.gap = std::hypot(dx, dy);
        }
        else if (!r.intersectsRect(b)) {
            return false;  // it wasn't this box that you hit
        }
        bool fresh = std::none_of(killSpots.begin(), killSpots.end(), [&](basu::KillSpot const& other) { return other.object == o && std::abs(other.x - k.x) < k.reach; });
        std::erase_if(killSpots, [&](basu::KillSpot const& other) { return other.object == o && std::abs(other.x - k.x) < 3.0; });
        if (killSpots.size() >= 48) {
            killSpots.erase(killSpots.begin());
        }
        killSpots.push_back(k);
        return fresh;
    }

    // you're in one and still alive: it isn't there this time
    void leaveKillSpots(PlayerObject* player) {
        auto r = player->getObjectRect();
        std::erase_if(killSpots, [&](basu::KillSpot& k) {
            if (!k.hits(r.getMidX(), r.getMidY(), r.size.height / 2.f - 1.f)) {
                k.inside = 0;
                return false;
            }
            return ++k.inside >= 3;
        });
    }

    // what it is, for a death the forecast didn't see
    std::string killerLooks(GameObject* o) {
        if (!o) {
            return {};
        }
        auto const& b = o->getObjectRect();
        float ox = b.getMidX() - o->getPositionX(), oy = b.getMidY() - o->getPositionY();
        // how it was moving, and where it was at this spot on an earlier attempt
        std::string now;
        if (auto w = watched.find(o); w != watched.end() && w->second.movedTick > 0 && tickCount - w->second.movedTick < st(60)) {
            now = fmt::format(", moved {}t ago by {:.1f},{:.1f}", tickCount - w->second.movedTick, w->second.vx, w->second.vy);
        }
        if (auto t = tracks.find(o); t != tracks.end() && !t->second.known.empty()) {
            auto* layer = GameManager::get()->m_playLayer;
            basu::TrackPose p;
            if (layer && layer->m_player1 && basu::ObjectTrack::lookup(t->second.known, layer->m_player1->getPositionX(), p)) {
                now += fmt::format(", last time {:.0f},{:.0f} from here{}{}", p.x - o->m_positionX, p.y - o->m_positionY, p.off ? " and off" : "",
                    t->second.usable() ? "" : " (not used: it differs every attempt)");
            }
        }
        return fmt::format(" | it: {:.0f}x{:.0f}{}, turned {:.0f}, radius {:.0f}, {} groups{}{}{}{}", b.size.width, b.size.height,
            std::hypot(ox, oy) > 2.f ? fmt::format(" (hitbox {:.0f},{:.0f} off where it's drawn)", ox, oy) : std::string(), o->getRotation(),
            o->m_objectRadius, o->m_groupCount, o->m_isDisabled ? ", disabled" : "", o->m_isGroupDisabled ? ", group off" : "",
            o->isVisible() ? "" : ", hidden", now);
    }

    std::string killerStory(PlayerObject* player, GameObject* o) {
        if (!o || !player || o->m_groupCount <= 0) {
            return {};
        }
        std::string out;
        auto it = tracks.find(o);
        double px = player->getPositionX();
        basu::TrackPose a, b;
        if (it != tracks.end() && it->second.at(px, a) && it->second.at(px - 60.0, b)) {
            float moved = std::hypot(a.x - b.x, a.y - b.y);
            if (a.off != b.off) {
                out = " | it was switched on while you came the last 60";  // v4.29
            }
            else if (moved < 0.5f) {
                return {};  // it stood still
            }
            else
            out = fmt::format(" | it moved {:.0f} units while you came the last 60 ({})", moved,
                !it->second.usable() ? "somewhere else every attempt" : it->second.known.empty() ? "first time here" : "remembered");
        }
        std::string by;
        std::set<int> ids;
        for (auto const& f : triggerFires) {
            if (tickCount - f.tick < st(480) && inGroups(o, f.trigger->m_targetGroupID) && ids.insert(f.trigger->m_objectID).second && ids.size() <= 6) {
                by += fmt::format("{}{}{}", by.empty() ? "" : ", ", f.trigger->m_objectID, unmodeledMover(f.trigger->m_objectID) ? " (not followed)" : "");
            }
        }
        if (!by.empty()) {
            out += " | triggers on it: " + by;
        }
        return out;
    }

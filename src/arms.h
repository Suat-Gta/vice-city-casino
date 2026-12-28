// Arms that reach for something. The game has no movements for a card table, so the bones themselves are turned: a bit of
// the back, the upper arm and the forearm. Which way each one turns isn't known beforehand: every arm is first tried out
// (four small turns, a few frames each) and then steered by where the hand really is. An arm that doesn't answer is left alone.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
#include "room.h"

namespace live {

using room::boneTag;
static_assert(boneTag("SKEL_HEAD") == 21030 && boneTag("SKEL_R_FOREARM") == 0xD3AB, "the two tags ViceHook's notes give");
constexpr int kRightHand = boneTag("SKEL_R_HAND"), kBack = boneTag("SKEL_SPINE1"), kUpperArm = boneTag("SKEL_R_UPPERARM"), kForearm = boneTag("SKEL_R_FOREARM");

class Arm {
public:
    explicit Arm(Ped who) : who_(who) {}
    Ped who() const { return who_; }
    void aim(Vector3 to) {
        to_ = to;
        wanted_ = 0.15f;
    }
    // False when there is nothing left to do for it.
    bool step(float dt) {
        if (!ENTITY::DOES_ENTITY_EXIST(who_)) return false;
        if (dead_) return (wanted_ -= dt) > -30;  // remembered for a while, so that it isn't tried again at once
        const Vector3 hand = PED::GET_PED_BONE_COORDS(who_, kRightHand, room::vec(0, 0, 0));
        if (!std::isfinite(hand.x + hand.y + hand.z)) return true;  // not this turn
        if (axis_ < kAxes) return tryOut(hand);
        wanted_ -= dt;
        learn(hand);
        if (wanted_ > 0) {
            float e[3] = {to_.x - hand.x, to_.y - hand.y, to_.z - hand.z}, da[kAxes];
            const float away = std::sqrt(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
            if (away > 0.25f)
                for (float& v : e) v *= 0.25f / away;
            solve(e, da);
            const float gain = 1 - std::exp(-8 * dt);
            for (int i = 0; i < kAxes; ++i) {
                const float most = 220 * dt;
                a_[i] = std::clamp(a_[i] * (1 - 0.3f * dt) + std::clamp(da[i] * gain, -most, most), -kLimit[i], kLimit[i]);
            }
        } else {
            float left = 0;
            for (float& v : a_) left = std::max(left, std::fabs(v *= std::exp(-6 * dt)));
            if (left < 0.5f) {
                std::copy(&first_[0][0], &first_[0][0] + 3 * kAxes, &j_[0][0]);
                if (moved_) give();
                return wanted_ > -120;
            }
        }
        turn();
        return true;
    }
    void give() {  // back to its own movement
        moved_ = false;
        for (float& v : a_) v = 0;
        for (int bone : {kBack, kUpperArm, kForearm}) pedBoneRotationClear(who_, bone);
    }

private:
    static constexpr int kAxes = 4, kKept = 6;
    static constexpr float kTry = 12;                                     // degrees
    static constexpr float kLimit[kAxes] = {38, 95, 95, 75}, kEase[kAxes] = {0.45f, 1, 1, 1};  // the back does less
    Ped who_;
    Vector3 to_, rest_;
    float wanted_ = 0, a_[kAxes] = {}, j_[3][kAxes] = {}, first_[3][kAxes] = {};  // j: metres the hand moves per degree
    float pastA_[kKept][kAxes] = {};
    Vector3 pastHand_[kKept];
    int axis_ = -1, wait_ = 0, seen_ = 0;
    bool dead_ = false, moved_ = false;

    void turn() {
        for (float v : a_)
            if (!std::isfinite(v)) {
                give();
                dead_ = true;
                return;
            }
        moved_ = true;
        const bool ok = pedBoneRotationSet(who_, kBack, 0, 0, a_[0]) && pedBoneRotationSet(who_, kUpperArm, 0, a_[1], a_[2]) && pedBoneRotationSet(who_, kForearm, 0, 0, a_[3]);
        if (ok) return;
        logLine("[Casino] the game doesn't let an arm be turned: people keep their own movements");
        give();
        dead_ = true;
    }
    bool tryOut(Vector3 hand) {
        if (axis_ < 0) {
            rest_ = hand;
        } else {
            if (--wait_ > 0) return true;
            const float d[3] = {hand.x - rest_.x, hand.y - rest_.y, hand.z - rest_.z};
            for (int i = 0; i < 3; ++i) first_[i][axis_] = j_[i][axis_] = std::isfinite(d[i]) ? d[i] / kTry : 0;
            a_[axis_] = 0;
        }
        if (++axis_ < kAxes) {
            a_[axis_] = kTry;
            wait_ = 4;
            turn();
            return true;
        }
        float most = 0;
        for (int k = 1; k < kAxes; ++k) most = std::max(most, kTry * std::sqrt(j_[0][k] * j_[0][k] + j_[1][k] * j_[1][k] + j_[2][k] * j_[2][k]));
        char line[96];
        snprintf(line, sizeof line, "[Casino] trying out an arm: the hand moved up to %.0f cm", most * 100);
        logLine(line);
        if (most < 0.02f || most > 0.6f) {
            give();
            dead_ = true;
        } else turn();
        return true;
    }
    // Compares what the last turns did with what was expected of them (Broyden). The hand is seen one frame late.
    void learn(Vector3 hand) {
        for (int i = kKept - 1; i > 0; --i) {
            pastHand_[i] = pastHand_[i - 1];
            std::copy(pastA_[i - 1], pastA_[i - 1] + kAxes, pastA_[i]);
        }
        pastHand_[0] = hand;
        std::copy(a_, a_ + kAxes, pastA_[0]);
        if (++seen_ < kKept || seen_ % 4) return;
        float da[kAxes], size = 0;
        for (int k = 0; k < kAxes; ++k) da[k] = pastA_[1][k] - pastA_[kKept - 1][k], size += da[k] * da[k];
        if (size < 9) return;
        const float dh[3] = {pastHand_[0].x - pastHand_[kKept - 2].x, pastHand_[0].y - pastHand_[kKept - 2].y, pastHand_[0].z - pastHand_[kKept - 2].z};
        for (int i = 0; i < 3; ++i) {
            float off = dh[i];
            for (int k = 0; k < kAxes; ++k) off -= j_[i][k] * da[k];
            if (!std::isfinite(off) || std::fabs(off) > 0.5f) return;  // the person was moved
            for (int k = 0; k < kAxes; ++k) j_[i][k] += 0.5f * off * da[k] / size;
        }
    }
    // The smallest turns that bring the hand E nearer: J' (J J' + damping)^-1 e.
    void solve(const float* e, float* da) const {
        float m[3][3];
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c) {
                m[r][c] = r == c ? 6e-6f : 0;
                for (int k = 0; k < kAxes; ++k) m[r][c] += kEase[k] * j_[r][k] * j_[c][k];
            }
        const auto det = [](float a, float b, float c, float d) { return a * d - b * c; };
        float inv[3][3];
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c) inv[c][r] = det(m[(r + 1) % 3][(c + 1) % 3], m[(r + 1) % 3][(c + 2) % 3], m[(r + 2) % 3][(c + 1) % 3], m[(r + 2) % 3][(c + 2) % 3]);
        const float whole = m[0][0] * inv[0][0] + m[0][1] * inv[1][0] + m[0][2] * inv[2][0];
        for (int k = 0; k < kAxes; ++k) {
            da[k] = 0;
            if (!(whole > 1e-20f)) continue;
            for (int r = 0; r < 3; ++r) da[k] += kEase[k] * j_[r][k] * (inv[r][0] * e[0] + inv[r][1] * e[1] + inv[r][2] * e[2]) / whole;
        }
    }
};
inline std::vector<Arm> g_arms;

inline void reachFor(Ped who, Vector3 to) {
    if (!who.valid()) return;
    for (Arm& a : g_arms)
        if (a.who() == who) return a.aim(to);
    if (g_arms.size() >= 6 || !ENTITY::DOES_ENTITY_EXIST(who)) return;
    g_arms.emplace_back(who);
    g_arms.back().aim(to);
}
// Tries the arm out beforehand, so that the first movement isn't late.
inline void prepareArm(Ped who) {
    if (who.valid() && ENTITY::DOES_ENTITY_EXIST(who)) reachFor(who, PED::GET_PED_BONE_COORDS(who, kRightHand, room::vec(0, 0, 0)));
}
// Somebody who sits down elsewhere looks another way: what was learned no longer holds.
inline void forgetArm(Ped who) {
    for (size_t i = 0; i < g_arms.size(); ++i)
        if (g_arms[i].who() == who) {
            if (ENTITY::DOES_ENTITY_EXIST(who)) g_arms[i].give();
            g_arms.erase(g_arms.begin() + static_cast<std::ptrdiff_t>(i));
            return;
        }
}
// Every turn, after the games.
inline void moveArms(float dt) {
    for (size_t i = 0; i < g_arms.size();)
        if (g_arms[i].step(dt)) ++i;
        else {
            g_arms.erase(g_arms.begin() + static_cast<std::ptrdiff_t>(i));
        }
}
inline void dropArms() {
    for (Arm& a : g_arms)
        if (ENTITY::DOES_ENTITY_EXIST(a.who())) a.give();
    g_arms.clear();
}

}  // namespace live

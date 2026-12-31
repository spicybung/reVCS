// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/debug/FrameTrace.h"
#include "RagdollCollision.h"
#include "RagdollMath.h"
#include "src/core/Camera.h"
#include <array>
#include <limits>

namespace VcsRagdoll {

inline uint32_t nodeForTag(const State& state, uint32_t tag) {
    for (uint32_t index = 0; index < state.nodes.size(); ++index)
        if (state.nodes[index].tag == tag) return index;
    return UINT32_MAX;
}

inline Matrix torsoBasis(const State& state, bool reference) {
    const auto point = [&](uint32_t tag, Point fallback) {
        const auto index = nodeForTag(state, tag);
        return index < state.nodes.size() ?
            (reference ? state.nodes[index].rest : state.nodes[index].position) : fallback;
    };
    const auto pelvis = point(1, {});
    const auto chest = point(3, add(pelvis, {0, 0, .5f}));
    const auto left = point(32, add(chest, {-.2f, 0, 0}));
    const auto right = point(22, add(chest, {.2f, 0, 0}));
    const auto leftHip = point(41, add(pelvis, {-.1f, 0, 0}));
    const auto rightHip = point(51, add(pelvis, {.1f, 0, 0}));
    Point side = subtract(right, left);
    const auto leftNode = nodeForTag(state, 32), rightNode = nodeForTag(state, 22);
    if (length(side) < .05f || leftNode >= state.nodes.size() || rightNode >= state.nodes.size() ||
        !state.nodes[leftNode].enabled || !state.nodes[rightNode].enabled)
        side = subtract(rightHip, leftHip);
    return basis(side, subtract(chest, pelvis));
}

inline Matrix torsoRotation(const State& state) {
    Matrix inverseReference;
    return inverse(torsoBasis(state, true), inverseReference) ?
        product(torsoBasis(state, false), inverseReference) : identity();
}

inline void removeParts(State& state, uint8_t mask) {
    if (state.removedMask == mask) return;
    state.removedMask = mask;
    for (auto& node : state.nodes) node.enabled = (node.partMask & mask) == 0;
    state.sleeping = false;
    state.quietSeconds = 0;
}

inline void startRecovery(State& state, float duration = .45f) {
    if (!state.active || state.fatal || state.held) return;
    state.recovering = true;
    state.recovered = false;
    state.recoverySeconds = 0;
    state.recoveryDuration = std::isfinite(duration) ? std::clamp(duration, .2f, 2.0f) : .45f;
    state.accumulator = 0;
}

inline float nodeWeight(const State& state, uint32_t index, uint32_t pinned) {
    return index < state.nodes.size() && index != pinned && state.nodes[index].enabled ?
        state.nodes[index].inverseMass : 0;
}

inline float stretchedLength(const State& state, const Link& link) {
    if (state.stretch == 1.0f || link.stretchWeight == 0.0f) return link.length;
    const auto direction = normalized(subtract(state.nodes[link.second].rest,
        state.nodes[link.first].rest));
    const float alignment = std::abs(dot(vector(torsoRotation(state), direction), state.stretchAxis));
    return link.length * (1 + (state.stretch - 1) * link.stretchWeight * (.3f + .7f * alignment));
}

inline void solveLink(State& state, Link& link, uint32_t pinned, float step) {
    if (!state.nodes[link.first].enabled || !state.nodes[link.second].enabled) return;
    const float firstWeight = nodeWeight(state, link.first, pinned);
    const float secondWeight = nodeWeight(state, link.second, pinned);
    if (firstWeight + secondWeight == 0) return;
    auto& first = state.nodes[link.first].position;
    auto& second = state.nodes[link.second].position;
    const auto delta = subtract(second, first);
    const float distance = length(delta);
    if (!(distance > .000001f)) return;
    const float compliance = link.compliance / (step * step);
    const float constraint = distance - stretchedLength(state, link);
    const float change = (-constraint - compliance * link.lambda) /
        (firstWeight + secondWeight + compliance);
    link.lambda += change;
    const auto impulse = multiply(delta, change / distance);
    first = subtract(first, multiply(impulse, firstWeight));
    second = add(second, multiply(impulse, secondWeight));
}

inline void solveJoint(State& state, const Joint& joint, uint32_t pinned) {
    if (!state.nodes[joint.first].enabled || !state.nodes[joint.middle].enabled ||
        !state.nodes[joint.last].enabled) return;
    auto& first = state.nodes[joint.first].position;
    auto& middle = state.nodes[joint.middle].position;
    auto& last = state.nodes[joint.last].position;
    const auto firstArm = subtract(first, middle), lastArm = subtract(last, middle);
    const float firstLength = length(firstArm), lastLength = length(lastArm);
    if (firstLength < .0001f || lastLength < .0001f) return;
    const float cosine = dot(firstArm, lastArm) / (firstLength * lastLength);
    const float clamped = std::clamp(cosine, joint.minimumCosine, joint.maximumCosine);
    if (cosine != clamped) {
        const auto delta = subtract(last, first);
        const float distance = length(delta);
        const float desired = std::sqrt(std::max(.000001f, firstLength*firstLength +
            lastLength*lastLength - 2*firstLength*lastLength*clamped));
        const float firstWeight = nodeWeight(state, joint.first, pinned);
        const float lastWeight = nodeWeight(state, joint.last, pinned);
        const float total = firstWeight + lastWeight;
        if (distance > .0001f && total > 0) {
            const auto correction = multiply(delta, (distance - desired) / (distance * total));
            first = add(first, multiply(correction, firstWeight));
            last = subtract(last, multiply(correction, lastWeight));
        }
    }
    // # A transported bend plane prevents knees and elbows flipping through their hinge.
    const auto axis = normalized(subtract(last, first));
    const auto pole = vector(torsoRotation(state), joint.pole);
    const auto bend = normalized(subtract(pole, multiply(axis, dot(pole, axis))),
        normalized(cross(axis, {0, 0, 1}), {0, 1, 0}));
    const auto projection = add(first, multiply(axis, dot(subtract(middle, first), axis)));
    const auto lateral = subtract(middle, projection);
    const float amount = dot(lateral, bend);
    if (amount < 0 && joint.middle != pinned) {
        middle = add(middle, multiply(bend, -amount * .6f));
        const auto reaction = multiply(bend, amount * .3f);
        if (joint.first != pinned) first = add(first, reaction);
        if (joint.last != pinned) last = add(last, reaction);
    }
}

inline void solveSelfContacts(State& state, uint32_t pinned) {
    const float stretchScale = std::sqrt(std::max(1.0f, state.stretch));
    for (uint32_t first = 0; first < state.nodes.size(); ++first) {
        if (!state.nodes[first].enabled) continue;
        for (uint32_t second = first + 1; second < state.nodes.size(); ++second) {
            if (!state.nodes[second].enabled) continue;
            auto& a = state.nodes[first];
            auto& b = state.nodes[second];
            const auto delta = subtract(b.position, a.position);
            const float distance = length(delta);
            const float combinedRadius = (a.radius + b.radius) * .82f;
            if (distance >= combinedRadius || distance < .00001f) continue;
            bool adjacent = false;
            for (const auto& link : state.links)
                if ((link.first == first && link.second == second) ||
                    (link.first == second && link.second == first)) { adjacent = true; break; }
            if (adjacent) continue;
            const float separation = std::min(combinedRadius,
                length(subtract(a.rest, b.rest)) * .88f) / stretchScale;
            if (distance >= separation) continue;
            const float aw = nodeWeight(state, first, pinned), bw = nodeWeight(state, second, pinned);
            if (aw + bw == 0) continue;
            const auto correction = multiply(delta, (separation - distance) / (distance * (aw + bw)));
            a.position = subtract(a.position, multiply(correction, aw));
            b.position = add(b.position, multiply(correction, bw));
        }
    }
}

inline void recordContact(State& state, uint32_t index, const CNativeMoveResult& contact,
    std::array<Point, maximumNodes>& normals, std::array<bool, maximumNodes>& touching) {
    if (!contact.contact.valid) return;
    const auto normal = normalized(contact.contact.normal);
    if (!finite(normal)) return;
    if (!touching[index] || normal.z > normals[index].z) normals[index] = normal;
    touching[index] = true;
    if (normal.z > .55f) state.grounded = true;
    state.peakImpactSpeed = std::max(state.peakImpactSpeed,
        std::max(0.0f, -dot(state.nodes[index].velocity, normal)));
}

inline void projectContacts(State& state, const CWorld* world,
    const std::array<Point, maximumNodes>& origins, const AdditionalSweep& additional,
    std::array<Point, maximumNodes>& normals, std::array<bool, maximumNodes>& touching,
    uint32_t pinned, bool segments, CNativeSphereRegion* region = nullptr) {
    CFrameTraceScope timer(VcsSubsystem(eSubsystem::RagdollContacts));
    for (uint32_t index = 0; index < state.nodes.size(); ++index) {
        auto& node = state.nodes[index];
        if (!node.enabled) continue;
        const float radius = node.radius / std::sqrt(std::max(1.0f, state.stretch));
        const auto contact = sweepSphere(world, origins[index], node.position, radius, additional, region);
        node.position = contact.position;
        recordContact(state, index, contact, normals, touching);
    }
    if (!segments) return;
    for (const auto& link : state.links) {
        if (!link.structural || !state.nodes[link.first].enabled || !state.nodes[link.second].enabled) continue;
        auto& first = state.nodes[link.first];
        auto& second = state.nodes[link.second];
        const float radius = std::min(first.radius, second.radius) /
            std::sqrt(std::max(1.0f, state.stretch));
        const float distance = length(subtract(second.position, first.position));
        const unsigned samples = unsigned(std::clamp(std::ceil(distance / std::max(.04f, radius*1.4f)), 1.0f, 18.0f));
        for (unsigned sample = 1; sample < samples; ++sample) {
            const float weight = float(sample) / float(samples);
            const auto from = add(multiply(origins[link.first], 1-weight), multiply(origins[link.second], weight));
            const auto to = add(multiply(first.position, 1-weight), multiply(second.position, weight));
            const auto contact = sweepSphere(world, from, to, radius, additional, region);
            const auto offset = subtract(contact.position, to);
            if (length(offset) < .000001f) continue;
            const float aw = nodeWeight(state, link.first, pinned) * (1-weight);
            const float bw = nodeWeight(state, link.second, pinned) * weight;
            const float total = aw*(1-weight) + bw*weight;
            if (total <= 0) continue;
            const auto moveEnd = [&](Node& node, uint32_t index, float amount) {
                if (amount == 0) return;
                const auto destination = add(node.position, limited(multiply(offset, amount / total), .2f));
                const auto corrected = sweepSphere(world, node.position, destination,
                    node.radius/std::sqrt(std::max(1.0f, state.stretch)), additional, region);
                node.position = corrected.position;
                recordContact(state, index, contact, normals, touching);
                recordContact(state, index, corrected, normals, touching);
            };
            moveEnd(first, link.first, aw);
            moveEnd(second, link.second, bw);
        }
    }
}

inline bool recoverySpace(State& state, const CWorld* world,
    const AdditionalSweep& additional) {
    CFrameTraceScope timer(VcsSubsystem(eSubsystem::RagdollRecovery));
    if (!world || state.pelvisNode >= state.nodes.size()) return false;
    const auto pelvis = state.nodes[state.pelvisNode].position;
    float low = pelvis.z, high = pelvis.z;
    for (const auto& node : state.nodes) if (node.enabled) {
        low = std::min(low, node.position.z-node.radius);
        high = std::max(high, node.position.z+node.radius);
    }
    for (float radius : {0.0f, .25f, .5f, .75f}) {
        const unsigned directions = radius == 0 ? 1 : 8;
        for (unsigned direction = 0; direction < directions; ++direction) {
            const float angle = float(direction)*.7853981633974483f;
            const float x = pelvis.x+std::cos(angle)*radius;
            const float y = pelvis.y+std::sin(angle)*radius;
            uint8_t surface = 0;
            Point normal;
            const Point top{x, y, high+.25f}, bottom{x, y, low-1.5f};
            const float fraction = TraceNativeGround(*world, top, bottom, surface, &normal);
            if (!(fraction >= 0 && fraction < 1) || normal.z < .55f) continue;
            const Point standing{x, y, top.z+(bottom.z-top.z)*fraction+.015f};
            if (!NativeBodyClear(*world, standing, NativeCharacterBody())) continue;
            if (radius > 0) {
                const Point raised{x, y, pelvis.z};
                const auto passage = sweepSphere(world, pelvis, raised, .18f, additional);
                if (!passage.clear || !finite(passage.position) ||
                    length(subtract(passage.position, raised)) > .025f) continue;
            }
            bool clear = true;
            if (additional) for (float height : {.35f, .8f, 1.25f, 1.55f}) {
                const Point center{x, y, standing.z+height};
                const auto contact = additional(center, center, .28f);
                if (!contact.clear || contact.blocked || contact.recovered ||
                    !finite(contact.position) || length(subtract(contact.position, center)) > .005f) {
                    clear = false;
                    break;
                }
            }
            if (!clear) continue;
            state.recoveryPosition = standing;
            return true;
        }
    }
    return false;
}

inline float corpseOriginHeight(const State& state,const CWorld& world,const Point& origin) {
    const auto& pelvis=state.nodes[state.pelvisNode];
    const float radialScale=1.0f/std::sqrt(state.stretch);
    float bottom=pelvis.position.z-pelvis.radius*radialScale;
    for(const auto& node:state.nodes)if(node.enabled)
        bottom=std::min(bottom,node.position.z-node.radius*radialScale);
    // # Use only the vertical span of this body at its own origin. A floor on another storey cannot become its support through a long ground ray.
    const Point top{origin.x,origin.y,pelvis.position.z};
    const Point end{origin.x,origin.y,bottom-pelvis.radius};
    Point normal{};
    uint8_t surface=0;
    const float fraction=TraceNativeGround(world,top,end,surface,&normal);
    if(fraction>=0&&fraction<1&&normal.z>.55f) {
        const Point floor{origin.x,origin.y,top.z+(end.z-top.z)*fraction};
        if(floor.z>=bottom-.025f)return std::max(origin.z,floor.z);
        // # On a slope the lowest sphere can touch uphill from the actor origin. Only extend its supporting plane when a sphere actually meets it.
        for(const auto& node:state.nodes)if(node.enabled) {
            const float gap=dot(subtract(node.position,floor),normal)-node.radius*radialScale;
            if(std::fabs(gap)<=.025f)return std::max(origin.z,floor.z);
        }
    }
    return std::max(origin.z,bottom);
}

inline void applyImpact(State& state) {
    auto& hit = state.impact;
    const bool launched=hit.launch&&!state.held;
    hit.launch=false;
    const Point impulse = limited(hit.impulse, launched?12.f:8.f);
    const auto target = nodeForTag(state, hit.boneTag);
    const Point center = target < state.nodes.size() && state.nodes[target].enabled ?
        state.nodes[target].position : state.nodes[state.pelvisNode].position;
    const auto rest=[&](uint32_t tag,Point fallback) {
        const auto i=nodeForTag(state,tag);
        return i<state.nodes.size()&&state.nodes[i].enabled?state.nodes[i].rest:fallback;
    };
    hit.pelvis=state.nodes[state.pelvisNode].rest;
    hit.wound=rest(hit.boneTag,rest(3,hit.pelvis));
    hit.side=normalized(subtract(rest(51,rest(53,hit.pelvis)),rest(41,rest(43,hit.pelvis))),{1,0,0});
    hit.side=normalized({hit.side.x,hit.side.y,0},{1,0,0});
    const float lateral=dot(subtract(hit.wound,hit.pelvis),hit.side);
    const bool leg=hit.boneTag==41||hit.boneTag==51;
    hit.stepFoot=leg?(hit.boneTag==41?53u:43u):(dot(hit.side,hit.direction)<0?43u:53u);
    hit.reachHand=hit.melee||hit.boneTag==5?0u:hit.boneTag==32?24u:hit.boneTag==22?34u:
        lateral<0?34u:24u;
    hit.twist=std::clamp(cross(subtract(hit.wound,hit.pelvis),impulse).z*.26f,-.52f,.52f);
    hit.buckle=leg?std::clamp(length(impulse)*.048f,.07f,.26f):0.f;
    hit.pending = false;
    hit.impulse = {};
    // # Redirect follow-up hits without continuously postponing the return to movement.
    const bool followUp = hit.balancing && !state.fatal;
    hit.balancing = !launched && !state.fatal && !state.held && !state.recovering && (followUp || state.age == 0);
    if (!followUp || state.age < .70f) {
        hit.age = 0;
        // # Short punches take ten frames, hooks fourteen and front kicks twenty.
        const float frames=hit.melee?(length(impulse)>4.5f?20.f:14.f):leg?18.f:10.f;
        hit.duration=frames/30.f;
        if (followUp) hit.duration = std::min(hit.duration,.90f-state.age);
    }
    if (state.fatal||launched) state.recovering = false;
    state.sleeping = false;
    state.quietSeconds = 0;
    for (auto& node : state.nodes) {
        if (!node.enabled) continue;
        const auto offset = subtract(node.position, center);
        const float spread = 1.f/(1.f + 12.f*dot(offset,offset));
        // # Carry the pelvis with a throw. Ordinary hits stay local to the contact.
        const float transfer = launched ? .90f+.22f*spread : (state.fatal ? .31f : .08f) + spread;
        const auto spin=cross({0,0,hit.twist*2.f},subtract(node.rest,hit.pelvis));
        node.velocity = limited(add(node.velocity,add(multiply(impulse,transfer),spin)), 14.f);
    }
}

inline float storiesRecoil(float phase,bool melee) {
    // # SHOT_partial reverses between frames four and five. A hook settles on the struck side.
    constexpr std::array<float,11> shot{0,.66f,1,.71f,.21f,-.33f,-.75f,-.96f,-.75f,-.38f,0};
    constexpr std::array<float,11> strike{0,.72f,1,.76f,.46f,.30f,.20f,.13f,.08f,.03f,0};
    const auto& keys=melee?strike:shot;
    const float frame=std::clamp(phase,0.f,1.f)*10.f;
    const size_t i=std::min(size_t(frame),keys.size()-2);
    return keys[i]+(keys[i+1]-keys[i])*(frame-float(i));
}

inline void balanceNode(const Impact& hit, Node& node) {
    const float phase = std::min(1.f,hit.age/hit.duration);
    const float brace = std::sin(3.14159265f*std::min(1.f,phase*1.45f));
    const float reach=hit.melee?1.35f:1.f;
    Point target = node.rest;
    const float collapse=hit.buckle*std::sin(3.14159265f*std::clamp((phase-.16f)/.84f,0.f,1.f));
    const bool foot = node.tag == 43 || node.tag == 53;
    if (foot) {
        const bool stepping = node.tag == hit.stepFoot;
        if (stepping) {
            // # One short outward step. The other foot bears the weight.
            const float outside=node.tag==53?1.f:-1.f;
            const float spread=hit.melee?.105f:.065f;
            target=add(target,multiply(hit.side,outside*spread*brace));
            target.x += .115f*hit.direction.x*brace*reach;
            target.y += .115f*hit.direction.y*brace*reach;
            target.z += .052f*brace;
        }
    } else if (node.tag == 24 || node.tag == 34) {
        target.x -= .22f*hit.direction.x*brace;
        target.y -= .22f*hit.direction.y*brace;
        target.z += .34f*brace;
        if(node.tag==hit.reachHand) {
            const float reachPhase=std::clamp((phase-.20f)/.80f,0.f,1.f);
            const float weight=.85f*std::sin(3.14159265f*reachPhase);
            const auto wound=add(hit.wound,multiply(hit.direction,-.09f));
            target=add(target,multiply(limited(subtract(wound,target),.65f),weight));
        }
    } else if (node.tag == 1 || node.tag == 2) {
        const float planted=hit.stepFoot==53?-1.f:1.f;
        target=add(target,multiply(hit.side,planted*.045f*brace));
        target.z -= .085f*brace*reach;
    } else if (node.tag == 3 || node.tag == 5) {
        // # Chest recoils first. The head follows as the feet take the load.
        const float delay=node.tag==5?1.f/30.f:0.f;
        // # Lead the spring target to compensate for about 50 ms of chest response.
        const float lead=hit.melee?0.f:.05f;
        const float localPhase=(hit.age+lead-delay)/std::max(simulationStep,hit.duration-delay);
        const float recoil=.105f*reach*storiesRecoil(localPhase,hit.melee);
        target.x+=hit.direction.x*recoil;
        target.y+=hit.direction.y*recoil;
    }
    if(!foot) {
        target.z-=collapse;
        const float twist=hit.twist*brace*(node.tag==1?.15f:1.f);
        target=add(target,cross({0,0,twist},subtract(node.rest,hit.pelvis)));
    }
    const bool torso=node.tag==3||node.tag==5;
    const float stiffness = foot ? 470.f : torso?465.f:140.f + 105.f*phase;
    const float damping = foot ? 36.f : torso?30.f:16.f + 8.f*phase;
    Point force = subtract(multiply(subtract(target,node.position),stiffness),
        multiply(node.velocity,damping));
    force.z += 9.81f;
    node.velocity = add(node.velocity,multiply(limited(force,85.f),simulationStep));
}

inline AdvanceResult advance(State& state, const CWorld* world,
    float seconds, const Control& control, const AdditionalSweep& additional = {},
    bool dynamicSweepPreservesWorld = false) {
    AdvanceResult output;
    output.entityPosition = state.entityPosition;
    output.recoveryPosition = state.recoveryPosition;
    output.active = state.active;
    output.failed = state.failed;
    if (!state.active || state.failed || !std::isfinite(seconds) || seconds <= 0) return output;
    if (state.nodes.empty() || state.nodes.size() > maximumNodes || state.pelvisNode >= state.nodes.size()) {
        state.active = false; state.failed = true;
        output.active = false; output.failed = true;
        return output;
    }
    if (TracedSimulation) {
        ++TracedSimulation->bodies;
        if (state.sleeping) ++TracedSimulation->sleepingBodies;
    }
    const float frame = std::min(seconds, .1f);
    const bool held = control.held && finite(control.target);
    if (held && state.recovering) {
        state.recovering = false;
        state.recoverySeconds = 0;
        state.sleeping = false;
    }
    state.held = held;
    if (held) state.impact = {};
    if (state.impact.pending) applyImpact(state);
    if (state.fatal) state.impact.balancing = false;
    state.akira = held && control.akira;
    state.peakImpactSpeed = 0;
    if (state.recovering) {
        state.recoverySeconds += frame;
        if (state.recoverySeconds >= state.recoveryDuration) {
            state.active = state.requested = state.recovering = false;
            state.recovered = true;
            state.entityPosition = state.recoveryPosition;
        }
        output.entityPosition = state.entityPosition;
        output.active = state.active;
        return output;
    }
    uint32_t pinned = held ? nodeForTag(state, control.grabBoneId) : UINT32_MAX;
    if (held && (pinned >= state.nodes.size() || !state.nodes[pinned].enabled)) pinned = state.pelvisNode;
    if (held) { state.sleeping = false; state.quietSeconds = 0; state.releasedSeconds = 0; }
    CNativeSphereRegion region;
    if (world && (state.sleeping || state.accumulator+frame>=simulationStep) &&
        (!additional || dynamicSweepPreservesWorld)) {
        CFrameTraceScope selection(VcsSubsystem(eSubsystem::RagdollRegion));
        Point low=state.nodes[state.pelvisNode].position, high=low;
        for (const auto& node : state.nodes) if (node.enabled) {
            low={std::min(low.x,node.position.x-node.radius),std::min(low.y,node.position.y-node.radius),
                std::min(low.z,node.position.z-node.radius)};
            high={std::max(high.x,node.position.x+node.radius),std::max(high.y,node.position.y+node.radius),
                std::max(high.z,node.position.z+node.radius)};
        }
        const Point margin{1,1,1};
        PrepareNativeSphereRegion(region,*world,subtract(low,margin),add(high,margin));
    }
    const bool alreadySettled=state.sleeping&&state.age>0;
    if (state.sleeping) {
        for (const auto& node : state.nodes) if (node.enabled) {
            const auto contact = sweepSphere(world, node.position, node.position, node.radius, additional, &region);
            if (!finite(contact.position) || length(subtract(contact.position, node.position)) > .001f) {
                state.sleeping = false;
                break;
            }
        }
    }
    state.accumulator = std::min(state.accumulator + frame, double(simulationStep*maximumSubsteps));
    unsigned steps = std::min(maximumSubsteps, unsigned(state.accumulator / simulationStep));
    // # Four 120 Hz constraint solves per visible Stories reaction frame.
    if (state.impact.age < state.impact.duration) steps -= steps % 4;
    if (steps == 0) return output;
    const Point anchorStart = state.lastTargetValid ? state.lastTarget :
        held ? state.nodes[pinned].position : Point{};
    const float speed = std::isfinite(control.motionSpeed) ? std::clamp(control.motionSpeed, 0.0f, 80.0f) : 0;
    for (unsigned stepIndex = 0; stepIndex < steps; ++stepIndex) {
        state.accumulator -= simulationStep;
        state.age += simulationStep;
        if (state.impact.age < state.impact.duration) state.impact.age += simulationStep;
        if (!held) state.releasedSeconds += simulationStep;
        const float targetStretch = state.akira ? 1 + (maximumStretch-1)*std::clamp((speed-1.5f)/20.0f, 0.0f, 1.0f) : 1;
        state.stretch += (targetStretch-state.stretch) * (1-std::exp(-6.0f*simulationStep));
        state.stretch = std::clamp(state.stretch, 1.0f, maximumStretch);
        if (state.akira) {
            const auto motion = subtract(control.target, anchorStart);
            if (length(motion) > .02f) state.stretchAxis = normalized(add(
                multiply(state.stretchAxis, .92f), multiply(normalized(motion), .08f)));
        }
        state.strain = state.akira ? std::clamp((state.stretch-1.7f)/(maximumStretch-1.7f), 0.0f, 1.0f) *
            std::clamp(speed/18.0f, 0.0f, 1.0f) : 0;
        if (state.sleeping) continue;
        if (TracedSimulation) ++TracedSimulation->solverSteps;
        state.grounded = false;
        std::array<Point, maximumNodes> accepted{}, normals{};
        std::array<bool, maximumNodes> touching{};
        for (uint32_t index = 0; index < state.nodes.size(); ++index) {
            auto& node = state.nodes[index];
            accepted[index] = node.previous = node.position;
            if (!node.enabled || index == pinned) continue;
            if (state.impact.balancing) balanceNode(state.impact,node);
            node.velocity.z -= 9.81f*simulationStep;
            node.velocity = limited(multiply(node.velocity, std::exp(-.45f*simulationStep)), 35.0f);
            node.position = add(node.position, multiply(node.velocity, simulationStep));
        }
        if (held) {
            const float weight = float(stepIndex+1)/float(steps);
            const Point target = add(anchorStart, multiply(subtract(control.target, anchorStart), weight));
            auto& node = state.nodes[pinned];
            const Point desired = add(node.position,
                limited(subtract(target, node.position), (state.akira ? 28.0f : 18.0f)*simulationStep));
            const auto contact = sweepSphere(world, node.position, desired,
                node.radius/std::sqrt(state.stretch), additional, &region);
            node.position = contact.position;
            recordContact(state, pinned, contact, normals, touching);
        }
        projectContacts(state, world, accepted, additional, normals, touching, pinned, false, &region);
        for (auto& link : state.links) link.lambda = 0;
        for (unsigned iteration = 0; iteration < 8; ++iteration) {
            for (uint32_t index = 0; index < state.nodes.size(); ++index) accepted[index] = state.nodes[index].position;
            for (auto& link : state.links) solveLink(state, link, pinned, simulationStep);
            for (const auto& joint : state.joints) solveJoint(state, joint, pinned);
            solveSelfContacts(state, pinned);
            projectContacts(state, world, accepted, additional, normals, touching, pinned, iteration >= 6, &region);
        }
        float fastest = 0;
        bool valid = true;
        for (uint32_t index = 0; index < state.nodes.size(); ++index) {
            auto& node = state.nodes[index];
            if (!node.enabled) continue;
            if (!finite(node.position) || length(subtract(node.position, node.previous)) > 2.0f) {
                node.position = node.previous;
                node.velocity = {};
                valid = false;
                continue;
            }
            node.velocity = limited(multiply(subtract(node.position, node.previous), 1/simulationStep), 35.0f);
            if (touching[index]) {
                const float inward = std::min(0.0f, dot(node.velocity, normals[index]));
                node.velocity = subtract(node.velocity, multiply(normals[index], inward));
                node.velocity = multiply(node.velocity, normals[index].z > .55f ? .78f : .92f);
            }
            fastest = std::max(fastest, length(node.velocity));
        }
        if (!valid) { state.quietSeconds = 0; state.strain = 0; }
        if (!held && state.grounded && fastest < .22f && state.stretch < 1.05f)
            state.quietSeconds += simulationStep;
        else state.quietSeconds = 0;
        if (!held && state.quietSeconds > .75f) {
            state.sleeping = true;
            for (auto& node : state.nodes) node.velocity = {};
        }
    }
    state.lastTargetValid = held;
    if (held) state.lastTarget = control.target;
    if (state.impact.balancing) {
        // # Keep the gameplay capsule on its planted origin during a standing reaction.
        state.entityPosition = state.initialEntityPosition;
        if (state.impact.age >= state.impact.duration) {
            state.recoveryPosition = state.initialEntityPosition;
            state.active = state.requested = false;
            state.recovered = true;
        }
        output.active = state.active;
        output.entityPosition = state.entityPosition;
        output.impactSpeed = state.peakImpactSpeed;
        return output;
    }
    const float previousHeight=state.entityPosition.z;
    state.entityPosition = add(state.initialEntityPosition,
        subtract(state.nodes[state.pelvisNode].position, state.initialPelvis));
    if((world&&world->nativePsp)&&state.fatal&&!held)
        state.entityPosition.z=alreadySettled&&state.sleeping?previousHeight:
            corpseOriginHeight(state,*world,state.entityPosition);
    output.entityPosition = state.entityPosition;
    output.strain = state.strain;
    output.impactSpeed = state.peakImpactSpeed;
    output.settled = state.sleeping || state.quietSeconds > .3f;
    output.recoveryReady = !state.fatal && !held && state.releasedSeconds > .65f &&
        output.settled && state.stretch < 1.08f && recoverySpace(state, world, additional);
    output.recoveryPosition = state.recoveryPosition;
    return output;
}

}

// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "src/renderer/VuTriangle.h"
#include "src/weapons/DeathGround.h"
#include "src/weapons/WeaponAttachment.h"
#include "Camera.h"
#include "src/control/RunningScript.h"
#include "src/control/ScriptObject.h"
#include "VehicleCamera.h"
#include "src/vehicles/VehicleFollowFOV.h"
#include "RemoteCamera.h"
#include "PedCameraZoom.h"
#include "Game.h"
#include "src/vehicles/VehicleOccupants.h"
#include <algorithm>
#include <cmath>

float ScriptCameraDistance(const CScriptWorld& environment, float base, bool vehicle) {
    const auto& zoom = environment.cameraZoom;
    if (!vehicle && environment.vcsCharacterHandleBridge)
        return VcsPedCameraZoom::distance(zoom.pedCurrent);
    const float offset = vehicle ? (zoom.vehicle ? zoom.vehicleCurrent : 0) : (zoom.ped ? zoom.pedCurrent : 0);
    return std::max(.03f, base + offset);
}

namespace {
constexpr float radians = 0.01745329251994329577f;
using Point = CVector;
Point add(Point a, Point b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
Point sub(Point a, Point b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
Point mul(Point a, float b) {
    return {a.x * b, a.y * b, a.z * b};
}
float dot(Point a, Point b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
Point cross(Point a, Point b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
bool finite(Point a) {
    return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z);
}
float length(Point a) {
    return std::sqrt(dot(a, a));
}
struct NativeCollisionCandidates {
    std::vector<uint32_t> owned;
    const std::vector<uint32_t>* borrowed = nullptr;
    const std::vector<uint32_t>& values() const { return borrowed ? *borrowed : owned; }
};
NativeCollisionCandidates nativeSingleCellCandidates(const CWorld& world, int32_t x, int32_t y) {
    NativeCollisionCandidates candidates;
    const auto cell = world.collisionCells.find({x, y});
    const auto& large = world.collisionLargeInstances;
    if (cell == world.collisionCells.end())
        candidates.borrowed = &large;
    else if (large.empty())
        candidates.borrowed = &cell->second;
    else {
        // # The collision index keeps both lists sorted. An instance is either large or in the cell grid, so the lists are disjoint.
        const auto& local = cell->second;
        candidates.owned.resize(local.size() + large.size());
        std::merge(local.begin(), local.end(), large.begin(), large.end(), candidates.owned.begin());
    }
    return candidates;
}

std::vector<uint32_t> nativeCollisionInstancesForSegment(const CWorld& world, const Point& target,
                                                         const Point& eye, int32_t x0, int32_t x1, int32_t y0,
                                                         int32_t y1) {
    std::vector<uint32_t> candidates = world.collisionLargeInstances;
    const double directionX = double(eye.x) - target.x, directionY = double(eye.y) - target.y;
    constexpr double cellMargin = .151;
    for (int32_t y = y0; y <= y1; ++y) {
        int32_t firstX = x0, lastX = x1;
        if (x0 != x1 && y0 != y1 && std::fabs(directionY) > 1e-12) {
            // # Restrict each grid row to the ray, retaining lens margins and border tolerance.
            const double lower = double(y) * CollisionCellSize - cellMargin;
            const double upper = double(y + 1) * CollisionCellSize + cellMargin;
            double first = (lower - target.y) / directionY, second = (upper - target.y) / directionY;
            if (first > second)
                std::swap(first, second);
            first = std::max(0.0, first);
            second = std::min(1.0, second);
            if (first > second)
                continue;
            const double a = target.x + directionX * first, b = target.x + directionX * second;
            firstX =
                std::max(x0, int32_t(std::floor((std::min(a, b) - cellMargin) / CollisionCellSize)));
            lastX =
                std::min(x1, int32_t(std::floor((std::max(a, b) + cellMargin) / CollisionCellSize)));
        }
        for (int32_t x = firstX; x <= lastX; ++x) {
            const auto cell = world.collisionCells.find({x, y});
            if (cell != world.collisionCells.end())
                candidates.insert(candidates.end(), cell->second.begin(), cell->second.end());
        }
    }
    std::sort(candidates.begin(), candidates.end());
    candidates.erase(std::unique(candidates.begin(), candidates.end()), candidates.end());
    return candidates;
}
// # Invert the complete affine transform, including scaled/rotated instances.
bool localSegment(const std::array<float, 16>& m, Point start, Point end, Point& a, Point& b) {
    const Point x{m[0], m[1], m[2]}, y{m[4], m[5], m[6]}, z{m[8], m[9], m[10]};
    const Point rx = cross(y, z), ry = cross(z, x), rz = cross(x, y);
    const float determinant = dot(x, rx);
    if (!std::isfinite(determinant) || std::fabs(determinant) < 1e-8f)
        return false;
    const auto convert = [&](Point p) {
        p = sub(p, {m[12], m[13], m[14]});
        return Point{dot(p, rx) / determinant, dot(p, ry) / determinant, dot(p, rz) / determinant};
    };
    a = convert(start);
    b = convert(end);
    return finite(a) && finite(b);
}
float boxHit(Point a, Point d, Point minimum, Point maximum) {
    float low = 0, high = 1;
    const float origin[] = {a.x, a.y, a.z}, direction[] = {d.x, d.y, d.z};
    const float lower[] = {minimum.x, minimum.y, minimum.z}, upper[] = {maximum.x, maximum.y, maximum.z};
    for (int axis = 0; axis < 3; ++axis) {
        if (std::fabs(direction[axis]) < 1e-8f) {
            if (origin[axis] < lower[axis] || origin[axis] > upper[axis])
                return 1;
        } else {
            float first = (lower[axis] - origin[axis]) / direction[axis];
            float second = (upper[axis] - origin[axis]) / direction[axis];
            if (first > second)
                std::swap(first, second);
            low = std::max(low, first);
            high = std::min(high, second);
            if (low > high)
                return 1;
        }
    }
    return low;
}
float nativeModelBoundsHit(const CColModel& model, const std::array<float, 16>& matrix, Point start,
                           Point direction) {
    const Point center = mul(add(model.minimum, model.maximum), 0.5f);
    const Point extent = mul(sub(model.maximum, model.minimum), 0.5f);
    const Point worldCenter{matrix[0] * center.x + matrix[4] * center.y + matrix[8] * center.z + matrix[12],
                            matrix[1] * center.x + matrix[5] * center.y + matrix[9] * center.z + matrix[13],
                            matrix[2] * center.x + matrix[6] * center.y + matrix[10] * center.z + matrix[14]};
    const Point worldExtent{std::fabs(matrix[0]) * extent.x + std::fabs(matrix[4]) * extent.y +
                                std::fabs(matrix[8]) * extent.z + 0.15f,
                            std::fabs(matrix[1]) * extent.x + std::fabs(matrix[5]) * extent.y +
                                std::fabs(matrix[9]) * extent.z + 0.15f,
                            std::fabs(matrix[2]) * extent.x + std::fabs(matrix[6]) * extent.y +
                                std::fabs(matrix[10]) * extent.z + 0.15f};
    if (!finite(worldCenter) || !finite(worldExtent))
        return 1;
    return boxHit(start, direction, sub(worldCenter, worldExtent), add(worldCenter, worldExtent));
}

float sphereHit(Point a, Point d, Point center, float radius) {
    const Point offset = sub(a, center);
    const float aa = dot(d, d), bb = dot(offset, d), cc = dot(offset, offset) - radius * radius;
    if (cc <= 0)
        return 0;
    const float discriminant = bb * bb - aa * cc;
    if (aa < 1e-10f || discriminant < 0)
        return 1;
    const float hit = (-bb - std::sqrt(discriminant)) / aa;
    return hit >= 0 && hit <= 1 ? hit : 1;
}
inline bool triangleOutsideBounds(const Point& a, const Point& b, const Point& c, const Point& minimum,
                                  const Point& maximum) {
    // # Match the original min/max treatment of a NaN in the second or third vertex.
    return (a.x < minimum.x && !(b.x >= minimum.x) && !(c.x >= minimum.x)) ||
           (a.x > maximum.x && !(b.x <= maximum.x) && !(c.x <= maximum.x)) ||
           (a.y < minimum.y && !(b.y >= minimum.y) && !(c.y >= minimum.y)) ||
           (a.y > maximum.y && !(b.y <= maximum.y) && !(c.y <= maximum.y)) ||
           (a.z < minimum.z && !(b.z >= minimum.z) && !(c.z >= minimum.z)) ||
           (a.z > maximum.z && !(b.z <= maximum.z) && !(c.z <= maximum.z));
}
float triangleHit(Point origin, Point direction, Point a, Point b, Point c) {
    const Point edge1 = sub(b, a), edge2 = sub(c, a), p = cross(direction, edge2);
    const float determinant = dot(edge1, p);
    if (std::fabs(determinant) < 1e-8f)
        return 1;
    const float inverse = 1 / determinant;
    const Point offset = sub(origin, a);
    const float u = dot(offset, p) * inverse;
    if (u < 0 || u > 1)
        return 1;
    const Point q = cross(offset, edge1);
    const float v = dot(direction, q) * inverse;
    if (v < 0 || u + v > 1)
        return 1;
    const float hit = dot(edge2, q) * inverse;
    return hit >= 0 && hit <= 1 ? hit : 1;
}
Point desiredEye(const CCamera& camera) {
    const float yaw = camera.yaw * radians, pitch = camera.pitch * radians;
    return add(camera.target, {-camera.requestedDistance * std::cos(pitch) * std::cos(yaw),
                               -camera.requestedDistance * std::cos(pitch) * std::sin(yaw),
                               0.75f + camera.requestedDistance * std::sin(pitch)});
}
}

float TraceNativeModelSegment(const CColModel& model, const std::array<float, 16>& matrix, const Point& start,
                              const Point& end, bool psp) {
    Point first, last;
    if (!finite(start) || !finite(end) || !localSegment(matrix, start, end, first, last))
        return 1;
    const Point direction = sub(last, first);
    if (boxHit(first, direction, model.minimum, model.maximum) >= 1)
        return 1;
    float nearest = 1;
    for (const auto& box : model.boxes)
        nearest = std::min(nearest, boxHit(first, direction, box.minimum, box.maximum));
    for (const auto& sphere : model.spheres)
        nearest = std::min(nearest, sphereHit(first, direction, sphere.center, sphere.radius));
    const Point minimum{std::min(first.x, last.x) - .001f, std::min(first.y, last.y) - .001f,
                        std::min(first.z, last.z) - .001f};
    const Point maximum{std::max(first.x, last.x) + .001f, std::max(first.y, last.y) + .001f,
                        std::max(first.z, last.z) + .001f};
    for (const auto& triangle : model.triangles) {
        const auto& indices = triangle.vertices;
        if (indices[0] >= model.vertices.size() || indices[1] >= model.vertices.size() ||
            indices[2] >= model.vertices.size())
            continue;
        const auto& a = model.vertices[indices[0]];
        const auto& b = model.vertices[indices[1]];
        const auto& c = model.vertices[indices[2]];
        if (triangleOutsideBounds(a, b, c, minimum, maximum))
            continue;
        if (!psp && VcsVuTriangle::rigid(matrix)) {
            const auto hit =
                VcsVuTriangle::line(first, last, a, b, c, VcsVuTriangle::plane(a, b, c));
            if (hit.valid)
                nearest = std::min(nearest, hit.distance);
        } else
            nearest = std::min(nearest, triangleHit(first, direction, a, b, c));
    }
    return std::clamp(nearest, 0.0f, 1.0f);
}

static float traceNativeSegment(const CWorld& world, const Point& target, const Point& eye, bool lens,
                                uint8_t* surface = nullptr, Point* normal = nullptr, bool buildings = true,
                                bool dummies = true, uint16_t sectorLists = 0xFFFF,
                                bool includeScriptObjects = true, bool requireNativeCollision = false,
                                bool skipVisibleScriptObjects = false, bool faceNormalAgainstRay = true,
                                uint32_t ignoredPoolHeader = UINT32_MAX, uint32_t ignoredPoolIndex = UINT32_MAX,
                                const std::array<int32_t, 4>* skipSnowmen = nullptr,
                                uint32_t* hitInstance = nullptr) {
    if (hitInstance)
        *hitInstance = UINT32_MAX;
    if (!finite(target) || !finite(eye))
        return 1;
    const auto directionWorld = sub(eye, target);
    const float distance = length(directionWorld);
    if (!std::isfinite(distance) || distance < 1e-5f)
        return 1;
    float nearest = 1;
    uint32_t candidateInstance = UINT32_MAX;
    const auto record = [&](float hit, uint8_t material, Point localNormal,
                            const std::array<float, 16>& matrix) {
        if (hit >= nearest)
            return;
        if (hitInstance)
            *hitInstance = candidateInstance;
        nearest = hit;
        if (surface)
            *surface = material;
        if (normal) {
            const Point x{matrix[0], matrix[1], matrix[2]}, y{matrix[4], matrix[5], matrix[6]},
                z{matrix[8], matrix[9], matrix[10]};
            const float determinant = dot(x, cross(y, z));
            auto result = add(mul(cross(y, z), localNormal.x),
                              add(mul(cross(z, x), localNormal.y), mul(cross(x, y), localNormal.z)));
            if (determinant < 0)
                result = mul(result, -1);
            const float magnitude = length(result);
            result = magnitude > 1e-8f ? mul(result, 1 / magnitude) : Point{0, 0, 1};
            if (faceNormalAgainstRay && dot(result, sub(eye, target)) > 0)
                result = mul(result, -1);
            *normal = result;
        }
    };
    // # Cover the center and near-plane margins rather than allowing a wall to enter the lens.
    const Point margins[] = {{0, 0, 0},      {0.15f, 0, 0}, {-0.15f, 0, 0}, {0, 0.15f, 0},
                             {0, -0.15f, 0}, {0, 0, 0.15f}, {0, 0, -0.15f}};
    NativeCollisionCandidates candidates;
    bool indexed = world.collisionIndexOwner == world.instances.data() &&
                   world.collisionIndexCount == world.instances.size() &&
                   world.collisionIndexModels == world.collisionModels.size();
    const float minX = std::min(target.x, eye.x) - 0.15f, maxX = std::max(target.x, eye.x) + 0.15f;
    const float minY = std::min(target.y, eye.y) - 0.15f, maxY = std::max(target.y, eye.y) + 0.15f;
    if (std::fabs(minX) > 1e8f || std::fabs(maxX) > 1e8f || std::fabs(minY) > 1e8f || std::fabs(maxY) > 1e8f)
        indexed = false;
    if (indexed) {
        const int32_t x0 = int32_t(std::floor(minX / CollisionCellSize));
        const int32_t x1 = int32_t(std::floor(maxX / CollisionCellSize));
        const int32_t y0 = int32_t(std::floor(minY / CollisionCellSize));
        const int32_t y1 = int32_t(std::floor(maxY / CollisionCellSize));
        if (int64_t(x1 - x0 + 1) * int64_t(y1 - y0 + 1) > 4096)
            indexed = false;
        else if (x0 == x1 && y0 == y1)
            candidates = nativeSingleCellCandidates(world, x0, y0);
        else
            candidates.owned = nativeCollisionInstancesForSegment(world, target, eye, x0, x1, y0, y1);
    }
    if (indexed && !world.nativeCollisionSectors.empty()) {
        // # A vertical ground probe usually touches only one or two models in a crowded cell. Reject impossible boxes before resolving native tie order.
        if (surface && !lens && directionWorld.x == 0 && directionWorld.y == 0) {
            const auto& cell = candidates.values();
            std::vector<uint32_t> intersecting;
            intersecting.reserve(cell.size());
            for (uint32_t index : cell) {
                if (index >= world.instances.size())
                    continue;
                const auto& instance = world.instances[index];
                const auto model = world.collisionModels.find(instance.modelId);
                if (model == world.collisionModels.end() || !world.collisionModelEnabled(model->second))
                    continue;
                if (nativeModelBoundsHit(model->second, instance.matrix, target, directionWorld) < 1)
                    intersecting.push_back(index);
            }
            candidates.borrowed = nullptr;
            candidates.owned = std::move(intersecting);
        }
        if (candidates.values().size() > 1) {
            auto ordered = OrderNativeSectorCandidates(world, minX, minY, maxX, maxY, candidates.values());
            candidates.borrowed = nullptr;
            candidates.owned = std::move(ordered);
        }
    }
    const auto& selected = candidates.values();
    const size_t staticCount = indexed ? selected.size() : world.instances.size();
    const auto* scriptWorld = world.scriptEnvironment;
    const size_t scriptCount = includeScriptObjects && scriptWorld ? scriptWorld->objects.size() : 0;
    for (size_t query = 0; query < staticCount + scriptCount; ++query) {
        CNativeCollisionInstance live;
        if (query >= staticCount) {
            const auto& object = scriptWorld->objects[query - staticCount];
            if ((skipVisibleScriptObjects && object.damage.visible) ||
                !ScriptKinematicCollision(*scriptWorld, object, live))
                continue;
        }
        candidateInstance = query >= staticCount ? UINT32_MAX : indexed ? selected[query] : uint32_t(query);
        const auto& instance = query >= staticCount ? live : world.instances[candidateInstance];

        if (query < staticCount && instance.poolHeader == ignoredPoolHeader &&
            instance.poolIndex == ignoredPoolIndex)
            continue;
        if (query < staticCount && scriptWorld &&
            scriptWorld->nativeObjectCollisionRemoved((uint64_t(instance.poolHeader) << 32) |
                                                      instance.poolIndex))
            continue;
        if ((sectorLists != 0xFFFF && !(instance.nativeSectorLists & sectorLists)) ||
            (requireNativeCollision && !instance.nativeUsesCollision))
            continue;
        const bool dummy = instance.poolHeader == 0x2Cu;
        if (dummy ? !dummies : !buildings) {
            continue;
        }
        const auto found = world.collisionModels.find(instance.modelId);
        if (found == world.collisionModels.end())
            continue;
        const auto& model = found->second;
        if (!world.collisionModelEnabled(model))
            continue;
        const auto& matrix = instance.matrix;
        if (nativeModelBoundsHit(model, matrix, target, directionWorld) >= nearest)
            continue;
        for (size_t marginIndex = 0; marginIndex < (lens ? 7u : 1u); ++marginIndex) {
            const auto& margin = margins[marginIndex];
            Point a, b;
            if (!localSegment(instance.matrix, add(target, margin), add(eye, margin), a, b))
                continue;
            const Point direction = sub(b, a);
            if (boxHit(a, direction, model.minimum, model.maximum) >= nearest)
                continue;
            for (const auto& box : model.boxes) {
                const float hit = boxHit(a, direction, box.minimum, box.maximum);
                Point face{0, 0, 1};
                if (normal && hit < nearest) {
                    const auto point = add(a, mul(direction, hit));
                    const float gaps[] = {
                        std::fabs(point.x - box.minimum.x), std::fabs(point.x - box.maximum.x),
                        std::fabs(point.y - box.minimum.y), std::fabs(point.y - box.maximum.y),
                        std::fabs(point.z - box.minimum.z), std::fabs(point.z - box.maximum.z)};
                    const Point faces[] = {{-1, 0, 0}, {1, 0, 0}, {0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}};
                    face = faces[std::min_element(std::begin(gaps), std::end(gaps)) - std::begin(gaps)];
                }
                record(hit, box.surface, face, matrix);
            }
            for (const auto& sphere : model.spheres) {
                const float hit = sphereHit(a, direction, sphere.center, sphere.radius);
                record(hit, sphere.surface,
                       normal && hit < nearest ? sub(add(a, mul(direction, hit)), sphere.center)
                                               : Point{0, 0, 1},
                       matrix);
            }
            if (model.triangles.empty())
                continue;
            const Point segmentMinimum{std::min(a.x, b.x) - .001f, std::min(a.y, b.y) - .001f,
                                       std::min(a.z, b.z) - .001f};
            const Point segmentMaximum{std::max(a.x, b.x) + .001f, std::max(a.y, b.y) + .001f,
                                       std::max(a.z, b.z) + .001f};
            for (const auto& triangle : model.triangles) {
                const auto& v = triangle.vertices;
                if (v[0] >= model.vertices.size() || v[1] >= model.vertices.size() ||
                    v[2] >= model.vertices.size())
                    continue;
                if (triangleOutsideBounds(model.vertices[v[0]], model.vertices[v[1]], model.vertices[v[2]],
                                          segmentMinimum, segmentMaximum))
                    continue;
                const auto& v0 = model.vertices[v[0]];
                const auto& v1 = model.vertices[v[1]];
                const auto& v2 = model.vertices[v[2]];
                if (!world.nativePsp && VcsVuTriangle::rigid(matrix)) {
                    const auto hit =
                        VcsVuTriangle::line(a, b, v0, v1, v2, VcsVuTriangle::plane(v0, v1, v2));
                    if (hit.valid)
                        record(hit.distance, triangle.surface, hit.normal, matrix);
                } else {
                    const float hit = triangleHit(a, direction, v0, v1, v2);
                    record(hit, triangle.surface,
                           normal && hit < nearest ? cross(sub(v1, v0), sub(v2, v0)) : Point{0, 0, 1}, matrix);
                }
            }
        }
    }
    return nearest < 1 ? std::max(0.0f, nearest - (lens ? 0.12f : 0.0f) / distance) : 1;
}

float StoriesCameraVisibility(const CWorld& world, const Point& target, const Point& eye) {
    return traceNativeSegment(world, target, eye, true);
}
float TraceNativeSegment(const CWorld& world, const Point& start, const Point& end) {
    return traceNativeSegment(world, start, end, false);
}
float TraceWeaponScenery(const CWorld& world, const Point& start, const Point& end, bool melee, bool sniper,
                         bool skipVisibleScriptObjects, uint32_t& hitInstance,
                         const std::array<int32_t, 4>* snowmen) {
    return traceNativeSegment(world, start, end, false, nullptr, nullptr, true, true, sniper ? 0x3063 : 0xffff,
                              !sniper, melee || sniper, skipVisibleScriptObjects, true, UINT32_MAX, UINT32_MAX,
                              snowmen, &hitInstance);
}
float TraceNativeSegmentWithoutVisibleScriptObjects(const CWorld& world, const Point& start, const Point& end) {
    return traceNativeSegment(world, start, end, false, nullptr, nullptr, true, true, 0xFFFF, true, false,
                              true);
}
float TraceMeleeScenery(const CWorld& world, const Point& start, const Point& end,
                        bool skipVisibleScriptObjects) {
    return traceNativeSegment(world, start, end, false, nullptr, nullptr, true, true, 0xFFFF, true, true,
                              skipVisibleScriptObjects);
}
float TraceNativeSegmentCategories(const CWorld& world, const Point& start, const Point& end, bool buildings,
                                   bool dummies) {
    return traceNativeSegment(world, start, end, false, nullptr, nullptr, buildings, dummies);
}

float TraceNativeSectorSegment(const CWorld& world, const Point& start, const Point& end,
                               uint16_t sectorLists) {
    return traceNativeSegment(world, start, end, false, nullptr, nullptr, true, true, sectorLists, true, true);
}

bool CameraSphereVisible(const CCamera& camera, const Point& point, float radius, float aspect,
                                  float nearClip, float farClip, const Point& up) {
    if (!camera.initialized || !finite(point) || !finite(camera.eye) || !finite(camera.target) ||
        !std::isfinite(radius) || radius < 0 || !std::isfinite(aspect) || aspect <= 0 ||
        !std::isfinite(nearClip) || !std::isfinite(farClip) || farClip <= nearClip ||
        !std::isfinite(camera.fieldOfView) || camera.fieldOfView <= 0 || camera.fieldOfView >= 180)
        return false;
    const Point direction = sub(camera.target, camera.eye);
    const float distance = length(direction);
    if (distance < 1e-6f)
        return false;
    const Point forward = mul(direction, 1 / distance);
    Point right = cross(forward, up);
    const float rightLength = length(right);
    if (rightLength < 1e-6f)
        return false;
    right = mul(right, 1 / rightLength);
    const Point vertical = cross(right, forward), relative = sub(point, camera.eye);
    const float depth = dot(relative, forward);
    if (depth + radius < nearClip || depth - radius > farClip)
        return false;
    const float verticalTangent = std::tan(camera.fieldOfView * radians * .5f);
    const float horizontalTangent = verticalTangent * aspect;
    // # Native 0x3816F8 tests the sphere against normalized frustum planes. A center outside the image can still intersect the edge of the frustum.
    return std::fabs(dot(relative, right)) - depth * horizontalTangent <=
               radius * std::sqrt(1 + horizontalTangent * horizontalTangent) &&
           std::fabs(dot(relative, vertical)) - depth * verticalTangent <=
               radius * std::sqrt(1 + verticalTangent * verticalTangent);
}

bool CameraScreenCoordinates(const CCamera& camera, const Point& point, float aspect,
                                      std::array<float, 2>& screen, const Point& up) {
    if (!camera.initialized || !finite(point) || !finite(camera.eye) || !finite(camera.target) || !finite(up) ||
        !std::isfinite(aspect) || aspect <= 0 || !std::isfinite(camera.fieldOfView) ||
        camera.fieldOfView <= 0 || camera.fieldOfView >= 180)
        return false;
    const Point direction = sub(camera.target, camera.eye);
    const float distance = length(direction);
    if (distance < 1e-6f)
        return false;
    const Point forward = mul(direction, 1 / distance);
    Point right = cross(forward, up);
    const float rightLength = length(right);
    if (rightLength < 1e-6f)
        return false;
    right = mul(right, 1 / rightLength);
    const Point vertical = cross(right, forward), relative = sub(point, camera.eye);
    const float depth = dot(relative, forward);
    // # Native2F9E70 writes both coordinates as zero when homogeneous W<=0. 040C ignores the clipping result from39FC48, retaining offscreen points.
    if (depth <= 0) {
        screen = {0, 0};
        return true;
    }
    const float tangent = std::tan(camera.fieldOfView * radians * .5f);
    screen = {240.0f + 240.0f * dot(relative, right) / (depth * tangent * aspect),
              136.0f - 136.0f * dot(relative, vertical) / (depth * tangent)};
    return std::isfinite(screen[0]) && std::isfinite(screen[1]);
}

void UpdateScriptCameraFocus(CScriptWorld& world) {
    const auto& focus = world.cameraFocus;
    if (!world.camera.active || !focus.kind || world.camera.cutsceneOwned)
        return;
    if (focus.kind == 3 && (focus.mode == 3 || focus.mode == 14 || focus.mode == 16)) {
        const auto found = world.missionVehicles.find(focus.handle);
        if (found == world.missionVehicles.end() || found->second.deleted ||
            (focus.mode == 16 && world.remoteVehicle != focus.handle)) {
            if (focus.mode == 16) {
                world.camera.active = false;
                world.camera.restoreRequested = true;
                world.camera.transitioning = false;
                world.camera.transitionPending = false;
                world.camera.vehicleUpdated = false;
            }
            world.cameraFocus = {};
            return;
        }
        std::string error;
        VcsVehicleCamera::update(world, error);
        return;
    }
    Point target{};
    if (focus.kind == 1 || (focus.kind == 2 && focus.handle == 0)) {
        target = {world.x, world.y, world.z};
        // # SAFEHOU's fixed camera points at the ped entity origin. world.z is the foot position.
        if (world.extendedAndSaFeatures && focus.mode == 15 && !world.control &&
            world.helpMessage == "CLOTHA" && world.characterOriginOffset) {
            float origin = 0;
            if (world.characterOriginOffset(0, origin) && std::isfinite(origin))
                target.z += origin;
        }
    } else if (focus.kind == 2) {
        const auto found = world.missionCharacters.find(focus.handle);
        if (found == world.missionCharacters.end()) {
            world.cameraFocus = {};
            return;
        }
        target = {found->second.x, found->second.y, found->second.z};
    } else if (focus.kind == 3) {
        const auto found = world.missionVehicles.find(focus.handle);
        if (found == world.missionVehicles.end() || found->second.deleted) {
            world.cameraFocus = {};
            return;
        }
        target = {found->second.x, found->second.y, found->second.z};
    } else
        return;
    world.camera.targetX = target.x;
    world.camera.targetY = target.y;
    world.camera.targetZ = target.z;
    world.camera.targetSet = true;
}

std::array<float, 3> SampleCameraShake(CScriptWorld& environment) {
    auto& shake = environment.cameraShake;
    if (shake.sampled && shake.sampledAt == environment.gameMilliseconds)
        return shake.offset;
    shake.sampled = true;
    shake.sampledAt = environment.gameMilliseconds;
    const float elapsed = float(uint32_t(environment.gameMilliseconds - shake.startedAt));
    const float strength = std::clamp(shake.strength - elapsed * 0.00028f, 0.0f, 2.0f);
    // # SLUS 0x408058 is the same Park-Miller stream used by native SCM random commands. The camera takes one sample and consumes three low nibbles.
    const uint32_t random = environment.nextNativeRandom();
    shake.randomState = int32_t(random); // Retained archive/debug mirror.
    const float scale = strength * 0.1f;
    for (unsigned axis = 0; axis < 3; ++axis)
        shake.offset[axis] = float(int((random >> (axis * 4)) & 15) - 7) * scale;
    return shake.offset;
}

bool ShakeCameraAt(CScriptWorld& environment, const Point& position, float strength) {
    if (!finite(position) || !std::isfinite(strength) || strength < 0 || !environment.activeCameraVectors)
        return false;
    std::array<float, 3> source{}, target{};
    if (!environment.activeCameraVectors(source, target))
        return false;
    const Point lens{source[0], source[1], source[2]};
    if (!finite(lens))
        return false;
    // # CCamera::CamShake (0x376A28) attenuates both the decayed comparison and the new request, using the active lens rather than the player's root.
    const float distance = std::clamp(length(sub(lens, position)), 0.0f, 100.0f);
    const float factor = 1.0f - distance * .01f;
    auto& shake = environment.cameraShake;
    const float elapsed = float(uint32_t(environment.gameMilliseconds - shake.startedAt));
    const float previous = std::clamp((shake.strength - elapsed * .001f) * factor, 0.0f, 2.0f);
    const float requested = strength * factor;
    if (previous < requested) {
        shake.strength = requested;
        shake.startedAt = environment.gameMilliseconds;
        shake.sampled = false;
    }
    return true;
}

void ApplyScriptViewEffects(CCamera& camera, CScriptWorld& world) {
    if (!camera.initialized)
        return;
    const auto focus = world.cameraLookAt;
    Point target{};
    bool known = false;
    if (focus.kind == 1) {
        target = {world.x, world.y, world.z + 1};
        known = world.health > 0;
    } else if (focus.kind == 2) {
        const auto found = world.missionCharacters.find(focus.handle);
        if (found != world.missionCharacters.end() && found->second.alive) {
            target = {found->second.x, found->second.y, found->second.z + 1};
            known = true;
        }
    } else if (focus.kind == 3) {
        const auto found = world.missionVehicles.find(focus.handle);
        if (found != world.missionVehicles.end() && !found->second.deleted) {
            target = {found->second.x, found->second.y, found->second.z};
            known = true;
        }
    }
    if (known) {
        camera.target = target;
        camera.aimLocked = false;
    } else if (focus.kind)
        world.cameraLookAt = {};
    // # Script flags and timing follow the native camera. The host applies a bounded view perturbation rather than emulating the PS2 blur framebuffer.
    const float time = float(world.gameMilliseconds % 600000u) * .001f;
    const float sway = float(world.drunkCameraIntensity) / 255.0f * .16f;
    float visual = 0;
    if (world.drunkVisualIntensity && world.drunkVisualPeriod)
        visual = std::sin(float(uint32_t(world.gameMilliseconds - world.drunkVisualStartedAt) %
                                world.drunkVisualPeriod) *
                          6.283185307f / float(world.drunkVisualPeriod)) *
                 std::min(.3f, world.drunkVisualAmplitude * .02f);
    const auto forward = sub(camera.target, camera.eye);
    const float horizontal = std::hypot(forward.x, forward.y);
    if (horizontal > .0001f) {
        const Point right{forward.y / horizontal, -forward.x / horizontal, 0};
        const auto displacement =
            add(mul(right, std::sin(time * 1.7f) * sway + visual), {0, 0, std::sin(time * 1.13f) * sway * .5f});
        camera.target = add(camera.target, displacement);
    }
    if (known) {
        const auto direction = sub(camera.target, camera.eye);
        camera.yaw = std::atan2(direction.y, direction.x) * 57.295779513f;
        camera.pitch = std::atan2(direction.z, std::hypot(direction.x, direction.y)) * 57.295779513f;
    }
}

namespace {
CSpeedCamera sampleVehicleSpeedCamera(bool vcs, int vehicleType, float nativeSpeed, bool eligible,
                                      uint32_t random) {
    CSpeedCamera effects;
    if (!eligible || !std::isfinite(nativeSpeed) || nativeSpeed <= .65f)
        return effects;
    if (vehicleType != 0 && vehicleType != 2 && vehicleType != 6 && vehicleType != 8 && vehicleType != 9)
        return effects;
    // # SLUS_215.90 0x37E084. Blur starts at 75.
    const float alpha = (std::max(1.0f, nativeSpeed) - .65f) / (1.0f - .65f) * 75.0f;
    effects.blur = uint8_t(std::min(alpha, 255.0f));
    effects.historyOpacity = effects.blur;
    if (vehicleType != 6) {
        const float scale = (nativeSpeed - .65f) / (1.0f - .65f) / 200.0f;
        effects.shake = {float(int(random & 15) - 7) * scale, float(int((random >> 4) & 15) - 7) * scale,
                         float(int((random >> 8) & 15) - 7) * scale};
    }
    return effects;
}

void updateVehicleSpeedCamera(CCamera& camera, CScriptWorld& environment, bool vcs, int vehicleType,
                              float nativeSpeed, bool eligible, float seconds = 1.f / 30) {
    auto effects = sampleVehicleSpeedCamera(vcs, vehicleType, nativeSpeed, eligible, 0);
    const auto& previous = camera.speedEffects;
    const float frames = std::clamp(seconds, .001f, .1f) * 30.f;
    if (effects.shake.x != 0) {
        // # Hold the camera displacement between 30 Hz samples. A high refresh rate must not advance the shared gameplay RNG once per display frame.
        constexpr unsigned period = 12000;
        unsigned phase = previous.shakePhase;
        if (phase < period && phase)
            effects.shake = previous.shake;
        else {
            uint32_t random = 0;
            do {
                random = environment.nextNativeRandom();
                phase = phase >= period ? phase - period : 0;
            } while (phase >= period);
            effects.shake = sampleVehicleSpeedCamera(vcs, vehicleType, nativeSpeed, eligible, random).shake;
        }
        effects.shakePhase = uint16_t(phase + unsigned(std::lround(frames * period)));
    }
    if (effects.blur) {
        // # Match the mean age of the retail blended frame at other frame rates. A fully opaque feedback frame would freeze all subsequent frames.
        const float weight = float(std::min<uint8_t>(effects.blur, 254));
        effects.historyOpacity =
            uint8_t(std::min(254l, std::lround(255.f * weight / (weight + (255.f - weight) * frames))));
    }
    camera.speedEffects = effects;
}

Point vehicleCameraWorldVelocity(const CVehicle& vehicle, float yaw, float verticalSpeed) {
    const float heading = yaw * radians;
    return {std::cos(heading) * vehicle.speed - std::sin(heading) * vehicle.lateralSpeed,
            std::sin(heading) * vehicle.speed + std::cos(heading) * vehicle.lateralSpeed, verticalSpeed};
}
VcsPspCameraMath::Vector pspCameraNativeVelocity(Point velocity) {
    return VcsPspCameraMath::vector(velocity.x / 50, velocity.y / 50, velocity.z / 50);
}
}

CSpeedCamera GetVehicleSpeedCamera(bool vcs, int vehicleType, float speed, bool eligible, uint32_t random) {
    return sampleVehicleSpeedCamera(vcs, vehicleType, speed / 50, eligible, random);
}

void UpdateSpeedCamera(CCamera& camera, CScriptWorld& environment, bool vcs, int vehicleType, float speed,
                       bool eligible) {
    updateVehicleSpeedCamera(camera, environment, vcs, vehicleType, speed / 50, eligible);
}

void ApplySpeedCamera(CCamera& camera) {
    camera.eye = add(camera.eye, camera.speedEffects.shake);
    const auto targetShift = add(camera.speedEffects.shake, camera.speedEffects.aimShift);
    camera.target = add(camera.target, targetShift);
    if (camera.aimLocked)
        camera.aimTarget = add(camera.aimTarget, targetShift);
}

void ResetVehicleSpeedCamera(CCamera& camera) {
    camera.speedEffects = {};
}

float AdvancedSprintCameraRoll(const CGame& runtime, const CCamera& camera, const CScriptWorld& environment) {
    if (!runtime.advancedSaAnimations() || runtime.occupiedVehicle >= 0 ||
        runtime.vehicleAction != eVehicleAction::None || !runtime.grounded || runtime.jumpLaunching ||
        runtime.playerWater.active || runtime.extendedMovement.crouched || runtime.extendedMovement.busy() ||
        runtime.playerTurn.active() || !runtime.playerControl ||
        runtime.debugMovement != eDebugMovement::Walking || runtime.playerRagdoll.active ||
        runtime.wastedActive || runtime.busted || runtime.health <= 0 || runtime.playerAiming ||
        runtime.playerReaction.active() || runtime.paused || runtime.pauseMenu || camera.vehicleCameraActive ||
        camera.aimLocked || camera.manualAimActive || camera.freeAimActive || camera.idle.controller.active ||
        environment.camera.active || environment.cutscene.playing || environment.widescreen ||
        !environment.control)
        return 0.0f;
    if (!std::isfinite(runtime.playerLocomotionPhase) || !std::isfinite(runtime.movementSpeed) ||
        !std::isfinite(runtime.playerSprintBlend))
        return 0.0f;
    const float weight = std::clamp(runtime.playerSprintBlend, 0.0f, 1.0f);
    if (weight <= 0.0f || runtime.movementSpeed <= .1f)
        return 0.0f;
    const float phase = runtime.playerLocomotionPhase * 6.28318530718f;
    return weight * (.60f * std::sin(phase) + .10f * std::sin(phase * 3.0f));
}

void ApplyCameraShake(CCamera& camera, CScriptWorld& environment) {
    if (!camera.initialized)
        return;
    const auto offset = SampleCameraShake(environment);
    camera.eye.x += offset[0];
    camera.eye.y += offset[1];
    camera.eye.z += offset[2];
    camera.target.x += offset[0];
    camera.target.y += offset[1];
    camera.target.z += offset[2];
    if (camera.aimLocked) {
        camera.aimTarget.x += offset[0];
        camera.aimTarget.y += offset[1];
        camera.aimTarget.z += offset[2];
    }
}

int32_t WeaponManualAimMode(int32_t nativeWeapon) {
    switch (nativeWeapon) {
    case 30:
    case 31:
        return 7;
    case 32:
        return 8;
    case 38:
        return 46;
    case 39:
        return 47;
    default:
        return 0;
    }
}

bool PlayerSeatedDriveByVehicle(const CScriptWorld& environment, int32_t nativeWeapon,
                                std::array<float, 16>* matrix) {
    if ((!environment.playerSeatedDriveByEnabled && !environment.manualAim.seatedActive) ||
        !environment.inVehicle || environment.playerPassengerSeat < 0 || environment.playerVehicleTransition ||
        environment.activeVcsCharacterAttachment(0) || nativeWeapon < 24 || nativeWeapon > 27)
        return false;
    const int32_t handle = environment.occupiedMissionVehicle;
    const auto found = environment.missionVehicles.find(handle);
    if (found == environment.missionVehicles.end() || found->second.deleted || found->second.driver == 0 ||
        found->second.spawnedSlot < 0)
        return false;
    if (environment.vehiclePassengerCapacity) {
        const int32_t capacity = environment.vehiclePassengerCapacity(handle);
        if (capacity < 0 || environment.playerPassengerSeat >= capacity)
            return false;
    }
    if (matrix &&
        (!environment.vehicleWorldMatrix || !environment.vehicleWorldMatrix(handle, *matrix) ||
         !std::all_of(matrix->begin(), matrix->end(), [](float value) { return std::isfinite(value); })))
        return false;
    return true;
}

Point SeatedDriveByLocalTarget(const CScriptWorld& environment, const std::array<float, 16>& matrix,
                               bool manualActive) {
    if ((!environment.manualAim.seatedActive && (!manualActive || !environment.manualAim.initialized)) ||
        environment.manualAim.resetRequested) {
        if (environment.manualAim.resetRequested)
            return {0, 1, 0};
        return {environment.playerPassengerSeat == 1 || environment.playerPassengerSeat == 3 ? -1.0f : 1.0f, 0,
                0};
    }
    const auto& target = environment.manualAim.target;
    const Point delta{target[0] - matrix[12], target[1] - matrix[13], target[2] - matrix[14]};
    return {delta.x * matrix[0] + delta.y * matrix[1] + delta.z * matrix[2],
            delta.x * matrix[4] + delta.y * matrix[5] + delta.z * matrix[6],
            delta.x * matrix[8] + delta.y * matrix[9] + delta.z * matrix[10]};
}

bool UpdateManualAimCamera(CCamera& camera, CScriptWorld& environment, const Point& player, float heading,
                           const CManualAimInput& input, const CWorld& world) {
    const bool wasActive = camera.manualAimActive;
    camera.manualAimActive = false;
    camera.manualAimMode = 0;
    camera.manualAimHit = false;
    camera.fieldOfView = 70;
    auto& aim = environment.manualAim;
    const bool attached = environment.activeVcsCharacterAttachment(0);
    if (aim.seatedActive &&
        (!environment.inVehicle || environment.playerPassengerSeat < 0 ||
         environment.playerVehicleTransition || attached || input.nativeWeapon < 24 ||
         input.nativeWeapon > 27 || environment.health <= 0 || environment.playerArrested)) {
        aim.seatedActive = false;
        aim.initialized = false;
    }
    if (aim.seatedActive) {
        const auto vehicle = environment.missionVehicles.find(environment.occupiedMissionVehicle);
        if (vehicle == environment.missionVehicles.end() || vehicle->second.deleted ||
            vehicle->second.driver == 0) {
            aim.seatedActive = false;
            aim.initialized = false;
        }
    }
    std::array<float, 16> vehicleFrame{};
    const bool seated = PlayerSeatedDriveByVehicle(environment, input.nativeWeapon, &vehicleFrame) &&
                        std::isfinite(input.weaponRange) && input.weaponRange > 0;
    const auto initializeSeatedTarget = [&]() {
        const bool forward = aim.resetRequested;
        const bool left = environment.playerPassengerSeat == 1 || environment.playerPassengerSeat == 3;
        const size_t column = forward ? 4 : 0;
        const float range = input.weaponRange * (forward || !left ? 1.0f : -1.0f);
        const Point target{vehicleFrame[12] + vehicleFrame[column] * range,
                           vehicleFrame[13] + vehicleFrame[column + 1] * range,
                           vehicleFrame[14] + vehicleFrame[column + 2] * range};
        const auto direction = sub(target, input.head);
        aim.target = {target.x, target.y, target.z};
        aim.yaw = std::atan2(direction.y, direction.x) / radians;
        aim.pitch = std::atan2(direction.z, std::hypot(direction.x, direction.y)) / radians;
    };
    if (seated && !aim.seatedActive && environment.health > 0 && !environment.playerArrested &&
        input.headValid && finite(input.head)) {
        initializeSeatedTarget();
        aim.seatedActive = true;
        aim.initialized = true;
        aim.fieldOfView = 70;
    }
    const int mode = seated               ? 11
                     : attached           ? 45
                     : aim.forced         ? aim.mode
                     : input.weaponMode   ? input.weaponMode
                     : input.cameraAiming ? 46
                                          : aim.mode;
    if ((!aim.forced && !attached && !seated && !input.cameraAiming && !input.weaponMode) || input.suspended ||
        (environment.inVehicle && !seated) || environment.health <= 0 || environment.playerArrested ||
        environment.cutscene.playing || environment.camera.active || !finite(player) || !std::isfinite(heading))
        return false;
    if (mode != 7 && mode != 8 && mode != 11 && mode != 45 && mode != 46 && mode != 47)
        return false;
    if (!input.headValid || !finite(input.head))
        return false;
    if (!wasActive && !seated && input.weaponMode && !aim.forced && !attached)
        aim.initialized = false;
    bool resetApplied = false;
    if (!aim.initialized || aim.resetRequested) {
        if (seated) {
            if (aim.resetRequested)
                initializeSeatedTarget();
            resetApplied = aim.resetRequested;
        } else {
            aim.yaw = !aim.resetRequested && input.look.freeAim && camera.initialized ? camera.yaw : heading;
            aim.pitch = !aim.resetRequested && input.look.freeAim && camera.initialized ? -camera.pitch : 0;
            resetApplied = aim.resetRequested;
        }
        aim.fieldOfView = 70;
        aim.initialized = true;
    }
    const float step = environment.nativeScriptTimeStep;
    if (!std::isfinite(step) || step < 0)
        return false;
    float pitchUp = 85, pitchDown = 85;
    if (attached) {
        const auto& limits = environment.playerAttachedPitchLimits;
        if (limits[0] != 0 || limits[1] != 0) {
            pitchUp = limits[0] / radians;
            pitchDown = limits[1] / radians;
        } else {
            pitchUp = 60;
            pitchDown = 30.5f;
        }
    }
    if (input.controlEnabled) {
        const float sensitivity = 0.8f * step * (aim.fieldOfView / 70.0f);
        const float horizontalScale = (mode == 11 || mode == 45) ? environment.weaponAimPadParameters[0] : 1.0f;
        aim.yaw = std::remainder(aim.yaw + float(int(input.look.right) - int(input.look.left)) * sensitivity *
                                               horizontalScale,
                                 360.0f);
        aim.pitch += float(int(input.look.up) - int(input.look.down)) * sensitivity;
        if (std::isfinite(input.look.yawDelta))
            aim.yaw = std::remainder(
                aim.yaw + std::clamp(input.look.yawDelta, -360.0f, 360.0f) * (aim.fieldOfView / 70.0f), 360.0f);
        if (std::isfinite(input.look.pitchDelta))
            aim.pitch -= std::clamp(input.look.pitchDelta, -180.0f, 180.0f) * (aim.fieldOfView / 70.0f);
        {
            if (mode == 7 || mode == 46 || mode == 47) {
                const float pressureStep = step * 255.0f;
                const float denominator = pressureStep + 10000.0f;
                if (input.zoomOut)
                    aim.fieldOfView = (aim.fieldOfView * 0.0001f) * denominator;
                else if (input.zoomIn)
                    aim.fieldOfView /= denominator * 0.0001f;
            }
        }
    }
    // # Native 0x298270 tests the upper bound first and then the negated lower bound. Keeping that order also defines reversed script limits safely.
    if (aim.pitch > pitchUp)
        aim.pitch = pitchUp;
    else if (aim.pitch < -pitchDown)
        aim.pitch = -pitchDown;
    {
        aim.fieldOfView = mode == 7 || mode == 46 || mode == 47
                              ? std::clamp(aim.fieldOfView, mode == 46 ? 4.8f : 15.0f, 70.0f)
                              : 70.0f;
    }
    const float yaw = aim.yaw * radians, pitch = aim.pitch * radians;
    const Point forward{std::cos(yaw) * std::cos(pitch), std::sin(yaw) * std::cos(pitch), std::sin(pitch)};
    Point eye = input.head;
    if (mode == 11 && !input.firstPerson) {
        // Shoulder view follows the authored pose rather than accumulating the
        // previous camera displacement. Its head/torso anchors also follow crouch.
        const Point anchor = input.shoulderValid && finite(input.shoulder) ? input.shoulder
                             : input.torsoValid && finite(input.torso)     ? input.torso
                                                                           : input.head;
        const Point right{std::sin(yaw), -std::cos(yaw), 0};
        eye = add(anchor, add(mul(forward, -0.65f),
                              add(mul(right, input.shoulderValid ? 0.1f : 0.35f), {0, 0, 0.22f})));
        const float clear = StoriesCameraVisibility(world, input.head, eye);
        eye = add(input.head, mul(sub(eye, input.head), clear));
    }
    const Point rayEnd = add(eye, mul(forward, 1000.0f));
    const float hit = TraceNativeSegment(world, eye, rayEnd);
    const Point target = add(eye, mul(sub(rayEnd, eye), hit));
    if (!finite(eye) || !finite(target))
        return false;
    aim.eye = {eye.x, eye.y, eye.z};
    aim.target = {target.x, target.y, target.z};
    if (resetApplied)
        aim.resetRequested = false;
    if (seated)
        aim.mode = 11;
    camera.initialized = true;
    camera.manualAimActive = true;
    camera.manualAimMode = mode;
    camera.firstPersonOnFoot = input.firstPerson && !seated;
    camera.manualAimHit = hit < 1;
    camera.manualAimHitPoint = target;
    camera.eye = eye;
    camera.target = target;
    camera.yaw = aim.yaw;
    camera.pitch = -aim.pitch;
    camera.fieldOfView = aim.fieldOfView;
    camera.aimLocked = false;
    camera.freeAimActive = false;
    camera.vehicleCameraActive = false;
    camera.vehicleController.initialized = false;
    return true;
}

bool FirstPersonAllowed(const CGame& runtime, const CScriptWorld& world) {
    return runtime.firstPersonMode && runtime.playerControl && runtime.health > 0 && !runtime.wastedActive &&
           !runtime.busted && !runtime.playerRestart.active() &&
           runtime.vehicleAction == eVehicleAction::None && !runtime.vehicleExitPose.active &&
           !runtime.playerRagdoll.active && !runtime.playerRagdoll.requested && world.control &&
           world.cameraControlEnabled && !world.camera.active && !world.cameraLookAt.kind &&
           !world.cutscene.playing && !world.widescreen && !world.playerCutsceneSafe && world.playerVisible &&
           world.remoteVehicle < 0 && world.remoteControl.vehicle < 0 && world.playerAttachedVehicle < 0 &&
           !world.activeVcsCharacterAttachment(0);
}

CVector FirstPersonEye(const CGame& runtime, const Point& player, float bodyHeading) {
    // # Bone queries can still carry the previous position for one frame after a teleport.
    if (runtime.playerHeadValid && finite(runtime.playerHead) &&
        length(sub(runtime.playerHead, player)) < 2.6f) {
        // # The native head pivot sits behind the face. Keep the lens ahead of the shirt collar in body space even when the player looks straight down.
        const float angle = std::isfinite(bodyHeading) ? bodyHeading * radians : 0;
        return add(runtime.playerHead, {.11f * std::cos(angle), .11f * std::sin(angle), .05f});
    }
    const float height = runtime.playerWater.active ? .45f : runtime.extendedMovement.crouched ? .96f : 1.62f;
    return add(player, {0, 0, height});
}

void UpdateFirstPersonCamera(CCamera& camera, const CGame& runtime, const Point& player, float heading,
                             const CCameraInput& input, float seconds) {
    if (!finite(player) || !std::isfinite(heading) || !std::isfinite(seconds) || seconds <= 0)
        return;
    if (!camera.initialized)
        ResetStoriesCamera(camera, player, heading);
    if (!camera.firstPersonOnFoot) {
        camera.yaw = heading;
        camera.pitch = 0;
    }
    const auto eye = FirstPersonEye(runtime, player, heading);
    auto look = input;
    look.refocus = false;
    const auto moved = MoveGameCamera(camera.yaw, camera.pitch, heading, look, seconds);
    camera.yaw = moved.yaw;
    camera.pitch = moved.pitch;
    if (input.refocus) {
        camera.yaw = heading;
        camera.pitch = 0;
    }
    if (camera.aimLocked && finite(camera.aimTarget)) {
        const auto delta = sub(camera.aimTarget, eye);
        const float horizontal = std::hypot(delta.x, delta.y);
        if (horizontal > .001f) {
            camera.yaw = std::atan2(delta.y, delta.x) / radians;
            camera.pitch = -std::atan2(delta.z, horizontal) / radians;
        }
    }
    const float yaw = camera.yaw * radians, pitch = -camera.pitch * radians;
    camera.eye = camera.stringEye = eye;
    camera.target =
        add(eye, {std::cos(yaw) * std::cos(pitch), std::sin(yaw) * std::cos(pitch), std::sin(pitch)});
    camera.firstPersonOnFoot = true;
    camera.distance = 0;
    camera.fieldOfView = runtime.firstPersonFieldOfView;
    camera.refocusing = false;
    camera.nativeLockActive = camera.nativeFollowPedActive = false;
    camera.vehicleCameraActive = camera.vehicleController.initialized = false;
}

bool UpdateFreeAimCamera(CCamera& camera, const Point& player, const Point& anchor, float heading,
                         const CCameraInput& input, float seconds, float range, const CWorld& world,
                         const Point* firstPersonEye) {
    if (!finite(player) || !finite(anchor) || !std::isfinite(heading) || !std::isfinite(seconds) ||
        seconds <= 0 || !std::isfinite(range) || range <= 0)
        return false;
    if (!camera.initialized)
        ResetStoriesCamera(camera, player, heading);
    const float dt = std::min(seconds, .1f);
    const float mouseYaw = std::isfinite(input.yawDelta) ? std::clamp(input.yawDelta, -360.0f, 360.0f) : 0;
    const float mousePitch =
        std::isfinite(input.pitchDelta) ? std::clamp(input.pitchDelta, -180.0f, 180.0f) : 0;
    camera.yaw =
        std::remainder(camera.yaw - float(int(input.right) - int(input.left)) * 105.0f * dt + mouseYaw, 360.0f);
    camera.pitch = std::clamp(camera.pitch - float(int(input.up) - int(input.down)) * 63.0f * dt + mousePitch,
                              -85.0f, 85.0f);
    const float yaw = camera.yaw * radians, pitch = -camera.pitch * radians;
    const Point forward{std::cos(yaw) * std::cos(pitch), std::sin(yaw) * std::cos(pitch), std::sin(pitch)};
    const Point right{std::sin(yaw), -std::cos(yaw), 0};
    const Point pivot = add(anchor, add(mul(right, .48f), {0, 0, .18f}));
    const Point desired = sub(pivot, mul(forward, 2.35f));
    if (firstPersonEye)
        camera.eye = *firstPersonEye;
    else {
        const float clear = StoriesCameraVisibility(world, anchor, desired);
        camera.eye = add(anchor, mul(sub(desired, anchor), clear));
    }
    camera.firstPersonOnFoot = firstPersonEye != nullptr;
    camera.stringEye = camera.eye;
    camera.target = add(camera.eye, mul(forward, std::clamp(range + 3.0f, 4.0f, 2000.0f)));
    camera.distance = length(sub(camera.eye, pivot));
    camera.fieldOfView = 55;
    camera.aimLocked = false;
    camera.nativeLockActive = false;
    camera.refocusing = false;
    camera.manualAimActive = false;
    camera.manualAimMode = 0;
    camera.freeAimActive = true;
    camera.vehicleCameraActive = false;
    camera.vehicleController.initialized = false;
    return finite(camera.eye) && finite(camera.target);
}

namespace {
struct VehicleCameraSettings {
    float targetHeight, distanceOffset, heightSubtract, minimumLength, historyDistance;
    float alphaRetention, maximumAlphaStep, unused, betaRetention, maximumAngleSpeed;
    float velocityTurn, maximumBetaStep, inputMultiplier, maximumAlpha, minimumAlpha;
};

// # SLUS_215.90 0x487BE8; row order is the native order, including the jet ski row.
constexpr VehicleCameraSettings vehicleCameraSettings[] = {
    {1.3f, 1, .4f, 10, 15, .5f, 1, 1, .85f, .2f, .075f, .05f, .8f, .78539819f, 1.553343f},
    {1.3f, 1, .4f, 10, 15, .5f, 1, 1, .85f, .2f, .075f, .05f, .8f, -.18f, .7f},
    {1.1f, 1, .1f, 10, 11, .5f, 1, 1, .85f, .2f, .075f, .05f, .75f, .78539819f, 1.553343f},
    {1.1f, 1, .2f, 10, 15, .05f, .05f, 0, .9f, .05f, .01f, .05f, 1, 0, 1.52f},
    {1.1f, 3.5f, .2f, 10, 25, .5f, 1, 1, .75f, .1f, .005f, .2f, 1, 1.553343f, 1.553343f},
    {.9f, 1, .1f, 10, 15, .5f, 1, 0, .9f, .05f, .005f, .05f, 1, .34906587f, 1.2217306f},
    {.9f, 1, .1f, 10, 15, .5f, 1, 0, .06f, .62f, .071f, .05f, 1, .34906587f, 1.2217306f},
    {1.1f, 1, .2f, 10, 5, .5f, 1, 1, .75f, .1f, .005f, .2f, 1, .78539819f, 1.553343f},
    {1.1f, 1, .2f, 10, 5, .5f, 1, 1, .75f, .1f, .005f, .2f, 1, .34906587f, 1.2217306f}};
constexpr float vehicleZoomOffsets[3][5] = {
    {-1, -.2f, -3.2f, .05f, -2.41f}, {2, 2.2f, 1.65f, 2.9f, 6.49f}, {6, 6, 15.9f, 15.9f, 15}};
constexpr float vehicleZoomAlpha[3][5] = {
    {.12f, .08f, .15f, .08f, .08f}, {.1f, .08f, .3f, .08f, .08f}, {.065f, .05f, .15f, .06f, .08f}};

Point unit(Point value, Point fallback = {0, 0, 1}) {
    const float magnitude = length(value);
    return magnitude > 1e-6f ? mul(value, 1 / magnitude) : fallback;
}
unsigned vehicleCameraAppearance(const CVehicleDefinition& definition) {
    return unsigned(std::clamp(definition.appearanceClass(), 1, 5));
}
unsigned vehicleCameraRow(const CVehicleDefinition& definition, bool psp) {
    const int32_t model = int32_t(definition.modelId);
    {
        if (model == -943 || model == -984)
            return 7;
        if (model == -972 || model == -971)
            return 8;
        if (definition.nativeType == 6 || model == 230)
            return 2;
        if (definition.nativeType == 1)
            return 5;
        if (model == 194 && !psp)
            return 1; // This additional chase row exists only on PS2.
        if (definition.nativeType == 2)
            return 6;
        return 0;
    }
}
Point vehicleFramePoint(const std::array<float, 16>& frame, Point local) {
    return {frame[12] + frame[0] * local.x + frame[4] * local.y + frame[8] * local.z,
            frame[13] + frame[1] * local.x + frame[5] * local.y + frame[9] * local.z,
            frame[14] + frame[2] * local.x + frame[6] * local.y + frame[10] * local.z};
}
Point vehicleCameraDirection(float yaw, float pitch) {
    const float beta = yaw * radians, alpha = pitch * radians;
    return {std::cos(alpha) * std::cos(beta), std::cos(alpha) * std::sin(beta), -std::sin(alpha)};
}
void vehicleCameraFinish(CCamera& camera, Point eye, Point target, Point up, float fov) {
    camera.eye = eye;
    camera.target = target;
    camera.vehicleUp = unit(up);
    const Point front = unit(sub(target, eye), {1, 0, 0});
    camera.yaw = std::atan2(front.y, front.x) / radians;
    camera.pitch = -std::asin(std::clamp(front.z, -1.0f, 1.0f)) / radians;
    // # Keep the native horizontal lens until the host builds its projection. Converting here also applied the PS2 widescreen crop a second time.
    camera.fieldOfView = fov;
    camera.vehicleCameraActive = true;
    camera.initialized = true;
    camera.aimLocked = false;
    camera.nativeLockActive = false;
    camera.refocusing = false;
}

bool wallRideCamera(CCamera& camera, const CVehicle& vehicle, const CTrafficActor& actor,
                    const CVehicleCameraInput& input, const std::array<float, 16>& frame, float yawDelta,
                    float pitchDelta, float dt, const CWorld& world) {
    const auto& wall = vehicle.riderWall;
    auto& state = camera.vehicleController;
    const bool entering = !state.followingWall;
    const float climb = std::clamp(frame[6], 0.f, 1.f);
    const Point outward =
        unit({wall.normal.x, wall.normal.y, 0}, mul(vehicleCameraDirection(actor.yaw, 0), -1));
    const Point across = {-outward.y, outward.x, 0};
    const Point up = unit({frame[8], frame[9], frame[10]});
    const Point centre = {frame[12], frame[13], frame[14]};
    Point target = add(centre, mul(up, .53f));
    target.z += climb * std::clamp(wall.speed * .047f, -.65f, 1.05f);

    // # Keep the building vertical on screen. Even a side look must stay outside the facade.
    const float turn = yawDelta + float(int(input.look.left) - int(input.look.right)) * 100 * dt;
    const float tilt = pitchDelta + float(int(input.look.down) - int(input.look.up)) * 70 * dt;
    if (entering || input.look.refocus) {
        state.wallOrbit = state.wallTilt = state.manualSeconds = 0;
        state.wallElevation = -7.f;
    } else if (turn != 0 || tilt != 0) {
        state.manualSeconds = .75f;
        state.wallOrbit = std::clamp(state.wallOrbit + turn, -68.f, 68.f);
        state.wallTilt = std::clamp(state.wallTilt + tilt, -18.f, 25.f);
    } else {
        state.manualSeconds = std::max(0.f, state.manualSeconds - dt);
        if (state.manualSeconds == 0) {
            state.wallOrbit *= std::exp(-6.f * dt);
            state.wallTilt *= std::exp(-6.f * dt);
        }
    }
    const float orbit = (input.lookLeft && !input.lookRight   ? 65.f
                         : input.lookRight && !input.lookLeft ? -65.f
                                                              : state.wallOrbit) *
                        radians;
    const Point side = add(mul(outward, std::cos(orbit)), mul(across, std::sin(orbit)));
    const float lead = input.lookBehind ? -47.f : wall.speed < -.5f ? -30.f : 49.f;
    const float wanted = -7.f + climb * lead - state.wallTilt;
    state.wallElevation += (wanted - state.wallElevation) * (1 - std::exp(-10.f * dt));
    const float angle = state.wallElevation * radians;
    const float radius = camera.vehicleMode == 1 ? 3.8f : camera.vehicleMode == 3 ? 7.8f : 5.4f;
    Point desired = add(target, mul(side, radius * std::cos(angle)));
    desired.z = std::max(wall.base.z + .55f, target.z - radius * std::sin(angle));
    if (wall.cresting)
        desired.z = std::max(desired.z, wall.roofZ + .65f);

    const float requested = length(sub(desired, target));
    const float visible = StoriesCameraVisibility(world, target, desired);
    const float safe = std::max(.03f, requested * visible);
    camera.distance =
        entering || safe < camera.distance ? safe : safe + (camera.distance - safe) * std::exp(-6.f * dt);
    camera.requestedDistance = requested;
    camera.stringEye = desired;
    const Point eye = add(target, mul(unit(sub(desired, target), outward), camera.distance));
    state.fieldOfView = VcsFollowVehicleFov(state.fieldOfView, vehicle.nativeDefinition.nativeType,
                                            std::fabs(wall.speed) / 50.f, dt * 50.f, world.nativePsp);
    vehicleCameraFinish(camera, eye, target, {0, 0, 1}, state.fieldOfView);
    camera.vehicleNearClip = std::clamp(camera.distance - .3f, .05f, .45f);
    state.followingWall = true;
    state.lastPosition = actor.position;
    state.lastHeading = actor.yaw;
    return finite(camera.eye) && finite(camera.target);
}

bool vehicleCinematicCamera(CCamera& camera, const CVehicle& vehicle, const CTrafficActor& actor,
                            const CVehicleCameraInput& input, const std::array<float, 16>& frame, float seconds,
                            const CWorld& world) {
    auto& state = camera.vehicleController;
    if (input.lookBehind || input.lookLeft || input.lookRight || input.look.refocus || input.look.up ||
        input.look.down || input.look.left || input.look.right ||
        (std::isfinite(input.look.yawDelta) && input.look.yawDelta != 0) ||
        (std::isfinite(input.look.pitchDelta) && input.look.pitchDelta != 0)) {
        state.cinematicMode = -1;
        return false;
    }
    const Point forward = unit({frame[4], frame[5], frame[6]}, {1, 0, 0});
    const Point right = unit({frame[0], frame[1], frame[2]}, {0, -1, 0});
    const auto& definition = vehicle.nativeDefinition;
    const Point target = add(actor.position, {0, 0, .6f});
    const bool water = definition.domain == eVehicleDomain::Water;
    const bool air = definition.domain == eVehicleDomain::Air;
    const Point travel = unit({forward.x * vehicle.speed + right.x * vehicle.lateralSpeed,
                               forward.y * vehicle.speed + right.y * vehicle.lateralSpeed, 0},
                              {1, 0, 0});
    const Point travelRight{travel.y, -travel.x, 0};
    const float distance = length(sub(state.cinematicEye, target));
    state.cinematicSeconds += seconds;
    bool expired = state.cinematicMode < 0;
    if (state.cinematicMode == 0)
        expired = state.cinematicSeconds > 5;
    if (state.cinematicMode == 6)
        expired = state.cinematicSeconds > 3;
    if (state.cinematicMode == 1 || state.cinematicMode == 2 || state.cinematicMode == 3 ||
        state.cinematicMode == 5) {
        const float maximum = state.cinematicMode == 1   ? 40
                              : state.cinematicMode == 2 ? 29
                              : state.cinematicMode == 3 ? 48
                                                         : 38;
        const float minimum = state.cinematicMode == 1 ? 1.6f : state.cinematicMode == 2 ? 2 : 0;
        const Point velocity = add(mul(forward, vehicle.speed), mul(right, vehicle.lateralSpeed));
        expired = distance < minimum ||
                  (distance > maximum && dot(sub(actor.position, state.cinematicEye), velocity) > 0) ||
                  StoriesCameraVisibility(world, target, state.cinematicEye) < .99f;
    }
    if (expired) {
        constexpr int carModes[] = {0, 21, 7, 3, 20, 1, 21, 8, 2, 20, 5, 2, 22, 1};
        constexpr int boatModes[] = {5, 20, 5, 7, 18, 5, 3, 20, 5, 8};
        constexpr int aircraftModes[] = {26, 27, 23, 20, 22, 28, 23};
        const int* modes = water ? boatModes : air ? aircraftModes : carModes;
        const unsigned count = water ? 10 : air ? 7 : 14;
        bool selected = false;
        for (unsigned attempt = 0; attempt < count; ++attempt) {
            const int mode = modes[state.cinematicIndex++ % count];
            if (mode == 0 && !water && !air && definition.modelId != 246 && definition.collision) {
                state.cinematicMode = 0;
                selected = true;
                break;
            }
            if (mode != 1 && mode != 2 && mode != 3 && mode != 5)
                continue;
            const float ahead = mode == 1 ? 20 : mode == 2 ? 16 : 30;
            const float side = mode == 1 ? 3 : mode == 2 ? 2.5f : mode == 3 ? 8 : 6;
            Point eye = add(actor.position, add(mul(travel, ahead), mul(travelRight, side)));
            if (mode != 3) {
                Point start = add(eye, {0, 0, 5}), end = sub(eye, {0, 0, 100});
                float ground = TraceNativeMapGround(world, start, end);
                bool found = ground < 1;
                if (!found) {
                    start = sub(eye, {0, 0, 5});
                    end = add(eye, {0, 0, 100});
                    ground = TraceNativeMapGround(world, start, end);
                    found = ground < 1;
                }
                if (found)
                    eye.z = start.z + (end.z - start.z) * ground + (mode == 1 ? 1.5f : mode == 2 ? .5f : 3.5f);
            }
            if (StoriesCameraVisibility(world, target, eye) < .99f)
                continue;
            state.cinematicEye = eye;
            state.cinematicMode = mode;
            selected = true;
            break;
        }
        if (!selected)
            state.cinematicMode = 6;
        state.cinematicSeconds = 0;
    }
    if (state.cinematicMode == 6)
        return false;
    Point eye = state.cinematicEye, up{0, 0, 1};
    if (state.cinematicMode == 0) {
        const float minimumX = definition.collision->minimum.x;
        Point local{minimumX - .33f, -2.3f, .3f};
        Point wheelForward = forward, wheelRight = right;
        eye = vehicleFramePoint(frame, local);
        if (definition.motorcycle()) {
            wheelForward = unit(cross({0, 0, 1}, right), forward);
            up = unit(cross(right, wheelForward));
            eye = add({frame[12], frame[13], frame[14]},
                      add(mul(right, minimumX - .2f), add(mul(wheelForward, -2.3f), mul(up, .3f))));
        } else {
            wheelRight = unit(cross(forward, {0, 0, 1}), right);
            up = unit(cross(wheelRight, forward));
        }
        const uint32_t milliseconds = world.scriptEnvironment ? world.scriptEnvironment->gameMilliseconds
                                                              : uint32_t(state.cinematicSeconds * 1000.0f);
        const float angle = .4f * std::cos(float(milliseconds & 0x1FFFFu) * 3.14159265359f / 65536.0f);
        up = add(mul(up, std::cos(angle)), mul(wheelRight, std::sin(angle)));
        vehicleCameraFinish(camera, eye, add(eye, wheelForward), up, 70);
    } else
        vehicleCameraFinish(camera, eye, target, up, 70);
    camera.distance = length(sub(camera.eye, camera.target));
    camera.stringEye = camera.eye;
    camera.vehicleNearClip = .05f;
    return true;
}
}

int32_t CycleVehicleCameraMode(int32_t current, int direction, int32_t model) {
    if (current < 0 || current > 5 || current == 4)
        current = 2;
    if (direction == 0)
        return current;
    const int step = direction < 0 ? -1 : 1;
    current += step;
    if (current == 4)
        current += step;
    // # Native GetArrPosForVehicleType excludes this model's close zoom on zoom-in.
    if (step < 0 && current == 1 && model == 173)
        --current;
    if (current < 0)
        current = 5;
    if (current > 5)
        current = 0;
    return current;
}

bool UpdateVehicleCamera(CCamera& camera, const CVehicle& vehicle, const CTrafficActor& actor,
                         const CVehicleCameraInput& input, float seconds, const CWorld& world) {
    if (!finite(actor.position) || !std::isfinite(actor.yaw) || !std::isfinite(seconds) || seconds <= 0)
        return false;
    camera.nativeFollowPedActive = false;
    const auto& definition = vehicle.nativeDefinition;
    auto& state = camera.vehicleController;
    const int mode = input.firstPersonSeat >= 0 ? 0 : CycleVehicleCameraMode(camera.vehicleMode, 0);
    const bool climbing =
        mode != 0 && vehicle.riderWall.active && definition.motorcycle();
    const bool viceCityChase = input.viceCityChase && mode >= 1 && mode <= 3 && !input.scriptedZoom &&
                               definition.domain == eVehicleDomain::Road &&
                               (definition.nativeType == 0 || definition.motorcycle());
    const bool reset = !camera.vehicleCameraActive || !state.initialized ||
                       state.viceCityChase != viceCityChase || state.model != int32_t(definition.modelId) ||
                       state.handle != vehicle.scriptHandle || state.vehicleSlot != input.vehicleSlot ||
                       length(sub(state.lastPosition, actor.position)) > 50 ||
                       (state.lastMode == 0 && mode != 0) || (state.followingWall && !climbing);
    const float yawDelta =
        std::isfinite(input.look.yawDelta) ? std::clamp(input.look.yawDelta, -360.0f, 360.0f) : 0.0f;
    const float pitchDelta =
        std::isfinite(input.look.pitchDelta) ? std::clamp(input.look.pitchDelta, -180.0f, 180.0f) : 0.0f;
    const float dt = std::min(seconds, .1f);
    const auto mesh =
        VehicleMeshFrame(definition, {actor.position.x, actor.position.y, actor.position.z}, actor.yaw,
                                  definition.previewMinimumZ, vehicle.suspension,
                                  vehicle.bodyRoll - vehicle.roadRoll, vehicle.bodyPitch + vehicle.roadPitch,
                                  actor.water, vehicle.craneCarried ? &vehicle.craneFrame : nullptr);
    const auto frame = VehicleMatrixProduct(mesh, definition.previewRoot);
    const Point forward = unit({frame[4], frame[5], frame[6]}, {1, 0, 0});
    const Point right = unit({frame[0], frame[1], frame[2]}, {0, -1, 0});
    const Point up = unit({frame[8], frame[9], frame[10]});
    if (reset) {
        state = {};
        state.initialized = true;
        state.model = int32_t(definition.modelId);
        state.handle = vehicle.scriptHandle;
        state.vehicleSlot = input.vehicleSlot;
        state.viceCityChase = viceCityChase;
        state.lastPosition = actor.position;
        state.lastHeading = actor.yaw;
        ResetVehicleSpeedCamera(camera);
    }
    if (state.lastMode != mode && mode == 5) {
        state.cinematicIndex = 0;
        state.cinematicMode = -1;
        state.cinematicSeconds = 0;
    }
    const bool changedMode = state.lastMode != mode;
    state.lastMode = mode;
    camera.vehicleMode = mode;
    camera.firstPersonOnFoot = false;
    camera.firstPersonVehicle = input.firstPersonSeat >= 0;
    camera.vehicleView = unsigned(std::clamp(mode, 1, 3) - 1);
    camera.vehicleNearClip = .9f;
    const bool lookingAside = input.lookBehind || input.lookLeft || input.lookRight;
    if (mode == 0) {
        if (changedMode) {
            state.betaSpeed = state.alphaSpeed = state.zoom = 0;
        }
        const auto seat = definition.seatPosition(unsigned(std::max(0, int(input.firstPersonSeat))));
        const bool automobile = definition.nativeType == 0;
        Point local{automobile && input.firstPersonSeat < 0 ? 0 : seat[0], seat[1] + .08f, seat[2] + .62f};
        Point eye = vehicleFramePoint(frame, local), viewForward = forward, viewUp = up, viewRight = right;
        CVcsRemoteCameraFrame nativeFrame;
        if (input.firstPersonSeat < 0 && automobile &&
            VcsAutomobileRemoteCamera(frame, seat, changedMode, state.zoom, nativeFrame)) {
            eye = {nativeFrame.eye[0], nativeFrame.eye[1], nativeFrame.eye[2]};
            viewForward = {nativeFrame.forward[0], nativeFrame.forward[1], nativeFrame.forward[2]};
            viewUp = {nativeFrame.up[0], nativeFrame.up[1], nativeFrame.up[2]};
            viewRight = unit(cross(viewForward, viewUp), right);
        } else {
            if (up.z <= -.9f)
                state.zoom = std::min(.5f, state.zoom + 1.5f * dt);
            else
                state.zoom = 0;
            eye.z += state.zoom;
        }
        Point direction = viewForward;
        if (input.look.refocus)
            state.betaSpeed = state.alphaSpeed = 0;
        state.betaSpeed = std::clamp(state.betaSpeed + yawDelta +
                                         (float(input.look.left) - float(input.look.right)) * 100 * dt,
                                     -90.0f, 90.0f);
        state.alphaSpeed = std::clamp(state.alphaSpeed + pitchDelta +
                                          (float(input.look.down) - float(input.look.up)) * 70 * dt,
                                      -60.0f, 60.0f);
        if (input.lookBehind)
            direction = mul(viewForward, -1);
        else if (input.lookLeft)
            direction = mul(viewRight, -1);
        else if (input.lookRight)
            direction = viewRight;
        if (!lookingAside) {
            const float yaw = state.betaSpeed * radians;
            const float pitch = state.alphaSpeed * radians;
            direction = unit(add(add(mul(direction, std::cos(yaw) * std::cos(pitch)),
                                     mul(viewRight, -std::sin(yaw) * std::cos(pitch))),
                                 mul(viewUp, -std::sin(pitch))),
                             viewForward);
        }
        vehicleCameraFinish(camera, eye, add(eye, direction), viewUp, 60);
        camera.distance = 0;
        camera.stringEye = eye;
        camera.vehicleNearClip = .05f;
        state.lastPosition = actor.position;
        state.lastHeading = actor.yaw;
        return true;
    }
    if (climbing)
        return wallRideCamera(camera, vehicle, actor, input, frame, yawDelta, pitchDelta, dt, world);
    if (viceCityChase) {
        // Based on the stock Cam-on-a-String in reVC's Cam.cpp and Camera.cpp.
        // Use reVCS's vehicle dimensions, controls and obstruction sweep.
        constexpr float zoom[3][2] = {{-.6f, .05f}, {1.9f, 1.4f}, {15.9f, 15.9f}};
        constexpr float alpha[3][2] = {{-.01f, .1f}, {.045f, .12f}, {.005f, .005f}};
        const unsigned kind = definition.motorcycle() ? 1u : 0u, level = unsigned(mode - 1);
        Point dimensions{2 * vehicle.halfWidth, 2 * vehicle.halfLength, vehicle.bodyHeight};
        if (definition.collision) {
            const auto bounds = sub(definition.collision->maximum, definition.collision->minimum);
            if (finite(bounds) && bounds.x > 0 && bounds.y > 0 && bounds.z > 0)
                dimensions = bounds;
        }
        if (!finite(dimensions) || dimensions.x <= 0 || dimensions.y <= 0 || dimensions.z <= 0)
            dimensions = {1.6f, 3.4f, 1.35f};
        const float base = length(dimensions) * (kind ? 1.45f : 1.0f);
        const float scale = dt * 50.0f;
        if (reset) {
            state.zoom = zoom[level][kind];
            state.viceCityZoomAngle = alpha[level][kind];
        }
        state.zoom += std::clamp(zoom[level][kind] - state.zoom, -.12f * scale, .12f * scale);
        state.viceCityZoomAngle += (alpha[level][kind] - state.viceCityZoomAngle) * (1 - std::exp(-6.0f * dt));
        const float maxRadius = std::max(.1f, base + .1f + state.zoom);
        const float minRadius = std::min(std::min(base * .6f, 3.5f), maxRadius - .05f);
        const Point pivot = add(actor.position, {0, 0, .8f * dimensions.z});
        const bool refocus = reset || input.look.refocus || (state.viceCityLookAside && !lookingAside);
        const Point arm = sub(state.historyNear, pivot);
        const float armLength = std::hypot(arm.x, arm.y);
        float radius = (refocus || armLength < .001f) ? maxRadius : std::clamp(armLength, minRadius, maxRadius);
        float yaw = (refocus || armLength < .001f) ? actor.yaw : std::atan2(-arm.y, -arm.x) / radians;
        const float turnInput = yawDelta + (float(input.look.left) - float(input.look.right)) * 100 * dt;
        const float pitchInput = pitchDelta + (float(input.look.down) - float(input.look.up)) * 70 * dt;
        const bool manual = turnInput != 0 || pitchInput != 0;
        if (manual)
            state.manualSeconds = 1;
        else
            state.manualSeconds = std::max(0.f, state.manualSeconds - dt);
        if (refocus) {
            state.manualSeconds = 0;
            state.viceCityRecentering = false;
            state.betaSpeed = 0;
            state.alphaSpeed = 0;
        }
        const float error = std::remainder(actor.yaw - yaw, 360.f) * radians;
        if (!lookingAside && !manual && state.manualSeconds == 0) {
            if (vehicle.speed > 1.0f && std::fabs(error) > 20 * radians)
                state.viceCityRecentering = true;
            if (state.viceCityRecentering) {
                state.betaSpeed = std::min(.15f, state.betaSpeed + .007f * scale);
                yaw += std::clamp(error, -state.betaSpeed * scale, state.betaSpeed * scale) / radians;
                if (std::fabs(error) < 2 * radians) {
                    state.viceCityRecentering = false;
                    state.betaSpeed = 0;
                }
            }
        }
        if (!refocus && !lookingAside && manual) {
            yaw += turnInput;
            state.alphaSpeed = std::clamp(state.alphaSpeed + pitchInput * radians, -.6f, .9f);
            state.betaSpeed = 0;
            state.viceCityRecentering = false;
        }
        if (state.manualSeconds == 0)
            state.alphaSpeed *= std::exp(-6 * dt);
        const float slope = std::atan2(forward.z, std::hypot(forward.x, forward.y));
        const float wantedHeight =
            std::clamp(-slope * std::cos((yaw - actor.yaw) * radians), 0.f, 89 * radians);
        if (reset)
            state.viceCityHeightAngle = wantedHeight;
        else
            state.viceCityHeightAngle +=
                (wantedHeight - state.viceCityHeightAngle) * (1 - std::exp(-(kind ? 4.5f : 7.5f) * dt));
        state.historyNear = sub(pivot, mul(vehicleCameraDirection(yaw, 0), radius));
        float rise = state.viceCityHeightAngle + state.viceCityZoomAngle + state.alphaSpeed;
        if (lookingAside) {
            yaw = actor.yaw + (input.lookBehind ? 180.f : input.lookLeft ? 90.f : -90.f);
            rise = state.viceCityZoomAngle;
            radius = maxRadius;
        }
        const Point desired =
            add(sub(pivot, mul(vehicleCameraDirection(yaw, 0), radius)), {0, 0, radius * std::sin(rise)});
        const float requested = length(sub(desired, pivot));
        const float visible = StoriesCameraVisibility(world, pivot, desired);
        const float safe = std::max(.03f, requested * visible);
        if (reset || lookingAside || state.viceCityLookAside)
            camera.distance = safe;
        else
            camera.distance =
                safe < camera.distance ? safe : safe + (camera.distance - safe) * std::exp(-4.f * dt);
        camera.requestedDistance = requested;
        camera.stringEye = desired;
        const Point eye = add(pivot, mul(unit(sub(desired, pivot)), camera.distance));
        vehicleCameraFinish(camera, eye, pivot, {0, 0, 1}, 70.f);
        if (visible < 1)
            camera.vehicleNearClip = std::clamp(camera.distance - .3f, .05f, .9f);
        state.viceCityLookAside = lookingAside;
        state.lastPosition = actor.position;
        state.lastHeading = actor.yaw;
        return finite(camera.eye) && finite(camera.target);
    }
    const unsigned row = vehicleCameraRow(definition, world.nativePsp);
    const auto& settings = vehicleCameraSettings[row];
    const unsigned appearance = vehicleCameraAppearance(definition);
    constexpr unsigned zoomColumn[] = {0, 0, 1, 2, 4, 3};
    const unsigned column = zoomColumn[std::clamp(appearance, 1u, 5u)];
    const unsigned zoomMode = mode >= 1 && mode <= 3 ? unsigned(mode - 1) : 1;
    const float wantedZoom =
        input.scriptedZoom && std::isfinite(input.zoom) ? input.zoom : vehicleZoomOffsets[zoomMode][column];
    if (reset)
        state.zoom = wantedZoom;
    state.zoom += std::clamp(wantedZoom - state.zoom, -6 * dt, 6 * dt);
    const float minimumY = definition.collision ? definition.collision->minimum.y : -vehicle.halfLength;
    const float maximumZ = definition.collision ? definition.collision->maximum.z : vehicle.bodyHeight * .5f;
    const float approximateLength = 2 * std::fabs(minimumY);
    float requested = std::max(.03f, state.zoom + settings.distanceOffset + approximateLength);
    float alphaOffset = vehicleZoomAlpha[zoomMode][column];
    Point target = actor.position;
    if (appearance == 3)
        target = add(target, mul(up, .6f * maximumZ));
    else {
        const float radius = std::max(0.0f, maximumZ * settings.targetHeight - settings.heightSubtract);
        target.z += radius;
        requested += radius;
        alphaOffset += .3f * radius / requested;
    }
    const float historyDistance =
        std::max(requested, settings.historyDistance * ((mode == 1 && row <= 2) ? .65f : 1));
    if (reset) {
        camera.yaw = actor.yaw;
        camera.pitch = alphaOffset / radians;
        state.historyFar = sub(target, mul(vehicleCameraDirection(camera.yaw, 0), historyDistance));
        state.historyNear = sub(target, mul(vehicleCameraDirection(camera.yaw, 0), requested));
        state.fieldOfView = 70;
        camera.distance = requested;
    }
    const bool pspFollow = world.nativePsp;
    const Point worldVelocity = vehicleCameraWorldVelocity(vehicle, actor.yaw, vehicle.chassisVerticalSpeed());
    {
        const float nativeForwardVelocity =
            pspFollow ? VcsPspCameraMath::dot(
                            pspCameraNativeVelocity(worldVelocity),
                            VcsPspCameraMath::vector(forward.x, forward.y, forward.z))
                      : dot(worldVelocity, forward) / 50.0f;
        if (!world.nativePsp || !reset)
            state.fieldOfView = VcsFollowVehicleFov(state.fieldOfView, definition.nativeType,
                                                    nativeForwardVelocity, dt * 50.0f, world.nativePsp);
    }
    const bool manual = input.look.up || input.look.down || input.look.left || input.look.right ||
                        yawDelta != 0 || pitchDelta != 0;
    if (manual)
        state.manualSeconds = 1;
    else
        state.manualSeconds = std::max(0.0f, state.manualSeconds - dt);
    if (input.look.refocus)
        state.manualSeconds = 0;
    // # PSP advances the direction filter once per camera tick (0x19C350..0x19CEDC).
    const unsigned steps = 1u;
    const float step = dt / steps, nativeStep = step * 50;
    for (unsigned index = 0; index < steps; ++index) {
        const float fraction = float(index + 1) / steps;
        Point pivot = add(state.lastPosition, mul(sub(actor.position, state.lastPosition), fraction));
        pivot = add(pivot, sub(target, actor.position));
        Point front = unit(sub(pivot, state.historyFar), forward);
        const float draggedYaw = std::atan2(front.y, front.x) / radians;
        float targetYaw = draggedYaw;
        const Point velocity = worldVelocity;
        const float headingSpeed =
            std::hypot(velocity.x, velocity.y);
        if (headingSpeed > 1) {
            const float velocityYaw = std::atan2(velocity.y, velocity.x) / radians;
            const Point transverse = sub(velocity, mul(front, dot(velocity, front)));
            const float turn = std::min(1.0f, nativeStep * settings.velocityTurn * length(transverse) / 50) *
                               std::remainder(velocityYaw - draggedYaw, 360.0f);
            targetYaw += std::clamp(turn, -nativeStep * settings.maximumBetaStep / radians,
                                    nativeStep * settings.maximumBetaStep / radians);
        }
        const float headingError = std::remainder(targetYaw - camera.yaw, 360.0f) * radians;
        // # The displacement of the previous pivot already scales with time. Convert it to angular speed before integrating the follow spring.
        const float desiredSpeed = std::clamp(headingError / (nativeStep),
                                              -settings.maximumAngleSpeed, settings.maximumAngleSpeed);
        const float retention = pspFollow
                                    ? VcsPspCameraMath::retention(settings.betaRetention, nativeStep)
                                    : std::pow(settings.betaRetention, nativeStep);
        state.betaSpeed = retention * state.betaSpeed + (1 - retention) * desiredSpeed;
        if (pspFollow && std::fabs(state.betaSpeed) < .0001f)
            state.betaSpeed = 0;
        if (state.manualSeconds == 0 && !lookingAside)
            camera.yaw += nativeStep * state.betaSpeed / radians;
        float targetPitch = -std::asin(std::clamp(front.z, -1.0f, 1.0f)) + alphaOffset;
        targetPitch = std::clamp(targetPitch, -settings.maximumAlpha, settings.minimumAlpha);
        if (state.manualSeconds == 0 && !lookingAside) {
            const float amount =
                (1 - std::pow(settings.alphaRetention, nativeStep)) * (targetPitch - camera.pitch * radians);
            camera.pitch += std::clamp(amount, -settings.maximumAlphaStep * nativeStep,
                                       settings.maximumAlphaStep * nativeStep) /
                            radians;
        }
        const float historyPitch = camera.pitch - alphaOffset / radians;
        state.historyFar = sub(pivot, mul(vehicleCameraDirection(camera.yaw, historyPitch), historyDistance));
        state.historyNear = sub(pivot, mul(vehicleCameraDirection(camera.yaw, historyPitch), requested));
    }
    if (manual) {
        camera.yaw += yawDelta + (float(input.look.left) - float(input.look.right)) * 100 * dt;
        camera.pitch += pitchDelta + (float(input.look.down) - float(input.look.up)) * 70 * dt;
        camera.pitch =
            std::clamp(camera.pitch, -settings.maximumAlpha / radians, settings.minimumAlpha / radians);
        state.historyFar =
            sub(target,
                mul(vehicleCameraDirection(camera.yaw, camera.pitch - alphaOffset / radians), historyDistance));
    }
    if (input.look.refocus) {
        camera.yaw = actor.yaw;
        camera.pitch = alphaOffset / radians;
        state.betaSpeed = state.alphaSpeed = 0;
        state.historyFar = sub(target, mul(vehicleCameraDirection(camera.yaw, 0), historyDistance));
    }
    float yaw = camera.yaw, pitch = camera.pitch;
    if (input.lookBehind) {
        yaw = actor.yaw + 180;
        pitch = alphaOffset / radians;
    } else if (input.lookLeft) {
        yaw = actor.yaw + 90;
        pitch = alphaOffset / radians;
    } else if (input.lookRight) {
        yaw = actor.yaw - 90;
        pitch = alphaOffset / radians;
    }
    camera.requestedDistance = requested;
    camera.stringEye = sub(target, mul(vehicleCameraDirection(yaw, pitch), requested));
    const float visible = StoriesCameraVisibility(world, target, camera.stringEye);
    const float safeDistance = std::max(.03f, requested * visible);
    camera.distance = safeDistance < camera.distance
                          ? safeDistance
                          : safeDistance + (camera.distance - safeDistance) * std::exp(-4 * dt);
    const Point eye = sub(target, mul(vehicleCameraDirection(yaw, pitch), camera.distance));
    const float followYaw = camera.yaw, followPitch = camera.pitch;
    vehicleCameraFinish(camera, eye, target, {0, 0, 1}, state.fieldOfView);
    if (lookingAside) {
        camera.yaw = followYaw;
        camera.pitch = followPitch;
    }
    if (visible < 1)
        camera.vehicleNearClip = std::clamp(camera.distance - .3f, .05f, .9f);
    if (mode == 5) {
        const float followBeta = camera.yaw, followAlpha = camera.pitch;
        vehicleCinematicCamera(camera, vehicle, actor, input, frame, dt, world);
        camera.yaw = followBeta;
        camera.pitch = followAlpha;
    }
    state.lastPosition = actor.position;
    state.lastHeading = actor.yaw;
    return finite(camera.eye) && finite(camera.target);
}

void UpdateStoriesSpeedCamera(CCamera& camera, CScriptWorld& environment, const CVehicle& vehicle,
                              const CTrafficActor& actor, float seconds, bool eligible, bool psp) {
    const auto& definition = vehicle.nativeDefinition;
    if (!eligible || !camera.vehicleCameraActive || camera.vehicleController.viceCityChase || !finite(actor.position) || !std::isfinite(actor.yaw)) {
        ResetVehicleSpeedCamera(camera);
        return;
    }
    if (!std::isfinite(seconds) || seconds <= 0)
        return;
    if (psp) {
        // # The PSP speed hook reads the magnitude of m_vecMoveSpeed in all three dimensions and skips first-person and cinematic views.
        const Point velocity = vehicleCameraWorldVelocity(vehicle, actor.yaw, vehicle.chassisVerticalSpeed());
        updateVehicleSpeedCamera(camera, environment, true, definition.nativeType,
                                 VcsPspCameraMath::magnitude(pspCameraNativeVelocity(velocity)),
                                 camera.vehicleMode >= 1 && camera.vehicleMode <= 3, seconds);
        return;
    }
    // # Use the PS2 speed hook for road vehicles too. Its blur/shake gate is independent of the follow camera's lens; native motorcycles never shake.
    updateVehicleSpeedCamera(camera, environment, true, definition.nativeType,
                             std::hypot(vehicle.speed, vehicle.lateralSpeed, vehicle.chassisVerticalSpeed()) /
                                 50.f,
                             camera.vehicleMode >= 1 && camera.vehicleMode <= 3, seconds);
}

void ResetStoriesCamera(CCamera& camera, const Point& player, float heading) {
    camera = {};
    if (!finite(player) || !std::isfinite(heading))
        return;
    camera.initialized = true;
    camera.yaw = std::remainder(heading, 360.0f);
    camera.target = add(player, {0, 0, 1.0f});
    camera.eye = camera.stringEye = desiredEye(camera);
}

bool UpdatePlayerDeathCamera(CCamera& camera, CRestartState& restart, const CCamera& lastVisibleCamera,
                             const CGame& runtime, const CScriptWorld& environment, const Point& player,
                             float heading, const CWorld& world) {
    camera.deathCameraActive = false;
    if (restart.cause != eRestartCause::Death || restart.resurrected || restart.controlReleased ||
        environment.cutscene.playing || !finite(player))
        return false;

    const auto smooth = [](float value) {
        const float t = std::clamp(value, 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    };
    const auto lerp = [](Point a, Point b, float t) { return add(a, mul(sub(b, a), t)); };
    auto& shot = restart.deathCamera;
    const bool vcs = world.paths.vcs;
    const float sinceDeath = std::min(restart.elapsedMilliseconds, 4096u) * .001f;
    const bool seated = runtime.occupiedVehicle >= 0;
    const bool water = runtime.playerWater.active;
    const float fall = smooth(std::max(runtime.playerDeathTime, sinceDeath) / .9f);
    Point body = add(player, {0, 0, seated ? .92f : water ? .30f : .95f - .66f * fall});
    // # Follow a moving body (including ejection/ragdoll and sinking) rather than the living player's normal shoulder pivot.
    if (!seated && runtime.playerTorsoValid && finite(runtime.playerTorso) &&
        length(sub(runtime.playerTorso, player)) < 2.0f && runtime.playerTorso.z >= player.z - .1f)
        body = lerp(body, runtime.playerTorso, .65f);

    const auto safeFraction = [&](Point target, Point eye) {
        float fraction = StoriesCameraVisibility(world, target, eye);
        const float rayLength = length(sub(eye, target));
        if (rayLength > .01f)
            for (const auto& object : environment.objects) {
                if (!object.damage.visible || object.damage.renderDamaged)
                    continue;
                float hit = 1;
                Point normal{};
                if (TraceScriptObject(world, object, target, eye, hit, normal) && hit < 1)
                    fraction = std::min(fraction, std::max(0.f, hit - .12f / rayLength));
            }
        return std::clamp(fraction, 0.f, 1.f);
    };
    const float radius = 3.25f;
    const float height = 2.65f;
    const auto around = [&](float angle, float r, float z) {
        return add(body, {std::cos(angle) * r, std::sin(angle) * r, z});
    };
    if (!shot.initialized) {
        shot.initialized = true;
        shot.startPlayer = player;
        const auto& prior = lastVisibleCamera;
        const Point offset = sub(prior.eye, body);
        const bool local =
            prior.initialized && finite(prior.eye) && finite(prior.target) && length(offset) < 13.f;
        const float facing = std::isfinite(heading) ? heading * radians : 0.f;
        shot.azimuth = local && std::hypot(offset.x, offset.y) > .65f ? std::atan2(offset.y, offset.x)
                                                                      : facing + 3.14159265f;
        const float sweep = (34.f) * radians;
        const float left = safeFraction(body, around(shot.azimuth + sweep, radius, height));
        const float right = safeFraction(body, around(shot.azimuth - sweep, radius, height));
        shot.turn = right > left + .02f ? -sweep : sweep;
        const Point fallback = around(shot.azimuth, seated ? 4.3f : 2.7f, seated ? 1.9f : 1.45f);
        const bool visibleStart = local && !prior.firstPersonBodyVisible() && !prior.manualAimActive &&
                                  length(offset) > 1.15f && safeFraction(body, prior.eye) > .85f;
        shot.startEye = visibleStart ? prior.eye : fallback;
        shot.startTarget = visibleStart && length(sub(prior.target, body)) < 2.9f ? prior.target : body;
        shot.startFov =
            visibleStart && std::isfinite(prior.fieldOfView) ? std::clamp(prior.fieldOfView, 48.f, 83.f) : 70.f;
    }
    const float progress = smooth(sinceDeath / (2.12f));
    const float frame = smooth(sinceDeath / .68f);
    const auto tracking = sub(player, shot.startPlayer);
    const Point target = lerp(add(shot.startTarget, tracking), body, frame);
    const float startRadius =
        std::max(1.0f, std::hypot(shot.startEye.x - shot.startPlayer.x, shot.startEye.y - shot.startPlayer.y));
    const float angle = shot.azimuth + shot.turn * progress;
    Point desired =
        around(angle, startRadius + (radius - startRadius) * progress, 1.35f + (height - 1.35f) * progress);
    desired = lerp(add(shot.startEye, tracking), desired, frame);
    float fraction = safeFraction(target, desired);
    // # If a wall leaves less than a useful shot, try nearby angles and a higher look before conceding to the collision-shortened camera.
    if (fraction < .44f) {
        const auto consider = [&](Point candidate) {
            const float room = safeFraction(target, candidate);
            if (room > fraction + .08f) {
                desired = candidate;
                fraction = room;
            }
        };
        consider(around(angle + (shot.turn > 0 ? .66f : -.66f), radius * .80f, height));
        consider(around(angle - (shot.turn > 0 ? .66f : -.66f), radius * .80f, height));
        consider(around(angle, radius * .36f, std::max(height, 2.65f)));
    }
    const Point span = sub(desired, target);
    const float spanLength = length(span);
    const float minimum = spanLength > .03f ? .03f / spanLength : 1.f;
    camera.eye = camera.stringEye = add(target, mul(span, std::clamp(fraction, minimum, 1.f)));
    camera.target = target;
    camera.distance = length(sub(camera.eye, camera.target));
    const auto view = sub(camera.target, camera.eye);
    camera.yaw = std::atan2(view.y, view.x) / radians;
    camera.pitch = std::atan2(view.z, std::hypot(view.x, view.y)) / radians;
    camera.fieldOfView = shot.startFov + ((66.f) - shot.startFov) * progress;
    camera.initialized = true;
    camera.deathCameraActive = true;
    camera.aimLocked = camera.manualAimActive = camera.manualAimHit = camera.freeAimActive = false;
    camera.firstPersonOnFoot = camera.firstPersonVehicle = camera.vehicleCameraActive = false;
    camera.nativeFollowPedActive = camera.nativeLockActive = camera.refocusing = false;
    camera.idle = {};
    camera.speedEffects = {};
    return true;
}

void CancelIdleCamera(CCamera& camera, const Point& player) {
    const auto previous = camera.idle;
    camera.idle = {};
    if (!previous.viewCaptured || !finite(player) || camera.manualAimActive || camera.freeAimActive)
        return;
    camera.yaw = previous.yaw;
    camera.pitch = previous.pitch;
    camera.fieldOfView = previous.fieldOfView;
    camera.distance = previous.distance;
    camera.eye = add(player, previous.eyeOffset);
    camera.target = add(player, previous.targetOffset);
    camera.stringEye = add(player, previous.stringEyeOffset);
    camera.nativeFollowPedActive = previous.followPed;
    camera.refocusing = false;
}

bool UpdateIdleCamera(CCamera& camera, const CGame& runtime, const CScriptWorld& environment,
                      const Point& player, float heading, const CPadState& movement, const CCameraInput& look,
                      bool actionInput, bool interfaceAvailable, float seconds, const CWorld& world) {
    bool activity = actionInput || look.activity || movement.forward || movement.backward || movement.left ||
                    movement.right || movement.sprinting || movement.handbrake || movement.ascend ||
                    movement.descend || movement.grab || movement.grabCharge || movement.grabQuickStrike ||
                    movement.grabBodyStrike || movement.scopeToggle || movement.cancelAim ||
                    runtime.extendedMovement.crouchPressed || look.up || look.down || look.left || look.right ||
                    look.refocus || look.freeAim || look.yawDelta != 0.0f || look.pitchDelta != 0.0f;
    for (size_t index = 0; index < environment.padState.size(); ++index) {
        const int pressure = environment.padState[index];
        activity = activity || (index < 4 ? std::abs(pressure) > 22 : pressure != 0);
    }
    const bool reloading =
        runtime.equippedWeapon < runtime.inventory.size() && runtime.heldWeaponInventory().reloading > 0.0f;
    const auto animation = environment.scriptedCharacterAnimations.find(0);
    const bool scriptAnimation = animation != environment.scriptedCharacterAnimations.end() &&
                                 animation->second.scriptManaged && animation->second.animation >= 0;
    bool allowed =
        !runtime.firstPersonMode && runtime.extendedAndSaFeatures && interfaceAvailable && !look.suspended &&
        camera.initialized && finite(camera.eye) && finite(camera.target) && runtime.playerControl &&
        environment.control && environment.cameraControlEnabled && !runtime.paused && !runtime.pauseMenu &&
        !runtime.wastedActive && !runtime.busted && !runtime.playerRestart.active() && runtime.health > 0.0f &&
        runtime.wanted == 0 && runtime.occupiedVehicle < 0 && !environment.inVehicle &&
        runtime.vehicleAction == CGame::VehicleAction::None && !environment.playerVehicleTransition &&
        !runtime.vehicleExitPose.active && environment.remoteVehicle < 0 &&
        environment.remoteControl.vehicle < 0 && environment.playerAttachedVehicle < 0 &&
        !environment.activeVcsCharacterAttachment(0) && !environment.camera.active &&
        environment.cameraLookAt.kind == 0 && environment.camera.vcsFieldOfViewOverride <= 0.0f &&
        !environment.cutscene.playing && !environment.widescreen && environment.fadeAlpha <= 0.001f &&
        environment.fadeDuration <= 0.0f && environment.playerVisible && !environment.playerCutsceneSafe &&
        !environment.playerWalkTask.active && !scriptAnimation && runtime.entryTransition < 0 &&
        runtime.entryFade <= 0.001f && !runtime.playerAiming && !runtime.manualAimActive &&
        !runtime.freeAimActive && !camera.aimLocked && !runtime.playerMelee.active && !reloading &&
        !runtime.playerReaction.active() && !runtime.playerBulletReaction.active(runtime.elapsed) &&
        !runtime.extendedMovement.busy() && !runtime.playerWater.active && runtime.grounded &&
        !runtime.jumpLaunching && runtime.landingTime <= 0.0f && runtime.playerCoughTime <= 0.0f &&
        std::fabs(runtime.verticalSpeed) < 0.05f && std::fabs(runtime.movementSpeed) < 0.05f &&
        runtime.elapsed - runtime.playerLastShotTime >= 5.0f &&
        runtime.debugMovement == eDebugMovement::Walking;
    if (allowed) {
        const std::array<float, 3> position{player.x, player.y, player.z};
        for (const auto& garage : environment.garages) {
            const bool fixedView = !garage.cameraFollowsPlayer;
            if (fixedView && GarageCameraPointInside(garage, position, 0.5f)) {
                allowed = false;
                break;
            }
        }
    }
    const Point eyeOffset = sub(camera.eye, player);
    const Point targetOffset = sub(camera.target, player);
    const VcsIdleCamera::View currentView{std::max(0.05f, std::hypot(eyeOffset.x, eyeOffset.y)),
                                                eyeOffset.z, targetOffset.z, camera.fieldOfView};
    const float initialYaw = std::hypot(eyeOffset.x, eyeOffset.y) > 0.01f
                                 ? std::atan2(-eyeOffset.y, -eyeOffset.x) / radians
                                 : heading;
    const VcsIdleCamera::Input input{
        allowed,        activity,       seconds,         {player.x, player.y, player.z},
        runtime.health, runtime.armour, runtime.coopLife};
    const auto update = VcsIdleCamera::advance(camera.idle.controller, input, currentView, initialYaw);
    if (update == VcsIdleCamera::Update::Stopped) {
        CancelIdleCamera(camera, player);
        return false;
    }
    if (update == VcsIdleCamera::Update::Inactive)
        return false;
    auto& idle = camera.idle;
    if (update == VcsIdleCamera::Update::Started) {
        idle.viewCaptured = true;
        idle.followPed = camera.nativeFollowPedActive;
        idle.yaw = camera.yaw;
        idle.pitch = camera.pitch;
        idle.fieldOfView = camera.fieldOfView;
        idle.distance = camera.distance;
        idle.eyeOffset = eyeOffset;
        idle.targetOffset = targetOffset;
        idle.stringEyeOffset = sub(camera.stringEye, player);
        idle.safeDistance = length(sub(camera.eye, camera.target));
    }
    const auto& view = idle.controller.view;
    const float angle = idle.controller.yaw * radians;
    const float entryBlend = VcsIdleCamera::blend(idle.controller.entrySeconds);
    const Point target = add(player, {idle.targetOffset.x * (1.0f - entryBlend),
                                      idle.targetOffset.y * (1.0f - entryBlend), view.targetHeight});
    const Point wantedEye =
        add(player, {-std::cos(angle) * view.radius, -std::sin(angle) * view.radius, view.eyeHeight});
    const float wantedDistance = length(sub(wantedEye, target));
    const float safeDistance = wantedDistance * StoriesCameraVisibility(world, target, wantedEye);
    if (safeDistance < 0.65f || !std::isfinite(safeDistance)) {
        CancelIdleCamera(camera, player);
        return false;
    }
    const float recovery = 1.0f - std::exp(-4.0f * std::clamp(seconds, 0.0f, 0.1f));
    idle.safeDistance = safeDistance < idle.safeDistance
                            ? safeDistance
                            : idle.safeDistance + (safeDistance - idle.safeDistance) * recovery;
    camera.target = target;
    camera.stringEye = wantedEye;
    camera.distance = idle.safeDistance;
    camera.eye = add(target, mul(sub(wantedEye, target), idle.safeDistance / wantedDistance));
    camera.yaw = idle.controller.yaw;
    camera.pitch =
        std::atan2(camera.eye.z - target.z, std::hypot(camera.eye.x - target.x, camera.eye.y - target.y)) /
        radians;
    camera.fieldOfView = view.fieldOfView;
    camera.refocusing = false;
    camera.nativeFollowPedActive = false;
    camera.nativeLockActive = false;
    camera.vehicleCameraActive = false;
    return true;
}

bool ResetStoriesCameraForTransition(CCamera& camera, const Point& player, float heading, bool preserveAim) {
    if (preserveAim) {
        // # Aiming has already produced this frame's pose; do not discard it.
        camera.nativeFollowPedActive = false;
        return false;
    }
    const float distance = camera.requestedDistance;
    const unsigned view = camera.vehicleView;
    const int32_t mode = camera.vehicleMode;
    ResetStoriesCamera(camera, player, heading);
    camera.requestedDistance = distance;
    camera.vehicleView = view;
    camera.vehicleMode = mode;
    return true;
}

void UpdateStoriesCamera(CCamera& camera, const Point& player, float heading, const CCameraInput& input,
                         float seconds, const CWorld& world, bool collisionEnabled, bool nativeFollowPed) {
    if (!finite(player) || !std::isfinite(heading) || !std::isfinite(seconds) || seconds <= 0)
        return;
    if (camera.firstPersonOnFoot) {
        camera.firstPersonOnFoot = false;
        camera.distance = camera.requestedDistance;
        camera.target = add(player, {0, 0, 1});
    }
    camera.vehicleCameraActive = false;
    camera.vehicleController.initialized = false;
    const auto resetKeepingInputs = [&]() {
        const auto inputs = camera;
        ResetStoriesCamera(camera, player, heading);
        camera.requestedDistance = inputs.requestedDistance;
        camera.vehicleView = inputs.vehicleView;
        camera.vehicleMode = inputs.vehicleMode;
        camera.aimLocked = inputs.aimLocked;
        camera.aimTarget = inputs.aimTarget;
        camera.aimPlayerRoot = inputs.aimPlayerRoot;
        camera.aimPlayerRootValid = inputs.aimPlayerRootValid;
        camera.aimTargetRoot = inputs.aimTargetRoot;
        camera.aimTargetRootValid = inputs.aimTargetRootValid;
        camera.aimNativeWeapon = inputs.aimNativeWeapon;
        camera.aimFireType = inputs.aimFireType;
        camera.aspectRatio = inputs.aspectRatio;
    };
    if (!camera.initialized)
        resetKeepingInputs();
    const float dt = std::min(seconds, 0.1f);
    if (camera.aimLocked && camera.aimFireType >= 0 && camera.aimNativeWeapon >= 0 &&
        camera.aimPlayerRootValid && finite(camera.aimPlayerRoot) && finite(camera.aimTarget) &&
        (camera.aimFireType != 0 || (camera.aimTargetRootValid && finite(camera.aimTargetRoot))) &&
        std::isfinite(camera.aspectRatio) && camera.aspectRatio > 0) {
        const bool melee = camera.aimFireType == 0;
        const bool entering = !camera.nativeLockActive;
        const float wantedFov = camera.aimNativeWeapon == 28 || camera.aimNativeWeapon == 29 ? 50.0f : 70.0f;
        if (entering)
            camera.nativeLockFieldOfView = wantedFov;
        else
            camera.nativeLockFieldOfView +=
                std::clamp(wantedFov - camera.nativeLockFieldOfView, -50.0f * dt, 50.0f * dt);
        const float nativeFov = camera.nativeLockFieldOfView;
        // 0x2962D8: entity origin +0.6Z and +0.55 along its right axis.
        // Rifle FOV changes add the exact authored vertical/lateral correction.
        const float side = .55f + .1f * std::min((70.0f - nativeFov) / 35.0f, 1.0f);
        const float elevation = .6f + (melee ? .15f : 0.0f) + .1f * std::min((70.0f - nativeFov) * .05f, 1.0f);
        const float body = heading * radians;
        Point pivot = add(camera.aimPlayerRoot, {side * std::sin(body), -side * std::cos(body), elevation});
        if (collisionEnabled) {
            Point normal{};
            const float hit =
                traceNativeSegment(world, camera.aimPlayerRoot, pivot, false, nullptr, &normal, true, false);
            if (hit < 1)
                pivot = add(add(camera.aimPlayerRoot, mul(sub(pivot, camera.aimPlayerRoot), hit)),
                            mul(normal, .1f));
        }
        // # Native pivot follow at 0x29C6DC blends by min(distance*0.2,1).
        if (!entering) {
            const float blend = std::min(length(sub(pivot, camera.target)) * .2f, 1.0f);
            pivot = add(camera.target, mul(sub(pivot, camera.target), blend));
        }
        Point target = camera.aimTarget;
        if (melee) {
            // # 0x29C840 uses the target entity matrix, not its torso node. 0x29C870 adds 0.75 of the pivot's elevation above the player root.
            target = camera.aimTargetRoot;
            target.z += .75f * (pivot.z - camera.aimPlayerRoot.z);
        }
        const Point aim = sub(target, pivot);
        const float horizontal = std::hypot(aim.x, aim.y), targetDistance = length(aim);
        if (horizontal > 1e-6f && targetDistance > 1e-6f) {
            const float tangent = std::tan(nativeFov * radians * .5f);
            const float compensation = 1.0f + std::min(length(sub(pivot, camera.eye)), 1.0f) / targetDistance;
            const float horizontalOffset = melee ? 20.0f * radians : std::atan(.06f * tangent) * compensation;
            const float verticalOffset =
                melee ? 3.0f * radians : std::atan(.06f * tangent / camera.aspectRatio) * compensation;
            float yaw = std::atan2(aim.y, aim.x) + horizontalOffset;
            // Melee uses the authored20/3degree offsets without the firearm
            // distance correction, and scales elevation by cos(20) at0x29CA7C.
            float alpha =
                std::atan2(aim.z, horizontal) * (melee ? std::cos(horizontalOffset) : 1.0f) - verticalOffset;
            if (!entering) {
                const float maximum = 5.0f * dt; // 0.1 rad per native timestep, 0x29CBD8.
                yaw = camera.yaw * radians +
                      std::clamp(std::remainder(yaw - camera.yaw * radians, 6.28318530718f), -maximum, maximum);
                alpha = -camera.pitch * radians + std::clamp(alpha + camera.pitch * radians, -maximum, maximum);
            }
            // # Native on-foot rows at0x487AD8: firearm1+1.6*cos(alpha), melee2.5+.7*cos(alpha); both clamp pitch to -10..45degrees.
            alpha = std::clamp(alpha, -10.0f * radians, 45.0f * radians);
            const float distance = melee ? 2.5f + .7f * std::cos(alpha) : 1.0f + 1.6f * std::cos(alpha);
            const Point forward{std::cos(alpha) * std::cos(yaw), std::cos(alpha) * std::sin(yaw),
                                std::sin(alpha)};
            camera.target = pivot;
            camera.stringEye = sub(pivot, mul(forward, distance));
            const float fraction =
                collisionEnabled ? StoriesCameraVisibility(world, pivot, camera.stringEye) : 1.0f;
            camera.distance = std::max(.03f, distance * fraction);
            camera.eye = sub(pivot, mul(forward, camera.distance));
            camera.yaw = std::remainder(yaw / radians, 360.0f);
            camera.pitch = -alpha / radians;
            camera.fieldOfView = 2.0f * std::atan(tangent / camera.aspectRatio) / radians;
            camera.refocusing = false;
            camera.nativeLockActive = true;
            camera.nativeFollowPedActive = false;
            return;
        }
    }
    if (camera.nativeLockActive)
        camera.fieldOfView = 70;
    camera.nativeLockActive = false;
    const bool nativeFollow = nativeFollowPed && camera.aimPlayerRootValid &&
                              finite(camera.aimPlayerRoot) && !camera.aimLocked;
    const Point target = nativeFollow ? add(camera.aimPlayerRoot, {0, 0, .6f}) : add(player, {0, 0, 1.0f});
    if (length(sub(target, camera.target)) > 20) {
        resetKeepingInputs();
    }
    if (nativeFollow && !camera.nativeFollowPedActive) {
        // # Native mode 4 initializes its alpha to -0.15 radians (0x29E464).
        camera.pitch = .15f / radians;
        camera.distance = camera.requestedDistance;
    }
    camera.nativeFollowPedActive = nativeFollow;
    const Point fromEye = sub(target, camera.stringEye);
    if (std::hypot(fromEye.x, fromEye.y) > 0.01f)
        camera.yaw = std::atan2(fromEye.y, fromEye.x) / radians;
    camera.target.x = target.x;
    camera.target.y = target.y;
    if (nativeFollow)
        camera.target.z = target.z;
    else
        camera.target.z += (target.z - camera.target.z) * (1 - std::exp(-12 * dt));
    const bool looking =
        input.up || input.down || input.left || input.right || input.yawDelta != 0 || input.pitchDelta != 0;
    if (looking)
        camera.refocusing = false;
    else if (input.refocus)
        camera.refocusing = true;
    auto orbit = input;
    orbit.refocus = false;
    const auto manual = MoveGameCamera(camera.yaw, camera.pitch, heading, orbit, dt);
    camera.yaw = manual.yaw;
    camera.pitch = manual.pitch;
    if (camera.refocusing) {
        const float delta = std::remainder(heading - camera.yaw, 360.0f);
        const float blend = 1 - std::exp(-10 * dt);
        camera.yaw += delta * blend;
        camera.pitch += (0 - camera.pitch) * blend;
        if (std::fabs(delta) < 0.05f && std::fabs(camera.pitch) < 0.05f)
            camera.refocusing = false;
    }
    camera.yaw = std::remainder(camera.yaw, 360.0f);
    camera.stringEye = desiredEye(camera);
    // # 0x29EF54-0x29F024 projects one normalized direction from the native pivot. The legacy camera's extra 0.75 height is not on that ray.
    if (nativeFollow)
        camera.stringEye.z -= .75f;
    const float safeDistance =
        camera.requestedDistance *
        (collisionEnabled ? StoriesCameraVisibility(world, camera.target, camera.stringEye) : 1.0f);
    // # Obstruction shortens immediately; recovery eases out to avoid a camera pop.
    camera.distance = safeDistance < camera.distance
                          ? safeDistance
                          : camera.distance + (safeDistance - camera.distance) * (1 - std::exp(-4 * dt));
    camera.distance = std::max(0.03f, camera.distance);
    camera.eye = add(camera.target, mul(sub(camera.stringEye, camera.target),
                                        camera.distance / std::max(0.03f, camera.requestedDistance)));
}

float TraceNativeGround(const CWorld& world, const Point& start, const Point& end, uint8_t& surface,
                        Point* normal) {
    surface = 0;
    if (normal)
        *normal = {0, 0, 1};
    return traceNativeSegment(world, start, end, false, &surface, normal);
}

CDeathGround FindPedGround(const CWorld& world, const CModelFile& model, const CVector& feet, float heading,
                           float height, float width) {
    if (!finite(feet) || !std::isfinite(height) || height <= 0)
        return {};
    // # Start within a step of the feet. A longer ray from above the head can select a balcony or the underside of stairs on the next floor.
    const Point top{feet.x, feet.y, feet.z + .25f}, bottom{feet.x, feet.y, feet.z - height};
    Point normal{};
    const float hit =
        traceNativeSegment(world, top, bottom, false, nullptr, &normal, true, true, 0xFFFF, true, true);
    if (!(hit >= 0 && hit < 1) || !finite(normal) || normal.z < .5f)
        return {};
    std::array<float, 16> frame;
    if (!StandingPedWorldFrame(model, feet, heading, height, frame, width))
        return {};
    const float floorZ = top.z + hit * (bottom.z - top.z);
    const float nz = normal.z * frame[10];
    const float nx = normal.x * frame[0] + normal.y * frame[1];
    const float ny = normal.x * frame[4] + normal.y * frame[5];
    const float offset =
        normal.x * (feet.x - frame[12]) + normal.y * (feet.y - frame[13]) + normal.z * (floorZ - frame[14]);
    return {-nx / nz, -ny / nz, offset / nz, true};
}

CDeathGround FindDeathGround(const CDtzArchive& archive, bool onFoot, const CModelFile& model,
                             const CVector& feet, float heading, float height, float width) {
    if (!onFoot || !archive.isPsp() || archive.gameVariant() != eDtzGameVariant::Vcs ||
        !model.hasNativePspSkinPalette())
        return {};
    return FindPedGround(archive.nativeWorld(), model, feet, heading, height, width);
}
float TraceNativeVehicleGround(const CWorld& world, const Point& start, const Point& end, uint8_t& surface,
                               Point* normal) {
    surface = 0;
    if (normal)
        *normal = {0, 0, 1};
    // # Wheel lines use the same collision-enabled entities as the chassis.
    return traceNativeSegment(world, start, end, false, &surface, normal, true, true, 0x3FFF, true, true);
}
float TraceNativeMapGround(const CWorld& world, const Point& start, const Point& end) {
    // # 196778 -> 192360: buildings 0/4/14/18, dummies 30/34; objects are off.
    return traceNativeSegment(world, start, end, false, nullptr, nullptr, true, true, 0x3063, false, true);
}
float TraceNativeMapGroundExcluding(const CWorld& world, const Point& start, const Point& end,
                                    uint32_t poolHeader, uint32_t poolIndex) {
    return traceNativeSegment(world, start, end, false, nullptr, nullptr, true, true, 0x3063, false, true,
                              false, true, poolHeader, poolIndex);
}
float TraceNativeTrafficSurface(const CWorld& world, const Point& start, const Point& end, uint8_t& surface,
                                Point& normal) {
    surface = 0;
    normal = {0, 0, 1};
    // # VCS GenerateOneRandomCar queries buildings and dummies, with objects off.
    return traceNativeSegment(world, start, end, false, &surface, &normal, true, true, 0x3063, false, true,
                              false, false);
}
float TraceNativeBuildingGround(const CWorld& world, const Point& start, const Point& end, Point& normal) {
    normal = {0, 0, 1};
    return traceNativeSegment(world, start, end, false, nullptr, &normal, true, false, 0xFFFF, false, true);
}
float TraceNativeBuildings(const CWorld& world, const Point& start, const Point& end) {
    // # CCoronas::Update uses buildings only: VCS 27C140 -> 18FC88.
    return traceNativeSegment(world, start, end, false, nullptr, nullptr, true, false, 0x63, false, true);
}

#include "src/entities/PhysicalMove.h"

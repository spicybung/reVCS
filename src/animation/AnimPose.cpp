// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "AnimPose.h"
#include "src/peds/SkinPalette.h"

#include <algorithm>
#include <cmath>

namespace VcsPreview {

// # Leeds animation rotations

static CQuat QuatFromAnimXyzw(float qx, float qy, float qz, float qw) {
    // # Leeds ANIM stores quaternion components as X,Y,Z,W. CQuat stores W,X,Y,Z.
    return {qw, qx, qy, qz};
}

CQuat normalizeVcsQuat(CQuat q) {
    float length = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (!std::isfinite(length) || length < 0.00001f) return {};
    q.x /= length;
    q.y /= length;
    q.z /= length;
    q.w /= length;
    return q;
}

static CQuat multiplyVcsQuatRaw(const CQuat& a, const CQuat& b) {
    CQuat out;
    out.w = a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z;
    out.x = a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y;
    out.y = a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x;
    out.z = a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w;
    return out;
}

CQuat multiplyVcsQuat(const CQuat& a, const CQuat& b) {
    return normalizeVcsQuat(multiplyVcsQuatRaw(a, b));
}

CQuat conjugateVcsQuat(const CQuat& q) {
    CQuat out;
    out.x = -q.x;
    out.y = -q.y;
    out.z = -q.z;
    out.w = q.w;
    return out;
}

CQuat modelBoneBindWorldRotation(const CModelBone& bone) {
    CQuat q;
    q.x = bone.worldRotationX;
    q.y = bone.worldRotationY;
    q.z = bone.worldRotationZ;
    q.w = bone.worldRotationW;
    if (!bone.hasWorldRotation) {
        return {};
    }
    return normalizeVcsQuat(q);
}

CQuat modelBoneBindLocalRotation(const CModelBone& bone) {
    CQuat q;
    q.x = bone.localRotationX;
    q.y = bone.localRotationY;
    q.z = bone.localRotationZ;
    q.w = bone.localRotationW;
    if (!bone.hasLocalRotation) {
        return {};
    }
    return normalizeVcsQuat(q);
}

CModelPoint rotatePointByQuat(const CQuat& q, const CModelPoint& p) {
    CQuat v;
    v.x = p.x;
    v.y = p.y;
    v.z = p.z;
    v.w = 0.0f;

    CQuat inv;
    inv.x = -q.x;
    inv.y = -q.y;
    inv.z = -q.z;
    inv.w = q.w;

    CQuat rotated = multiplyVcsQuatRaw(multiplyVcsQuatRaw(q, v), inv);
    return CModelPoint{rotated.x, rotated.y, rotated.z};
}

CModelPoint addVcsPoint(const CModelPoint& a, const CModelPoint& b) {
    return CModelPoint{a.x + b.x, a.y + b.y, a.z + b.z};
}

CModelPoint subtractVcsPoint(const CModelPoint& a, const CModelPoint& b) {
    return CModelPoint{a.x - b.x, a.y - b.y, a.z - b.z};
}

CModelPoint scaleVcsPoint(const CModelPoint& a, float scale) {
    return CModelPoint{a.x * scale, a.y * scale, a.z * scale};
}

// # BLeeds bone names and animation channels

static std::string LowerAscii(const std::string& text) {
    std::string out = text;
    for (char& ch : out) {
        if (ch >= 'A' && ch <= 'Z') ch = char(ch - 'A' + 'a');
    }
    return out;
}

static void replaceAllVcsAscii(std::string& value, const std::string& oldText, const std::string& newText) {
    if (oldText.empty()) return;
    size_t pos = 0;
    while ((pos = value.find(oldText, pos)) != std::string::npos) {
        value.replace(pos, oldText.size(), newText);
        pos += newText.size();
    }
}

std::string normalizeBoneLookupName(const std::string& text) {
    std::string lower = LowerAscii(text);
    for (char& ch : lower) {
        if (ch == ' ' || ch == '-' || ch == '.') ch = '_';
    }
    while (lower.find("__") != std::string::npos) replaceAllVcsAscii(lower, "__", "_");

    if (lower.rfind("bip01_", 0) == 0) lower = lower.substr(6);
    if (lower == "scene_root" || lower == "pivots" || lower == "male_base" || lower == "female_base" ||
        lower == "male_base01" || lower == "female_base01") {
        lower = "root";
    }

    replaceAllVcsAscii(lower, "right_", "r_");
    replaceAllVcsAscii(lower, "left_", "l_");
    replaceAllVcsAscii(lower, "upper_arm", "upperarm");
    replaceAllVcsAscii(lower, "lower_arm", "forearm");
    replaceAllVcsAscii(lower, "lowerarm", "forearm");
    replaceAllVcsAscii(lower, "shin", "calf");

    return lower;
}

static uint32_t bleedsDirectIdFromNormalizedBoneName(const std::string& name) {
    if (name == "root") return 0;
    if (name == "pelvis") return 1;
    if (name == "spine") return 2;
    if (name == "spine1") return 3;
    if (name == "neck") return 4;
    if (name == "head") return 5;
    if (name == "r_clavicle") return 21;
    if (name == "r_upperarm") return 22;
    if (name == "r_forearm") return 23;
    if (name == "r_hand") return 24;
    if (name == "r_finger") return 25;
    if (name == "l_clavicle") return 31;
    if (name == "l_upperarm") return 32;
    if (name == "l_forearm") return 33;
    if (name == "l_hand") return 34;
    if (name == "l_finger") return 35;
    if (name == "l_thigh") return 41;
    if (name == "l_calf") return 42;
    if (name == "l_foot") return 43;
    if (name == "l_toe0" || name == "l_toe") return 54;
    if (name == "r_thigh") return 51;
    if (name == "r_calf") return 52;
    if (name == "r_foot") return 53;
    if (name == "r_toe0" || name == "r_toe") return 55;
    if (name == "jaw") return 8;
    return 0xFFFFFFFFu;
}

uint32_t bleedsDirectIdForModelBone(const CModelBone& bone) {
    uint32_t byName = bleedsDirectIdFromNormalizedBoneName(normalizeBoneLookupName(bone.name));
    if (byName != 0xFFFFFFFFu) return byName;
    if (bone.boneId != 0xFFFFFFFFu && bone.boneId != 255u) return bone.boneId;
    return 0xFFFFFFFFu;
}

bool bleedsDirectIdIsLowerBody(uint32_t directId) {
    return directId == 41u || directId == 42u || directId == 43u || directId == 54u || directId == 2000u ||
           directId == 51u || directId == 52u || directId == 53u || directId == 55u || directId == 2001u;
}

bool stringLooksWeaponAnimName(const std::string& text) {
    std::string name = LowerAscii(text);
    return name.find("weapon") != std::string::npos ||
           name.find("ak") != std::string::npos ||
           name.find("m4") != std::string::npos ||
           name.find("uzi") != std::string::npos ||
           name.find("pistol") != std::string::npos ||
           name.find("colt") != std::string::npos ||
           name.find("python") != std::string::npos ||
           name.find("tec") != std::string::npos ||
           name.find("m60") != std::string::npos ||
           name.find("shotgun") != std::string::npos ||
           name.find("rifle") != std::string::npos ||
           name.find("sniper") != std::string::npos ||
           name.find("rocket") != std::string::npos ||
           name.find("grenade") != std::string::npos ||
           name.find("flame") != std::string::npos ||
           name.find("chainsaw") != std::string::npos ||
           name.find("csaw") != std::string::npos ||
           name.find("knife") != std::string::npos ||
           name.find("sword") != std::string::npos ||
           name.find("bat") != std::string::npos ||
           name.find("baseball") != std::string::npos;
}

const CAnimTrack* findAnimTrackForModelBone(
    const std::vector<CAnimTrack>& tracks, const CModelBone& bone
) {
    if (tracks.empty()) return nullptr;

    uint32_t directId = bleedsDirectIdForModelBone(bone);
    if (directId != 0xFFFFFFFFu && directId != 255u) {
        for (const auto& track : tracks) {
            if (track.boneId == directId && track.boneId != 255u) return &track;
        }
    }

    std::string boneName = normalizeBoneLookupName(bone.name);

    for (const auto& track : tracks) {
        if (normalizeBoneLookupName(track.name) == boneName) return &track;
    }

    return nullptr;
}

// # Bind positions and the mesh preview bounds

bool boneHasVisiblePreviewPosition(const CModelBone& bone) {
    if (!bone.hasPreviewPosition) return false;
    if (bone.previewPositionSource.find("hidden") != std::string::npos) return false;
    if (bone.previewPositionSource.find("not drawn") != std::string::npos) return false;
    return true;
}

CModelPoint displayBonePosition(const CModelBone& bone) {
    if (bone.hasPreviewPosition) return bone.previewPosition;
    if (bone.hasComposedPosition) return bone.composedPosition;
    if (bone.hasLocalPosition) return bone.localPosition;
    return bone.worldPosition;
}

static bool modelBoneWorldPositionIsUseful(const CModelBone& bone) {
    if (!bone.hasWorldPosition) return false;
    if (!std::isfinite(bone.worldPosition.x) ||
        !std::isfinite(bone.worldPosition.y) ||
        !std::isfinite(bone.worldPosition.z)) {
        return false;
    }

    float worldLengthSq =
        bone.worldPosition.x * bone.worldPosition.x +
        bone.worldPosition.y * bone.worldPosition.y +
        bone.worldPosition.z * bone.worldPosition.z;

    return worldLengthSq > 0.0000001f;
}

CModelPoint rawBoneBindPosition(const CModelBone& bone) {
    if (modelBoneWorldPositionIsUseful(bone)) return bone.worldPosition;

    if (bone.hasComposedPosition) return bone.composedPosition;
    if (bone.hasPreviewPosition) return bone.previewPosition;
    if (bone.hasLocalPosition) return bone.localPosition;
    if (bone.hasWorldPosition) return bone.worldPosition;
    return displayBonePosition(bone);
}

bool modelUsesPreviewSpaceBindPositions(const std::vector<CModelBone>& bones) {
    if (bones.empty()) return false;

    uint32_t usefulWorldPositions = 0;
    uint32_t previewSpacePositions = 0;
    uint32_t decodedMeshSpaceHints = 0;

    for (const CModelBone& bone : bones) {
        if (modelBoneWorldPositionIsUseful(bone)) {
            usefulWorldPositions++;
        }

        if (bone.hasPreviewPosition || bone.hasComposedPosition) {
            previewSpacePositions++;
        }

        if (bone.previewPositionSource.find("model coordinates") != std::string::npos ||
            bone.previewPositionSource.find("skin-weight centroid") != std::string::npos) {
            decodedMeshSpaceHints++;
        }
    }

    return usefulWorldPositions == 0u &&
           previewSpacePositions >= std::max<uint32_t>(4u, uint32_t(bones.size() / 2u)) &&
           decodedMeshSpaceHints >= std::max<uint32_t>(2u, uint32_t(bones.size() / 4u));
}

static float robustQuantileFloat(std::vector<float> values, double q) {
    if (values.empty()) return 0.0f;
    std::sort(values.begin(), values.end());
    double scaled = q * double(values.size() - 1);
    size_t lo = size_t(std::floor(scaled));
    size_t hi = size_t(std::ceil(scaled));
    float t = float(scaled - double(lo));
    return values[lo] * (1.0f - t) + values[hi] * t;
}

bool computePreviewBindAffine(
    const std::vector<CModelBone>& bones,
    const std::vector<CModelPoint>& sourcePoints,
    CPreviewBindAffine& affine
) {
    affine = {};

    if (sourcePoints.empty() || bones.empty()) return false;

    std::vector<float> xs;
    std::vector<float> ys;
    std::vector<float> zs;
    xs.reserve(sourcePoints.size());
    ys.reserve(sourcePoints.size());
    zs.reserve(sourcePoints.size());

    for (const CModelPoint& point : sourcePoints) {
        if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z)) continue;
        xs.push_back(point.x);
        ys.push_back(point.y);
        zs.push_back(point.z);
    }

    if (xs.empty() || ys.empty() || zs.empty()) return false;

    affine.meshMin = CModelPoint{
        robustQuantileFloat(xs, 0.005),
        robustQuantileFloat(ys, 0.005),
        robustQuantileFloat(zs, 0.005)
    };
    affine.meshMax = CModelPoint{
        robustQuantileFloat(xs, 0.995),
        robustQuantileFloat(ys, 0.995),
        robustQuantileFloat(zs, 0.995)
    };

    bool haveRawBounds = false;
    for (const CModelBone& bone : bones) {
        if (!bone.hasWorldPosition && !bone.hasLocalPosition) continue;
        CModelPoint p = rawBoneBindPosition(bone);
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) continue;

        if (!haveRawBounds) {
            affine.rawMin = p;
            affine.rawMax = p;
            haveRawBounds = true;
        } else {
            affine.rawMin.x = std::min(affine.rawMin.x, p.x);
            affine.rawMin.y = std::min(affine.rawMin.y, p.y);
            affine.rawMin.z = std::min(affine.rawMin.z, p.z);
            affine.rawMax.x = std::max(affine.rawMax.x, p.x);
            affine.rawMax.y = std::max(affine.rawMax.y, p.y);
            affine.rawMax.z = std::max(affine.rawMax.z, p.z);
        }
    }

    if (!haveRawBounds) return false;

    if (std::fabs(affine.meshMax.x - affine.meshMin.x) < 0.00001f ||
        std::fabs(affine.meshMax.y - affine.meshMin.y) < 0.00001f ||
        std::fabs(affine.meshMax.z - affine.meshMin.z) < 0.00001f ||
        std::fabs(affine.rawMax.x - affine.rawMin.x) < 0.00001f ||
        std::fabs(affine.rawMax.y - affine.rawMin.y) < 0.00001f ||
        std::fabs(affine.rawMax.z - affine.rawMin.z) < 0.00001f) {
        return false;
    }

    affine.valid = true;
    return true;
}

static CModelPoint mapAffineAxisPoint(
    const CModelPoint& point,
    const CModelPoint& sourceMin,
    const CModelPoint& sourceMax,
    const CModelPoint& targetMin,
    const CModelPoint& targetMax
) {
    auto axis = [](float value, float srcMin, float srcMax, float dstMin, float dstMax) -> float {
        float span = std::max(0.00001f, srcMax - srcMin);
        float t = (value - srcMin) / span;
        return dstMin + t * (dstMax - dstMin);
    };

    return CModelPoint{
        axis(point.x, sourceMin.x, sourceMax.x, targetMin.x, targetMax.x),
        axis(point.y, sourceMin.y, sourceMax.y, targetMin.y, targetMax.y),
        axis(point.z, sourceMin.z, sourceMax.z, targetMin.z, targetMax.z)
    };
}

CModelPoint previewPointToRawBindSpace(const CPreviewBindAffine& affine, const CModelPoint& point) {
    if (!affine.valid) return point;
    return mapAffineAxisPoint(point, affine.meshMin, affine.meshMax, affine.rawMin, affine.rawMax);
}

CModelPoint rawBindPointToPreviewSpace(const CPreviewBindAffine& affine, const CModelPoint& point) {
    if (!affine.valid) return point;
    return mapAffineAxisPoint(point, affine.rawMin, affine.rawMax, affine.meshMin, affine.meshMax);
}

// # Sampling an animation at the current playback time

static float wrappedAnimTime(float seconds, float duration) {
    if (!std::isfinite(duration) || duration <= 0.0001f) {
        duration = 1.0f;
    }

    if (!std::isfinite(seconds)) {
        seconds = 0.0f;
    }

    while (seconds < 0.0f) {
        seconds += duration;
    }

    while (seconds > duration) {
        seconds -= duration;
    }

    return seconds;
}

bool sampleAnimTrackTransform(
    const CAnimTrack& track,
    float seconds,
    float duration,
    CQuat& q,
    CModelPoint& translation
) {
    q = {};
    translation = {};
    if (track.keys.empty()) return false;

    seconds = wrappedAnimTime(seconds, duration);

    const CAnimKey* a = &track.keys.front();
    const CAnimKey* b = &track.keys.back();

    for (size_t i = 0; i < track.keys.size(); ++i) {
        if (track.keys[i].time <= seconds) a = &track.keys[i];
        if (track.keys[i].time >= seconds) {
            b = &track.keys[i];
            break;
        }
    }

    float span = std::max(0.0001f, b->time - a->time);
    float factor = std::max(0.0f, std::min(1.0f, (seconds - a->time) / span));

    CQuat qa = QuatFromAnimXyzw(a->qx, a->qy, a->qz, a->qw);
    CQuat qb = QuatFromAnimXyzw(b->qx, b->qy, b->qz, b->qw);

    if ((qa.x * qb.x + qa.y * qb.y + qa.z * qb.z + qa.w * qb.w) < 0.0f) {
        qb.x = -qb.x;
        qb.y = -qb.y;
        qb.z = -qb.z;
        qb.w = -qb.w;
    }

    q.x = qa.x * (1.0f - factor) + qb.x * factor;
    q.y = qa.y * (1.0f - factor) + qb.y * factor;
    q.z = qa.z * (1.0f - factor) + qb.z * factor;
    q.w = qa.w * (1.0f - factor) + qb.w * factor;
    q = normalizeVcsQuat(q);

    translation.x = a->tx * (1.0f - factor) + b->tx * factor;
    translation.y = a->ty * (1.0f - factor) + b->ty * factor;
    translation.z = a->tz * (1.0f - factor) + b->tz * factor;

    return std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z) && std::isfinite(q.w) &&
           std::isfinite(translation.x) && std::isfinite(translation.y) && std::isfinite(translation.z);
}

// # Bone segments and mesh deformation

static float dotVcsPoint(const CModelPoint& a, const CModelPoint& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

float lengthSqVcsPoint(const CModelPoint& a) {
    return dotVcsPoint(a, a);
}

float lengthVcsPoint(const CModelPoint& a) {
    return std::sqrt(std::max(0.0f, lengthSqVcsPoint(a)));
}

CModelPoint crossVcsPoint(const CModelPoint& a, const CModelPoint& b) {
    return CModelPoint{
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    };
}

CModelPoint normalizeVcsPoint(const CModelPoint& a, const CModelPoint& fallback) {
    float length = lengthVcsPoint(a);
    if (!std::isfinite(length) || length < 0.00001f) return fallback;
    return scaleVcsPoint(a, 1.0f / length);
}

static CModelPoint choosePerpendicularAxis(const CModelPoint& axis) {
    CModelPoint xAxis{1.0f, 0.0f, 0.0f};
    CModelPoint yAxis{0.0f, 1.0f, 0.0f};
    CModelPoint zAxis{0.0f, 0.0f, 1.0f};

    CModelPoint candidate = crossVcsPoint(axis, zAxis);
    if (lengthSqVcsPoint(candidate) > 0.0001f) return normalizeVcsPoint(candidate, xAxis);

    candidate = crossVcsPoint(axis, yAxis);
    if (lengthSqVcsPoint(candidate) > 0.0001f) return normalizeVcsPoint(candidate, xAxis);

    return xAxis;
}

CModelPoint mapPointFromBindSegmentToAnimatedSegment(
    const CModelPoint& point,
    const CModelPoint& bindA,
    const CModelPoint& bindB,
    const CModelPoint& animA,
    const CModelPoint& animB
) {
    CModelPoint bindVector = subtractVcsPoint(bindB, bindA);
    CModelPoint animVector = subtractVcsPoint(animB, animA);

    float bindLength = std::max(0.0001f, lengthVcsPoint(bindVector));
    float animLength = std::max(0.0001f, lengthVcsPoint(animVector));

    CModelPoint bindAxis = normalizeVcsPoint(bindVector, CModelPoint{0.0f, 0.0f, 1.0f});
    CModelPoint animAxis = normalizeVcsPoint(animVector, bindAxis);

    CModelPoint bindSide = choosePerpendicularAxis(bindAxis);
    CModelPoint bindUp = normalizeVcsPoint(crossVcsPoint(bindAxis, bindSide), CModelPoint{0.0f, 1.0f, 0.0f});

    CModelPoint animSide = choosePerpendicularAxis(animAxis);
    CModelPoint animUp = normalizeVcsPoint(crossVcsPoint(animAxis, animSide), CModelPoint{0.0f, 1.0f, 0.0f});

    CModelPoint relative = subtractVcsPoint(point, bindA);
    float along = dotVcsPoint(relative, bindAxis);
    float side = dotVcsPoint(relative, bindSide);
    float up = dotVcsPoint(relative, bindUp);

    float normalizedAlong = along / bindLength;
    CModelPoint animatedBase = addVcsPoint(animA, scaleVcsPoint(animAxis, normalizedAlong * animLength));

    return addVcsPoint(
        addVcsPoint(animatedBase, scaleVcsPoint(animSide, side)),
        scaleVcsPoint(animUp, up)
    );
}

float distanceSqPointToSegment(
    const CModelPoint& point,
    const CModelPoint& a,
    const CModelPoint& b,
    float& outT
) {
    CModelPoint ab = subtractVcsPoint(b, a);
    float abLengthSq = lengthSqVcsPoint(ab);
    if (abLengthSq < 0.000001f) {
        outT = 0.0f;
        return lengthSqVcsPoint(subtractVcsPoint(point, a));
    }

    outT = dotVcsPoint(subtractVcsPoint(point, a), ab) / abLengthSq;
    outT = std::max(0.0f, std::min(1.0f, outT));

    CModelPoint closest = addVcsPoint(a, scaleVcsPoint(ab, outT));
    return lengthSqVcsPoint(subtractVcsPoint(point, closest));
}

bool boneSegmentIsUsefulForMeshDeform(const CModelBone& bone, const CModelBone& parentBone) {
    if (!boneHasVisiblePreviewPosition(bone)) return false;
    if (!boneHasVisiblePreviewPosition(parentBone)) return false;

    std::string name = normalizeBoneLookupName(bone.name);
    if (name == "root" || name == "pivots" || name == "male_base" || name == "female_base" || name == "scene_root") {
        return false;
    }

    return true;
}

static const char* pedSkinPaletteNameFromIndex(
    uint32_t skinPaletteIndex,
    ePedSkinPaletteKind kind,
    const std::vector<CModelBone>& bones
) {
    if (kind == ePedSkinPaletteKind::CanonicalVcs) {
        return reVCS::skinBoneName(skinPaletteIndex);
    }

    if (kind == ePedSkinPaletteKind::ImportedHierarchy) {
        if (skinPaletteIndex < bones.size()) {
            return bones[skinPaletteIndex].name.c_str();
        }

        return nullptr;
    }

    return nullptr;
}

ePedSkinPaletteKind detectPedSkinPaletteKindForCurrentModel(
    bool useBoneIndices,
    const std::vector<CModelBone>& bones
) {
    if (useBoneIndices) {
        return ePedSkinPaletteKind::ImportedHierarchy;
    }

    return ePedSkinPaletteKind::CanonicalVcs;
}

uint32_t findModelBoneIndexForSkinPaletteIndex(
    uint32_t skinPaletteIndex,
    const std::vector<CModelBone>& bones,
    ePedSkinPaletteKind kind
) {
    const char* paletteName = pedSkinPaletteNameFromIndex(skinPaletteIndex, kind, bones);
    if (paletteName == nullptr) {
        return 0xFFFFFFFFu;
    }

    if (kind == ePedSkinPaletteKind::ImportedHierarchy) {
        if (skinPaletteIndex < bones.size()) {
            return skinPaletteIndex;
        }

        return 0xFFFFFFFFu;
    }

    std::string targetName = normalizeBoneLookupName(paletteName);

    for (uint32_t boneIndex = 0; boneIndex < bones.size(); ++boneIndex) {
        if (normalizeBoneLookupName(bones[boneIndex].name) == targetName) {
            return boneIndex;
        }
    }

    uint32_t targetDirectId = bleedsDirectIdFromNormalizedBoneName(targetName);
    if (targetDirectId != 0xFFFFFFFFu) {
        for (uint32_t boneIndex = 0; boneIndex < bones.size(); ++boneIndex) {
            if (bleedsDirectIdForModelBone(bones[boneIndex]) == targetDirectId) {
                return boneIndex;
            }
        }
    }

    return 0xFFFFFFFFu;
}

static float distancePointToBoneSegment(
    const CModelPoint& point,
    uint32_t modelBoneIndex,
    const std::vector<CModelBone>& bones
) {
    if (modelBoneIndex >= bones.size()) {
        return 1000000.0f;
    }

    CModelPoint bonePosition = displayBonePosition(bones[modelBoneIndex]);
    CModelPoint segmentStart = bonePosition;
    CModelPoint segmentEnd = bonePosition;

    const CModelBone& bone = bones[modelBoneIndex];
    if (bone.parentIndex != 0xFFFFFFFFu && bone.parentIndex < bones.size()) {
        segmentStart = displayBonePosition(bones[bone.parentIndex]);
    } else {
        for (const CModelBone& child : bones) {
            if (child.parentIndex == modelBoneIndex) {
                segmentEnd = displayBonePosition(child);
                break;
            }
        }
    }

    CModelPoint segment = subtractVcsPoint(segmentEnd, segmentStart);
    float segmentLengthSq = segment.x * segment.x + segment.y * segment.y + segment.z * segment.z;

    if (segmentLengthSq <= 0.0000001f) {
        return lengthVcsPoint(subtractVcsPoint(point, bonePosition));
    }

    CModelPoint pointDelta = subtractVcsPoint(point, segmentStart);
    float t = (pointDelta.x * segment.x + pointDelta.y * segment.y + pointDelta.z * segment.z) / segmentLengthSq;
    t = std::max(0.0f, std::min(1.0f, t));

    CModelPoint closest;
    closest.x = segmentStart.x + segment.x * t;
    closest.y = segmentStart.y + segment.y * t;
    closest.z = segmentStart.z + segment.z * t;

    return lengthVcsPoint(subtractVcsPoint(point, closest));
}

static float scorePedSkinPaletteKind(
    ePedSkinPaletteKind kind,
    const std::vector<CModelBone>& bones,
    const std::vector<CModelSkinWeights>& skinWeights,
    const std::vector<CModelPoint>& sourcePoints
) {
    if (bones.empty() || skinWeights.empty() || sourcePoints.empty() || skinWeights.size() != sourcePoints.size()) {
        return 1000000000.0f;
    }

    float score = 0.0f;
    float totalWeight = 0.0f;
    uint32_t usableInfluences = 0;
    uint32_t rejectedInfluences = 0;

    for (size_t vertexIndex = 0; vertexIndex < sourcePoints.size(); ++vertexIndex) {
        const CModelSkinWeights& weights = skinWeights[vertexIndex];
        if (!weights.valid || weights.influenceCount == 0u) {
            continue;
        }

        for (uint32_t influenceIndex = 0; influenceIndex < weights.influenceCount; ++influenceIndex) {
            const CModelSkinInfluence& influence = weights.influences[influenceIndex];
            if (influence.weight <= 0.00001f) {
                continue;
            }

            uint32_t modelBoneIndex = findModelBoneIndexForSkinPaletteIndex(influence.boneIndex, bones, kind);
            if (modelBoneIndex == 0xFFFFFFFFu || modelBoneIndex >= bones.size()) {
                rejectedInfluences++;
                score += 1000.0f * influence.weight;
                totalWeight += influence.weight;
                continue;
            }

            float distance = distancePointToBoneSegment(sourcePoints[vertexIndex], modelBoneIndex, bones);
            if (!std::isfinite(distance)) {
                distance = 1000.0f;
            }

            score += distance * influence.weight;
            totalWeight += influence.weight;
            usableInfluences++;
        }
    }

    if (usableInfluences == 0u || totalWeight <= 0.00001f) {
        return 1000000000.0f;
    }

    float normalizedScore = score / totalWeight;
    normalizedScore += float(rejectedInfluences) * 10.0f;
    return normalizedScore;
}

ePedSkinPaletteKind chooseBestPedSkinPaletteKind(
    bool useBoneIndices,
    const std::vector<CModelBone>& bones,
    const std::vector<CModelSkinWeights>& skinWeights,
    const std::vector<CModelPoint>& sourcePoints
) {
    if (useBoneIndices) {
        return ePedSkinPaletteKind::ImportedHierarchy;
    }
    ePedSkinPaletteKind bestKind = ePedSkinPaletteKind::CanonicalVcs;
    float bestScore = scorePedSkinPaletteKind(bestKind, bones, skinWeights, sourcePoints);

    const ePedSkinPaletteKind candidates[] = {
        ePedSkinPaletteKind::ImportedHierarchy,
    };

    for (ePedSkinPaletteKind candidate : candidates) {
        float candidateScore = scorePedSkinPaletteKind(candidate, bones, skinWeights, sourcePoints);
        if (candidateScore < bestScore) {
            bestScore = candidateScore;
            bestKind = candidate;
        }
    }

    return bestKind;
}

// # Skinning in model space

CModelPoint transformPreviewPointBySkinMatrix(
    const CModelPoint& bindPreviewPoint,
    const CPreviewSkinMatrix& matrix
) {
    CModelPoint bindLocal = rotatePointByQuat(
        conjugateVcsQuat(matrix.bindRotation),
        subtractVcsPoint(bindPreviewPoint, matrix.bindPosition)
    );

    return addVcsPoint(
        matrix.animatedPosition,
        rotatePointByQuat(matrix.animatedRotation, bindLocal)
    );
}

CModelPoint transformPreviewPointByWeightedBone(
    const CModelPoint& previewPoint,
    const CModelBone& bone,
    const CModelPoint& animatedPreviewBonePosition,
    const CQuat& animatedBoneWorldDeltaRotation
) {
    CModelPoint bindPreviewBonePosition = displayBonePosition(bone);
    CModelPoint localPoint = subtractVcsPoint(previewPoint, bindPreviewBonePosition);
    CModelPoint rotatedLocalPoint = rotatePointByQuat(animatedBoneWorldDeltaRotation, localPoint);
    return addVcsPoint(animatedPreviewBonePosition, rotatedLocalPoint);
}

CModelPoint transformRawPointByWeightedBone(
    const CModelPoint& rawPoint,
    const CModelPoint& bindRawBonePosition,
    const CModelPoint& animatedRawBonePosition,
    const CQuat& animatedBoneWorldDeltaRotation
) {
    CModelPoint localPoint = subtractVcsPoint(rawPoint, bindRawBonePosition);
    CModelPoint rotatedLocalPoint = rotatePointByQuat(animatedBoneWorldDeltaRotation, localPoint);
    return addVcsPoint(animatedRawBonePosition, rotatedLocalPoint);
}

} // namespace VcsPreview

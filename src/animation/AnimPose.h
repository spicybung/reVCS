// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "AnimManager.h"
#include "src/modelinfo/ModelInfo.h"

struct CQuat {
    float w = 1.0f;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct CPreviewBindAffine {
    bool valid = false;
    CModelPoint meshMin;
    CModelPoint meshMax;
    CModelPoint rawMin;
    CModelPoint rawMax;
};

enum class ePedSkinPaletteKind {
    CanonicalVcs,
    ImportedHierarchy,
};

struct CPreviewSkinMatrix {
    bool valid = false;
    CQuat bindRotation;
    CQuat animatedRotation;
    CModelPoint bindPosition;
    CModelPoint animatedPosition;
};

namespace VcsPreview {

CQuat normalizeVcsQuat(CQuat q);
CQuat multiplyVcsQuat(const CQuat& a, const CQuat& b);
CQuat conjugateVcsQuat(const CQuat& q);
CQuat modelBoneBindWorldRotation(const CModelBone& bone);
CQuat modelBoneBindLocalRotation(const CModelBone& bone);
CModelPoint rotatePointByQuat(const CQuat& q, const CModelPoint& p);
CModelPoint addVcsPoint(const CModelPoint& a, const CModelPoint& b);
CModelPoint subtractVcsPoint(const CModelPoint& a, const CModelPoint& b);
CModelPoint scaleVcsPoint(const CModelPoint& a, float scale);
std::string normalizeBoneLookupName(const std::string& text);
uint32_t bleedsDirectIdForModelBone(const CModelBone& bone);
bool bleedsDirectIdIsLowerBody(uint32_t directId);
bool stringLooksWeaponAnimName(const std::string& text);
const CAnimTrack* findAnimTrackForModelBone(
    const std::vector<CAnimTrack>& tracks, const CModelBone& bone
);
bool boneHasVisiblePreviewPosition(const CModelBone& bone);
CModelPoint displayBonePosition(const CModelBone& bone);
CModelPoint rawBoneBindPosition(const CModelBone& bone);
bool modelUsesPreviewSpaceBindPositions(const std::vector<CModelBone>& bones);
bool computePreviewBindAffine(
    const std::vector<CModelBone>& bones,
    const std::vector<CModelPoint>& sourcePoints,
    CPreviewBindAffine& affine
);
CModelPoint previewPointToRawBindSpace(const CPreviewBindAffine& affine, const CModelPoint& point);
CModelPoint rawBindPointToPreviewSpace(const CPreviewBindAffine& affine, const CModelPoint& point);
bool sampleAnimTrackTransform(
    const CAnimTrack& track,
    float seconds,
    float duration,
    CQuat& q,
    CModelPoint& translation
);
float lengthSqVcsPoint(const CModelPoint& a);
float lengthVcsPoint(const CModelPoint& a);
CModelPoint crossVcsPoint(const CModelPoint& a, const CModelPoint& b);
CModelPoint normalizeVcsPoint(const CModelPoint& a, const CModelPoint& fallback);
CModelPoint mapPointFromBindSegmentToAnimatedSegment(
    const CModelPoint& point,
    const CModelPoint& bindA,
    const CModelPoint& bindB,
    const CModelPoint& animA,
    const CModelPoint& animB
);
float distanceSqPointToSegment(
    const CModelPoint& point,
    const CModelPoint& a,
    const CModelPoint& b,
    float& outT
);
bool boneSegmentIsUsefulForMeshDeform(const CModelBone& bone, const CModelBone& parentBone);
ePedSkinPaletteKind detectPedSkinPaletteKindForCurrentModel(
    bool useBoneIndices,
    const std::vector<CModelBone>& bones
);
uint32_t findModelBoneIndexForSkinPaletteIndex(
    uint32_t skinPaletteIndex,
    const std::vector<CModelBone>& bones,
    ePedSkinPaletteKind kind
);
ePedSkinPaletteKind chooseBestPedSkinPaletteKind(
    bool useBoneIndices,
    const std::vector<CModelBone>& bones,
    const std::vector<CModelSkinWeights>& skinWeights,
    const std::vector<CModelPoint>& sourcePoints
);
CModelPoint transformPreviewPointBySkinMatrix(
    const CModelPoint& bindPreviewPoint,
    const CPreviewSkinMatrix& matrix
);
CModelPoint transformPreviewPointByWeightedBone(
    const CModelPoint& previewPoint,
    const CModelBone& bone,
    const CModelPoint& animatedPreviewBonePosition,
    const CQuat& animatedBoneWorldDeltaRotation
);
CModelPoint transformRawPointByWeightedBone(
    const CModelPoint& rawPoint,
    const CModelPoint& bindRawBonePosition,
    const CModelPoint& animatedRawBonePosition,
    const CQuat& animatedBoneWorldDeltaRotation
);

} // namespace VcsPreview

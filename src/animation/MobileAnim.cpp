// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "src/peds/RageDirection.h"
#include "src/peds/WeightedMovement.h"
#include "PlayerRunBank.h"
#include "MobileAnim.h"
#include "src/weapons/DeathGround.h"
#include "WeaponAnimationPolicy.h"
#include "src/modelinfo/VCSPSPBinding.h"
#include "SkinBinding.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <map>
#include <stdexcept>

thread_local bool UltraCutsceneBlend=false;

namespace {
using Matrix = std::array<double, 16>;
Matrix identity() { Matrix m{}; m[0]=m[5]=m[10]=m[15]=1.0; return m; }
Matrix multiply(const Matrix& a, const Matrix& b) {
    Matrix result{};
    for (size_t column=0; column<4; ++column)
        for (size_t row=0; row<4; ++row)
            for (size_t k=0; k<4; ++k) result[column*4+row] += a[k*4+row]*b[column*4+k];
    return result;
}
struct NormalTransform {
    std::array<double, 9> inverseTranspose{};
    double determinant = 0;
    bool invertible = false;
};

NormalTransform prepareNormalTransform(const Matrix& matrix) {
    NormalTransform result;
    result.determinant = matrix[0] * (matrix[5] * matrix[10] - matrix[9] * matrix[6]) -
        matrix[4] * (matrix[1] * matrix[10] - matrix[9] * matrix[2]) +
        matrix[8] * (matrix[1] * matrix[6] - matrix[5] * matrix[2]);
    result.invertible = std::isfinite(result.determinant) && std::abs(result.determinant) > 1e-12;
    if (result.invertible) {
        result.inverseTranspose = {
            matrix[5] * matrix[10] - matrix[9] * matrix[6],
            matrix[9] * matrix[2] - matrix[1] * matrix[10],
            matrix[1] * matrix[6] - matrix[5] * matrix[2],
            matrix[8] * matrix[6] - matrix[4] * matrix[10],
            matrix[0] * matrix[10] - matrix[8] * matrix[2],
            matrix[4] * matrix[2] - matrix[0] * matrix[6],
            matrix[4] * matrix[9] - matrix[8] * matrix[5],
            matrix[8] * matrix[1] - matrix[0] * matrix[9],
            matrix[0] * matrix[5] - matrix[4] * matrix[1]
        };
        const double reciprocal=1.0/result.determinant;
        for(auto& component:result.inverseTranspose)component*=reciprocal;
    }
    return result;
}

CModelPoint transform(const Matrix& matrix, const CModelPoint& point,
    const NormalTransform& normal) {
    CModelPoint result{
        float(matrix[0] * point.x + matrix[4] * point.y + matrix[8] * point.z + matrix[12]),
        float(matrix[1] * point.x + matrix[5] * point.y + matrix[9] * point.z + matrix[13]),
        float(matrix[2] * point.x + matrix[6] * point.y + matrix[10] * point.z + matrix[14])
    };
    TransformPs2ModelNormal(result, point, matrix.data(), false);
    if (point.hasNormal && normal.invertible) {
        const auto& values = normal.inverseTranspose;
        result.nx = float((values[0] * point.nx + values[1] * point.ny + values[2] * point.nz));
        result.ny = float((values[3] * point.nx + values[4] * point.ny + values[5] * point.nz));
        result.nz = float((values[6] * point.nx + values[7] * point.ny + values[8] * point.nz));
        result.hasNormal = true;
    }
    return result;
}

CModelPoint transform(const Matrix& m, const CModelPoint& p) {
    CModelPoint result{float(m[0]*p.x+m[4]*p.y+m[8]*p.z+m[12]),
        float(m[1]*p.x+m[5]*p.y+m[9]*p.z+m[13]),
        float(m[2]*p.x+m[6]*p.y+m[10]*p.z+m[14])};
    TransformPs2ModelNormal(result,p,m.data(),false);
    if(p.hasNormal) {
        const double determinant=m[0]*(m[5]*m[10]-m[9]*m[6])-
            m[4]*(m[1]*m[10]-m[9]*m[2])+m[8]*(m[1]*m[6]-m[5]*m[2]);
        if(std::isfinite(determinant)&&std::abs(determinant)>1e-12) {
            result.nx=float(((m[5]*m[10]-m[9]*m[6])*p.nx+
                (m[9]*m[2]-m[1]*m[10])*p.ny+(m[1]*m[6]-m[5]*m[2])*p.nz)/determinant);
            result.ny=float(((m[8]*m[6]-m[4]*m[10])*p.nx+
                (m[0]*m[10]-m[8]*m[2])*p.ny+(m[4]*m[2]-m[0]*m[6])*p.nz)/determinant);
            result.nz=float(((m[4]*m[9]-m[8]*m[5])*p.nx+
                (m[8]*m[1]-m[0]*m[9])*p.ny+(m[0]*m[5]-m[4]*m[1])*p.nz)/determinant);
            result.hasNormal=true;
        }
    }
    return result;
}
Matrix inverse(const Matrix& m) {
    const double a=m[0],b=m[4],c=m[8],d=m[1],e=m[5],f=m[9],g=m[2],h=m[6],i=m[10];
    const double determinant=a*(e*i-f*h)-b*(d*i-f*g)+c*(d*h-e*g);
    if (std::abs(determinant)<1e-12) throw std::runtime_error("Mobile bone has a singular bind matrix.");
    Matrix r=identity();
    r[0]=(e*i-f*h)/determinant; r[4]=(c*h-b*i)/determinant; r[8]=(b*f-c*e)/determinant;
    r[1]=(f*g-d*i)/determinant; r[5]=(a*i-c*g)/determinant; r[9]=(c*d-a*f)/determinant;
    r[2]=(d*h-e*g)/determinant; r[6]=(b*g-a*h)/determinant; r[10]=(a*e-b*d)/determinant;
    for(size_t row=0;row<3;++row) r[12+row]=-(r[row]*m[12]+r[4+row]*m[13]+r[8+row]*m[14]);
    return r;
}
float readFloat(const std::vector<uint8_t>& bytes,size_t offset) {
    if(offset>bytes.size() || bytes.size()-offset<4u) throw std::runtime_error("Mobile bone matrix is incomplete.");
    const uint32_t bits=uint32_t(bytes[offset])|(uint32_t(bytes[offset+1])<<8u)|(uint32_t(bytes[offset+2])<<16u)|(uint32_t(bytes[offset+3])<<24u);
    float value; std::memcpy(&value,&bits,4u);
    if(!std::isfinite(value)) throw std::runtime_error("Mobile bone matrix is not finite.");
    return value;
}
std::string normalizedName(const std::string& value) {
    std::string result;
    for(char c:value) { if(c>='A'&&c<='Z')c=char(c-'A'+'a'); if(c!=' '&&c!='_'&&c!='-'&&c!='~')result+=c; }
    if(result.compare(0,5,"bip01")==0)result.erase(0,5);
    if(result=="lfingers")result="lfinger";
    if(result=="rfingers")result="rfinger";
    return result;
}
bool unnumberedGameplayJaw(const CModelFile& model,const CModelBone& bone) {
    const auto& bones=model.armatureBones();
    return bone.retailHierarchyId==255u&&bone.boneId==8u&&model.hasNativePspSkinPalette()&&
        model.modelKind()==eModelKind::PedModel&&normalizedName(bone.name)=="jaw"&&
        bone.parentIndex<bones.size()&&normalizedName(bones[bone.parentIndex].name)=="head";
}
bool sparseVcsCutsceneJaw(const CModelFile& model,const CModelBone& jaw) {
    const auto& bones=model.armatureBones();
    if(jaw.retailHierarchyId!=8u||jaw.retailHierarchyOrdinal>=bones.size()||
        normalizedName(jaw.name)!="jawajnt"||jaw.parentIndex>=bones.size()||
        bones[jaw.parentIndex].retailHierarchyId!=5u)return false;
    constexpr std::array<uint32_t,4> sideIds{{47,48,57,58}};
    std::array<uint32_t,4> sideSlots{{UINT32_MAX,UINT32_MAX,UINT32_MAX,UINT32_MAX}};
    unsigned centralCount=0;
    for(const auto& bone:bones) {
        if(bone.retailHierarchyId==8u)++centralCount;
        for(size_t i=0;i<sideIds.size();++i)if(bone.retailHierarchyId==sideIds[i]) {
            if(sideSlots[i]!=UINT32_MAX||bone.retailHierarchyOrdinal>=bones.size()||
                bone.retailHierarchyOrdinal==jaw.retailHierarchyOrdinal)return false;
            sideSlots[i]=bone.retailHierarchyOrdinal;
        }
    }
    if(centralCount!=1u||std::find(sideSlots.begin(),sideSlots.end(),UINT32_MAX)!=sideSlots.end())return false;
    bool weightedJaw=false;
    for(const auto& skin:model.previewSkinWeights()) {
        if(!skin.valid)continue;
        for(size_t i=0;i<skin.influenceCount&&i<skin.MaxInfluences;++i) {
            const auto& influence=skin.influences[i];
            if(!(influence.weight>0.0f))continue;
            const auto slot=influence.rawMatrixIndex;
            if(std::find(sideSlots.begin(),sideSlots.end(),slot)!=sideSlots.end())return false;
            weightedJaw|=slot==jaw.retailHierarchyOrdinal;
        }
    }
    return weightedJaw;
}

bool nativeWeaponUpperBodyBone(const std::vector<CModelBone>& bones,size_t index) {
    for(size_t depth=0;index<bones.size()&&depth<bones.size();++depth) {
        const auto& bone=bones[index];
        if(bone.boneId==3u || (bone.boneId==UINT32_MAX&&normalizedName(bone.name)=="spine1"))return true;
        index=bone.parentIndex;
    }
    return false;
}
float upperBodyBoneWeight(const std::string& name) {
    if(name.find("leg")!=std::string::npos || name.find("thigh")!=std::string::npos ||
       name.find("foot")!=std::string::npos || name.find("toe")!=std::string::npos ||
       name.find("pelvis")!=std::string::npos || name.find("root")!=std::string::npos ||
       name=="hips") return 0.0f;
    if(name=="spine" || name=="spine0") return 0.2f;
    if(name=="spine1") return 0.45f;
    if(name=="spine2" || name=="spine3" || name=="chest") return 0.8f;
    if(name.find("arm")!=std::string::npos || name.find("hand")!=std::string::npos ||
       name.find("clavicle")!=std::string::npos || name.find("finger")!=std::string::npos) return 1.0f;
    if(name.find("neck")!=std::string::npos || name.find("head")!=std::string::npos ||
       name.find("jaw")!=std::string::npos) return 0.55f;
    return 0.0f;
}
float upperBodyBoneWeight(const CModelBone& bone) {
    return upperBodyBoneWeight(normalizedName(bone.name));
}

// # These names exist only for the current pose. Resolving a skeleton used to normalize every track again for every bone and every animation layer.
struct AnimationTracks {
    const std::vector<CAnimTrack>* tracks=nullptr;
    std::vector<std::string> names;
    std::map<uint32_t,const CAnimTrack*> retailTracks;
    bool strictRetail = false;
    explicit AnimationTracks(const CAnimFile* value,
        const std::vector<CAnimTrack>* selected=nullptr,
        const CModelFile* model=nullptr,bool viewer=false,bool canonical=false) : tracks(selected?selected:value?&value->tracks():nullptr) {
        if(!tracks)return;
        const bool nativeModel = model &&
            !model->isDesktopRwDff();
        // # VCS PSP 0x68E70 selects canonical bone names by the clump's skin, so skinned cutscene actors use the same binding as pedestrians.
        strictRetail = nativeModel && value && !canonical &&
            ((viewer && model->modelKind()==eModelKind::PedModel && value->nativeSequenceIdFlag()!=0) ||
                (model->hasNativePspSkinPalette() && value->usesVcsNativeSequenceIds()));
        if (strictRetail) {
            const auto& bones=model->armatureBones();
            std::vector<uint32_t> ids;
            for (const auto& bone:bones) ids.push_back(bone.retailHierarchyId);
            // # HMYST and HFORI mark their jaw as unnumbered. Bind jaw keys to it only when the normal retail ID is absent and the node is unique.
            size_t jawAlias=ids.size();
            if(value->usesVcsNativeSequenceIds()&&PspAnimation::lastOrdinal(ids,6u)==ids.size()) {
                for(size_t index=0;index<bones.size();++index) {
                    if(!unnumberedGameplayJaw(*model,bones[index]))continue;
                    if(jawAlias!=ids.size()){jawAlias=ids.size();break;}
                    jawAlias=index;
                }
            }
            // Some custom CUT exports assign ID 0 to both the actual root and
            // an unrelated scene frame. Retail's last-ID lookup would route
            // root motion to the latter. Recover only an unambiguous named
            // root; all correctly authored files retain the native lookup.
            size_t namedCutRoot=ids.size();
            if (model->modelKind()==eModelKind::CutsceneModel &&
                std::count(ids.begin(),ids.end(),0u)>1) {
                const auto& bytes=model->rawBytes();
                size_t matches=0;
                for (size_t index=0; index<bones.size(); ++index) {
                    if (ids[index]!=0u || uint64_t(bones[index].offset)+0xACu>bytes.size()) continue;
                    const size_t field=size_t(bones[index].offset)+0xA8u;
                    const uint32_t pointer=uint32_t(bytes[field]) | uint32_t(bytes[field+1])<<8u |
                        uint32_t(bytes[field+2])<<16u | uint32_t(bytes[field+3])<<24u;
                    if (!pointer || uint64_t(pointer)+5u>bytes.size()) continue;
                    std::string name;
                    for (size_t pos=pointer; pos<bytes.size() && name.size()<96u && bytes[pos]; ++pos)
                        name.push_back(char(bytes[pos]));
                    if (normalizedName(name)=="root") { namedCutRoot=index; ++matches; }
                }
                if (matches!=1u) namedCutRoot=ids.size();
            }
            for (const auto& track:*tracks) {
                if (track.keys.empty()) continue;
                const uint32_t id=(track.channelFlags & value->nativeSequenceIdFlag()) ?
                    track.tag & 255u : PspAnimation::boneId(0u,track.tag);
                size_t ordinal=PspAnimation::lastOrdinal(ids,id);
                if(id==0u&&namedCutRoot<ids.size())ordinal=namedCutRoot;
                if(id==6u&&ordinal==ids.size())ordinal=jawAlias;
                if (ordinal<ids.size()) retailTracks[bones[ordinal].index]=&track;
            }
            return;
        }
        names.reserve(tracks->size());
        for(const auto& track:*tracks)names.push_back(normalizedName(track.name));
    }
    const CAnimTrack* find(const CModelBone& bone,const std::string& name) const {
        if(!tracks)return nullptr;
        if(strictRetail) {
            const auto found=retailTracks.find(bone.index);
            return found==retailTracks.end()?nullptr:found->second;
        }
        if(bone.boneId!=0xFFFFFFFFu)for(const auto& track:*tracks)
            if(track.hasNativeBoneTag&&!track.keys.empty()&&track.boneId==bone.boneId)return &track;
        for(size_t index=0;index<tracks->size();++index)
            if(!(*tracks)[index].hasNativeBoneTag&&!(*tracks)[index].keys.empty()&&
                names[index]==name)return &(*tracks)[index];
        if(bone.boneId!=0xFFFFFFFFu)for(const auto& track:*tracks)
            if(!track.keys.empty()&&track.boneId==bone.boneId)return &track;
        return nullptr;
    }
};

bool activePoseTrack(const CAnimTrack* track, float weight, bool lockTranslation,
    bool includeScale = true) {
    return track && !track->keys.empty() && weight > 0 &&
        (((track->channelFlags & 7u) == 0) || (track->channelFlags & 1u) ||
            (includeScale && (track->channelFlags & 4u)) ||
            (!lockTranslation && (track->channelFlags & 2u)));
}

CAnimKey sample(const CAnimTrack& track,float seconds) {
    const auto& keys=track.keys;
    if(seconds<=keys.front().time)return keys.front();
    const bool fileOrderKeys = track.source == "ANPK IFP (file-order keys)";
    if (!fileOrderKeys && seconds>=keys.back().time)return keys.back();
    const auto upper = NextAnimKey(track, seconds);
    if (upper == keys.end()) return keys.back();
    const auto& b=*upper; const auto& a=*(upper-1);
    const double factor=b.time>a.time ? (seconds-a.time)/(b.time-a.time) : 0.0;
    auto blend=[&](float x,float y){return float(x+(y-x)*factor);};
    CAnimKey result;
    result.tx=blend(a.tx,b.tx); result.ty=blend(a.ty,b.ty); result.tz=blend(a.tz,b.tz);
    result.sx=blend(a.sx,b.sx); result.sy=blend(a.sy,b.sy); result.sz=blend(a.sz,b.sz);
    double qa[4]={a.qx,a.qy,a.qz,a.qw},qb[4]={b.qx,b.qy,b.qz,b.qw};
    double dot=0.0; for(size_t i=0;i<4;++i)dot+=qa[i]*qb[i];
    if(dot<0.0){for(double& value:qb)value=-value;dot=-dot;}
    double left=1.0-factor,right=factor;
    if(dot<0.9995){const double angle=std::acos(std::max(-1.0,std::min(1.0,dot))); const double sine=std::sin(angle);left=std::sin((1.0-factor)*angle)/sine;right=std::sin(factor*angle)/sine;}
    double q[4],length=0.0; for(size_t i=0;i<4;++i){q[i]=qa[i]*left+qb[i]*right;length+=q[i]*q[i];}
    length=std::sqrt(length); if(length<1e-12)throw std::runtime_error("Invalid mobile animation rotation.");
    result.qx=float(q[0]/length);result.qy=float(q[1]/length);result.qz=float(q[2]/length);result.qw=float(q[3]/length);
    return result;
}
float nativeSequenceSampleTime(const CAnimTrack& track,float seconds) {
    // # Both compressed FindKeyFrame functions begin with the interval at key1.
    return seconds+((track.keyStride==10u||track.keyStride==16u)&&!track.keys.empty()?
        track.keys.front().time:0.0f);
}
float nativeCompressedTranslationDelta(float first,float last) {
    const auto decode=[](float value) {
        const float magnitude=std::abs(value);
        return magnitude>0&&magnitude<0x1p-14f?
            std::copysign(0x1p-15f+magnitude*.5f,value):value;
    };
    const float delta=decode(last)-decode(first);
    uint32_t bits=0;
    std::memcpy(&bits,&delta,sizeof(bits));
    const int exponent=int((bits>>23)&255u)-127;
    // # VCS 0x478D78 truncate their intermediate half and flush underflow.
    bits=exponent < -14 ? bits&0x80000000u : bits&0xFFFFE000u;
    float result=0;
    std::memcpy(&result,&bits,sizeof(result));
    return result;
}
CAnimKey sampleNativeSequenceKey(const CAnimTrack& track,float seconds) {
    const float time=nativeSequenceSampleTime(track,seconds);
    auto result=sample(track,time);
    if(track.keyStride!=16u||!(track.channelFlags&2u)||track.keys.size()<2)return result;
    const auto& keys=track.keys;
    if(time<=keys.front().time)return result;
    auto upper=std::lower_bound(keys.begin()+1,keys.end(),time,
        [](const auto& key,float value){return key.time<value;});
    if(upper==keys.end())upper=keys.end()-1;
    const auto& first=*(upper-1);
    const auto& last=*upper;
    const float factor=last.time>first.time?
        std::clamp((time-first.time)/(last.time-first.time),0.0f,1.0f):0.0f;
    result.tx=first.tx+nativeCompressedTranslationDelta(first.tx,last.tx)*factor;
    result.ty=first.ty+nativeCompressedTranslationDelta(first.ty,last.ty)*factor;
    result.tz=first.tz+nativeCompressedTranslationDelta(first.tz,last.tz)*factor;
    return result;
}
Matrix poseLocalKey(const Matrix& bind,const CAnimKey& key,uint32_t channelFlags,bool lockTranslation) {
    Matrix result=bind;
    double scales[3];
    for(size_t axis=0;axis<3;++axis)scales[axis]=std::sqrt(bind[axis*4]*bind[axis*4]+bind[axis*4+1]*bind[axis*4+1]+bind[axis*4+2]*bind[axis*4+2]);
    if(channelFlags&4u){scales[0]=key.sx;scales[1]=key.sy;scales[2]=key.sz;}
    if(channelFlags&1u){
        const double x=key.qx,y=key.qy,z=key.qz,w=key.qw;
        result[0]=(1-2*(y*y+z*z))*scales[0]; result[1]=2*(x*y+z*w)*scales[0]; result[2]=2*(x*z-y*w)*scales[0];
        result[4]=2*(x*y-z*w)*scales[1]; result[5]=(1-2*(x*x+z*z))*scales[1]; result[6]=2*(y*z+x*w)*scales[1];
        result[8]=2*(x*z+y*w)*scales[2]; result[9]=2*(y*z-x*w)*scales[2]; result[10]=(1-2*(x*x+y*y))*scales[2];
    } else if(channelFlags&4u) {
        for(size_t axis=0;axis<3;++axis){const double length=std::sqrt(bind[axis*4]*bind[axis*4]+bind[axis*4+1]*bind[axis*4+1]+bind[axis*4+2]*bind[axis*4+2]);if(length<1e-12)throw std::runtime_error("Invalid mobile bind scale.");for(size_t row=0;row<3;++row)result[axis*4+row]=bind[axis*4+row]*scales[axis]/length;}
    }
    if((channelFlags&2u)&&!lockTranslation){result[12]=key.tx;result[13]=key.ty;result[14]=key.tz;}
    return result;
}
Matrix poseLocal(const Matrix& bind,const CAnimTrack& track,float seconds,bool lockTranslation) {
    const auto key=sample(track,seconds);
    return poseLocalKey(bind,key,track.channelFlags,lockTranslation);
}

Matrix blendedPoseLocal(const Matrix& bind, const CAnimTrack* first, float firstSeconds,
    const CAnimTrack* second, float secondSeconds, float weight, bool lockTranslation,
    const CAnimTrack* upper = nullptr, float upperSeconds = 0, float upperWeight = 0,
    bool nativeSequenceClock = false) {
    if (!first && !second) return bind;
    if (!first) { first=second; firstSeconds=secondSeconds; }
    if (!second) { second=first; secondSeconds=firstSeconds; }
    weight=std::clamp(weight,0.0f,1.0f);
    const CAnimKey a = nativeSequenceClock ? sampleNativeSequenceKey(*first, firstSeconds) : sample(*first, firstSeconds);
    const CAnimKey b = nativeSequenceClock ? sampleNativeSequenceKey(*second, secondSeconds) : sample(*second, secondSeconds);
    CAnimKey key;
    const auto lerp = [weight](float x, float y) { return x + (y - x) * weight; };
    key.tx = lerp(a.tx, b.tx); key.ty = lerp(a.ty, b.ty); key.tz = lerp(a.tz, b.tz);
    key.sx = lerp(a.sx, b.sx); key.sy = lerp(a.sy, b.sy); key.sz = lerp(a.sz, b.sz);
    // # Use the shortest-arc quaternion interpolation, as for RenderWare HAnim.
    double qa[4] = {a.qx, a.qy, a.qz, a.qw};
    double qb[4] = {b.qx, b.qy, b.qz, b.qw};
    double dot = 0;
    for (size_t axis = 0; axis < 4; ++axis) dot += qa[axis] * qb[axis];
    if (dot < 0) { for (double& component : qb) component = -component; dot = -dot; }
    const double angle = dot < 0.9995 ? std::acos(std::clamp(dot, -1.0, 1.0)) : 0;
    const double sine = angle > 0 ? std::sin(angle) : 1;
    const double left = angle > 0 ? std::sin((1.0 - weight) * angle) / sine : 1.0 - weight;
    const double right = angle > 0 ? std::sin(weight * angle) / sine : weight;
    double quaternion[4], length = 0;
    for (size_t axis = 0; axis < 4; ++axis) {
        quaternion[axis] = qa[axis] * left + qb[axis] * right;
        length += quaternion[axis] * quaternion[axis];
    }
    if (length < 1e-12) throw std::runtime_error("Blended animation rotation is degenerate.");
    length = std::sqrt(length);
    key.qx = float(quaternion[0] / length); key.qy = float(quaternion[1] / length);
    key.qz = float(quaternion[2] / length); key.qw = float(quaternion[3] / length);
    if (upper && (upper->channelFlags & 1u) && upperWeight > 0.0f) {
        const CAnimKey upperKey=nativeSequenceClock ?
            sampleNativeSequenceKey(*upper, upperSeconds) : sample(*upper, upperSeconds);
        double destination[4]={upperKey.qx,upperKey.qy,upperKey.qz,upperKey.qw};
        double source[4]={key.qx,key.qy,key.qz,key.qw};
        double rotationDot=0;
        for(size_t axis=0;axis<4;++axis)rotationDot+=source[axis]*destination[axis];
        if(rotationDot<0){for(double& component:destination)component=-component;rotationDot=-rotationDot;}
        const double rotationAngle=rotationDot<0.9995?std::acos(std::clamp(rotationDot,-1.0,1.0)):0;
        const double rotationSine=rotationAngle>0?std::sin(rotationAngle):1;
        const double factor=std::clamp(double(upperWeight),0.0,1.0);
        const double sourceWeight=rotationAngle>0?std::sin((1-factor)*rotationAngle)/rotationSine:1-factor;
        const double targetWeight=rotationAngle>0?std::sin(factor*rotationAngle)/rotationSine:factor;
        double blended[4],magnitude=0;
        for(size_t axis=0;axis<4;++axis){blended[axis]=source[axis]*sourceWeight+destination[axis]*targetWeight;magnitude+=blended[axis]*blended[axis];}
        if(magnitude<1e-12)throw std::runtime_error("Layered animation rotation is degenerate.");
        magnitude=std::sqrt(magnitude);
        key.qx=float(blended[0]/magnitude);key.qy=float(blended[1]/magnitude);
        key.qz=float(blended[2]/magnitude);key.qw=float(blended[3]/magnitude);
    }
    uint32_t channelFlags=first->channelFlags|second->channelFlags;
    if(upper&&upperWeight>0.0f)channelFlags|=upper->channelFlags&1u;
    return poseLocalKey(bind,key,channelFlags,lockTranslation);
}
Matrix axisRotation(double x,double y,double z,double degrees) {
    const double angle=degrees*0.0174532925199433,c=std::cos(angle),s=std::sin(angle),t=1-c;
    Matrix result=identity();
    result[0]=t*x*x+c;result[1]=t*x*y+s*z;result[2]=t*x*z-s*y;
    result[4]=t*x*y-s*z;result[5]=t*y*y+c;result[6]=t*y*z+s*x;
    result[8]=t*x*z+s*y;result[9]=t*y*z-s*x;result[10]=t*z*z+c;
    return result;
}
std::array<double,4> rotationQuaternion(const Matrix& matrix) {
    Matrix m=matrix;
    for(size_t axis=0;axis<3;++axis) {
        const double length=std::sqrt(m[axis*4]*m[axis*4]+m[axis*4+1]*m[axis*4+1]+m[axis*4+2]*m[axis*4+2]);
        if(length<1e-12)throw std::runtime_error("Aim bone has a singular rotation.");
        for(size_t row=0;row<3;++row)m[axis*4+row]/=length;
    }
    std::array<double,4> q{};
    const double trace=m[0]+m[5]+m[10];
    if(trace>0) {
        const double scale=std::sqrt(trace+1)*2;
        q={(m[6]-m[9])/scale,(m[8]-m[2])/scale,(m[1]-m[4])/scale,scale/4};
    } else {
        const size_t i=m[0]>m[5]?(m[0]>m[10]?0:2):(m[5]>m[10]?1:2);
        const size_t j=(i+1)%3,k=(i+2)%3;
        const double scale=std::sqrt(1+m[i*4+i]-m[j*4+j]-m[k*4+k])*2;
        q[i]=scale/4;q[j]=(m[j*4+i]+m[i*4+j])/scale;
        q[k]=(m[k*4+i]+m[i*4+k])/scale;q[3]=(m[j*4+k]-m[k*4+j])/scale;
    }
    return q;
}
Matrix blendNativeRotation(const Matrix& original,const Matrix& destination,float weight) {
    auto first=rotationQuaternion(original),second=rotationQuaternion(destination);
    double dot=0;for(size_t i=0;i<4;++i)dot+=first[i]*second[i];
    if(dot<0) {dot=-dot;for(auto& value:second)value=-value;}
    const double angle=dot<.9995?std::acos(std::clamp(dot,-1.0,1.0)):0;
    const double a=angle>0?std::sin((1-weight)*angle)/std::sin(angle):1-weight;
    const double b=angle>0?std::sin(weight*angle)/std::sin(angle):weight;
    double length=0;for(size_t i=0;i<4;++i) {first[i]=first[i]*a+second[i]*b;length+=first[i]*first[i];}
    length=std::sqrt(length);
    if(length<1e-12)throw std::runtime_error("Aim bone has an invalid blended rotation.");
    CAnimKey key;key.qx=float(first[0]/length);key.qy=float(first[1]/length);
    key.qz=float(first[2]/length);key.qw=float(first[3]/length);
    return poseLocalKey(original,key,1,true);
}
void applyTurnToTorso(Matrix& local,const CModelBone& bone,const CPedAimPose* aim) {
    if(bone.boneId==3u&&VcsMovement::torsoTurnLead!=0.f&&(!aim||!aim->aiming))
        local=multiply(local,axisRotation(1,0,0,VcsMovement::torsoTurnLead));
    if(bone.boneId==3u&&VcsMovement::torsoLean!=0.f&&(!aim||!aim->aiming))
        local=multiply(local,axisRotation(0,1,0,VcsMovement::torsoLean));
    if(!aim || !aim->torsoTurn.track || aim->torsoTurn.weight<=0 || bone.boneId!=3u)return;
    const auto& turn=aim->torsoTurn;
    const auto key=sampleNativeSequenceKey(*turn.track,turn.seconds);
    const Matrix rotation=poseLocalKey(local,key,1u,true);
    local=turn.weight>=1 ? rotation : blendNativeRotation(local,rotation,turn.weight);
}
// Align the displayed grip after blending. Keep both hands together for
// authored grips and pivot only the extended arm for a one-handed pose.
void alignPedGrip(const std::vector<CModelBone>& bones,std::vector<Matrix>& world,
    const Matrix& modelFrame,const CPedAimPose& aim,CAnimationTransition* transition) {
    if(!aim.aiming||!aim.state||aim.weight<=0||aim.barrel==std::array<float,3>{})return;
    const uint32_t pivotId=aim.arm&&!aim.authoredArmGrip?22u:3u;
    size_t hand=SIZE_MAX,pivot=SIZE_MAX;
    for(size_t index=0;index<bones.size();++index) {
        if(bones[index].boneId==24u)hand=index;
        if(bones[index].boneId==pivotId)pivot=index;
    }
    if(hand>=bones.size()||pivot>=bones.size())return;
    using Vector=std::array<double,3>;
    const auto dot=[](const Vector& a,const Vector& b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];};
    const auto& grip=world[hand];
    Vector direction{},offset{},target{};
    for(size_t axis=0;axis<3;++axis) {
        for(size_t column=0;column<3;++column) {
            direction[axis]+=grip[column*4+axis]*aim.barrel[column];
            offset[axis]+=grip[column*4+axis]*aim.muzzle[column];
        }
        offset[axis]+=grip[12+axis]-world[pivot][12+axis];
    }
    const double length=std::sqrt(dot(direction,direction));
    if(!(length>1e-8))return;
    for(double& component:direction)component/=length;
    const auto toSkeleton=inverse(modelFrame);
    bool useDirection=true;
    if(aim.hasModelTarget) {
        for(size_t axis=0;axis<3;++axis) {
            target[axis]=toSkeleton[12+axis]-world[pivot][12+axis];
            for(size_t column=0;column<3;++column)
                target[axis]+=toSkeleton[column*4+axis]*aim.modelTarget[column];
        }
        // # Rotating the shoulder moves the muzzle too. Intersect its forward ray with the sphere whose radius is the actual target distance.
        const double projected=dot(offset,direction);
        const double square=projected*projected+dot(target,target)-dot(offset,offset);
        if(square>0) {
            const double travel=std::sqrt(square)-projected;
            if(travel>0) {
                for(size_t axis=0;axis<3;++axis)direction[axis]=offset[axis]+travel*direction[axis];
                useDirection=false;
            }
        }
    }
    // # A close target can fall inside the grip's reach. Keep the requested heading and pitch there instead of dropping back to the clip direction.
    if(useDirection) {
        target={};
        constexpr double radians=.017453292519943295;
        const double yaw=(aim.modelForwardAngle+aim.yaw)*radians,pitch=aim.pitch*radians;
        const Vector ray{std::cos(yaw)*std::cos(pitch),std::sin(yaw)*std::cos(pitch),std::sin(pitch)};
        for(size_t axis=0;axis<3;++axis)
            for(size_t column=0;column<3;++column)target[axis]+=toSkeleton[column*4+axis]*ray[column];
    }
    const Vector cross{direction[1]*target[2]-direction[2]*target[1],
        direction[2]*target[0]-direction[0]*target[2],direction[0]*target[1]-direction[1]*target[0]};
    const double sine=std::sqrt(dot(cross,cross));
    if(!(sine>1e-10))return;
    const double angle=std::atan2(sine,dot(direction,target))*57.29577951308232;
    // # Upper-body correction stays within the reach of the pose as the character turns to bring a target outside the aiming arc in front.
    const double limit=std::abs(std::remainder(aim.yaw,360.0f))<=StandingWeaponAimArc(aim.arm)?85.0:30.0;
    Matrix rotation=axisRotation(cross[0]/sine,cross[1]/sine,cross[2]/sine,
        std::min(angle,limit)*std::clamp(aim.weight,0.0f,1.0f));
    const auto origin=world[pivot];
    for(size_t axis=0;axis<3;++axis)
        rotation[12+axis]=origin[12+axis]-rotation[axis]*origin[12]-
            rotation[4+axis]*origin[13]-rotation[8+axis]*origin[14];
    for(size_t child=0;child<bones.size();++child) {
        size_t parent=child;
        for(size_t depth=0;parent<bones.size()&&depth<bones.size();++depth) {
            if(parent==pivot) {world[child]=multiply(rotation,world[child]);break;}
            parent=bones[parent].parentIndex;
        }
    }
    // # Only this joint's local transform changed. Carry the displayed pose into the next transition so releasing aim does not snap to the raw clip.
    if(transition&&transition->previousLocal.size()==bones.size()) {
        const size_t parent=bones[pivot].parentIndex;
        const Matrix local=parent<bones.size()?multiply(inverse(world[parent]),world[pivot]):world[pivot];
        auto& previousLocal=transition->previousLocal[pivot];
        for(size_t cell=0;cell<local.size();++cell)
            previousLocal[cell]=static_cast<float>(local[cell]);
    }
}

void nativeWeaponAim(const std::vector<CModelBone>& bones,std::vector<Matrix>& world,
    const Matrix& modelFrame,const CPedAimPose* aim) {
    if(!aim||!aim->state||aim->weight<=0)return;
    auto& state=*aim->state;
    const float values[]={state.torsoYaw,state.torsoPitch,state.upperYaw,state.upperPitch,
        state.lowerYaw,state.lowerPitch,state.stepFraction,state.upperRoll,state.handRoll};
    if(!std::all_of(std::begin(values),std::end(values),[](float value){return std::isfinite(value);}))
        throw std::runtime_error("Native aiming has an invalid joint state.");
    const float weight=std::clamp(aim->weight,0.0f,1.0f);
    const auto indexOf=[&](uint32_t id) {
        for(size_t index=0;index<bones.size();++index)if(bones[index].boneId==id)return index;
        return SIZE_MAX;
    };
    const size_t torso=indexOf(3),clavicle=indexOf(21),upper=indexOf(22),lower=indexOf(23),hand=indexOf(24),spine=indexOf(2);
    if(torso==SIZE_MAX||spine==SIZE_MAX||(aim->arm&&
        (clavicle==SIZE_MAX||upper==SIZE_MAX||lower==SIZE_MAX||hand==SIZE_MAX)))
        throw std::runtime_error("Native weapon aiming requires the authored torso and arm bones.");
    const auto wrap=[](float degrees) {return std::remainder(degrees,360.0f);};
    state.stepFraction+=std::clamp(aim->seconds,0.0f,.1f)*30;
    const unsigned ticks=unsigned(state.stepFraction+1e-5f);
    state.stepFraction=std::max(0.0f,state.stepFraction-float(ticks));
    const auto limb=[&](float& yaw,float& pitch,float desiredYaw,float desiredPitch,
        float minimumYaw,float maximumYaw,float yawStep,float minimumPitch,float maximumPitch,float pitchStep) {
        // # Preserve MoveLimb's return state as well as its angles: the arm solver starts the forearm correction only after a clamped result.
        int result=1;
        if(std::fabs(yaw-desiredYaw)<yawStep) {yaw=desiredYaw;result=2;}
        else if(yaw<desiredYaw)yaw+=yawStep;
        else if(yaw>desiredYaw)yaw-=yawStep;
        if(yaw<minimumYaw||yaw>maximumYaw) {
            yaw=std::clamp(yaw,minimumYaw,maximumYaw);result=0;
        }
        if(std::fabs(pitch-desiredPitch)<pitchStep)pitch=desiredPitch;
        else {
            if(pitch<desiredPitch)pitch+=pitchStep;
            else if(pitch>desiredPitch)pitch-=pitchStep;
            result=1;
        }
        if(pitch<minimumPitch||pitch>maximumPitch) {
            pitch=std::clamp(pitch,minimumPitch,maximumPitch);result=0;
        }
        return result;
    };
    const Matrix facing=multiply(axisRotation(0,0,1,90-aim->modelForwardAngle),modelFrame);
    const auto facingFrame=[&](size_t index) {return multiply(facing,world[index]);};
    if(aim->aiming)state.initialized=true;
    if(!state.initialized)return;
    for(unsigned tick=0;tick<ticks;++tick) {
    float yaw=wrap(aim->yaw),pitch=-aim->pitch;
    bool armReached=false;
    if(aim->arm&&!aim->authoredArmGrip&&aim->aiming) {
        state.lowerActive=false;state.upperRoll=45;state.handRoll=30;
        const auto parent=facingFrame(clavicle);
        const float parentYaw=float(std::atan2(parent[1],parent[0])*57.2957795131);
        const float parentPitch=float(std::asin(std::clamp(parent[6],-1.0,1.0))*57.2957795131);
        const float armYaw=wrap(yaw-parentYaw),armPitch=wrap(pitch-parentPitch);
        const int result=limb(state.upperYaw,state.upperPitch,armYaw,armPitch,-120,5,20,-70,70,20);
        armReached=result==2;
        if(result==0) {
            state.lowerActive=true;
            const float remainder=armYaw-state.upperYaw;
            int lowerResult;
            if(remainder>0) {
                const float factor=1-std::min(remainder/60.0f,1.0f);
                state.upperRoll*=factor;state.handRoll*=factor;
                lowerResult=limb(state.lowerYaw,state.lowerPitch,remainder*1.9f,0,0,60,15,-90,90,10);
                const float scale=std::max(0.0f,1-.34f*(state.lowerYaw+state.upperYaw)*.0174532925199433f);
                state.upperPitch=std::min(state.upperPitch+.2f*state.lowerYaw,70*scale);
            } else lowerResult=limb(state.lowerYaw,state.lowerPitch,remainder,0,0,60,15,-90,90,10);
            armReached=armReached||lowerResult==2;
        }
        yaw=wrap(yaw-state.upperYaw-state.lowerYaw);
        if(!armReached)pitch=pitch>0?std::max(0.0f,pitch-std::fabs(yaw)):
            std::min(0.0f,pitch+std::fabs(yaw));
    }
    if(!aim->aiming)limb(state.torsoYaw,state.torsoPitch,0,0,-50,50,8,-45,45,5);
    else if(!armReached)limb(state.torsoYaw,state.torsoPitch,yaw,pitch,-50,50,8,-45,45,5);
    else if(state.torsoYaw*state.upperYaw<0)
        limb(state.torsoYaw,state.torsoPitch,0,state.torsoPitch,-50,50,8,-45,45,5);
    }
    const auto rotateBone=[&](size_t index,const Matrix& rotation) {
        const size_t parent=bones[index].parentIndex;
        const Matrix local=parent<bones.size()?multiply(inverse(world[parent]),world[index]):world[index];
        const Matrix posed=blendNativeRotation(local,rotation,weight);
        const Matrix next=parent<bones.size()?multiply(world[parent],posed):posed;
        const Matrix change=multiply(next,inverse(world[index]));
        for(size_t child=0;child<bones.size();++child) {
            size_t ancestor=child;
            for(size_t depth=0;ancestor<bones.size()&&depth<=bones.size();++depth) {
                if(ancestor==index) {world[child]=multiply(change,world[child]);break;}
                ancestor=bones[ancestor].parentIndex;
            }
        }
    };
    const auto localOf=[&](size_t index) {
        const size_t parent=bones[index].parentIndex;
        return parent<bones.size()?multiply(inverse(world[parent]),world[index]):world[index];
    };
    // # The PSP SMG association already carries its elbow and wrist grip. The pistol association needs the arm extension before sight alignment.
    if(aim->arm&&!aim->authoredArmGrip) {
        if(state.lowerActive)rotateBone(lower,multiply(axisRotation(1,0,0,-state.lowerPitch),axisRotation(0,0,1,-state.lowerYaw)));
        const Matrix arm=multiply(axisRotation(0,0,1,-(state.upperYaw+90)),
            multiply(axisRotation(0,1,0,-state.upperPitch),axisRotation(1,0,0,state.upperRoll)));
        rotateBone(upper,arm);
        rotateBone(hand,multiply(localOf(hand),axisRotation(1,0,0,state.handRoll)));
    }
    const auto middle=facingFrame(spine);
    const float angle=-std::atan2(float(-middle[9]),float(-middle[8]));
    const Matrix torsoRotation=multiply(axisRotation(1,0,0,state.torsoYaw),
        multiply(axisRotation(0,-std::sin(angle),std::cos(angle),state.torsoPitch),localOf(torso)));
    rotateBone(torso,torsoRotation);
}

Matrix nativeAssociationPose(const Matrix& bind,const CModelBone& bone,
    const std::vector<CAnimationPoseLayer>& associations,bool lockTranslation,
    const std::vector<AnimationTracks>* resolved=nullptr,const std::string* boneName=nullptr,
    bool upperBodyBone=true,const std::vector<uint16_t>* nativeRootFlags=nullptr,
    bool nativeSequenceClock=false,bool retailPsp=false,bool keepNeutralJaw=false,
    eNativeRootPose rootPose=eNativeRootPose::Script);
bool nativeAssociationHasPoseTrack(const CModelBone& bone,
    const std::vector<CAnimationPoseLayer>& associations, bool lockTranslation,
    const std::vector<AnimationTracks>* resolved=nullptr,const std::string* boneName=nullptr,
    bool upperBodyBone=true);

void composeAimedTorso(Matrix& torso,const Matrix& local,const std::vector<CModelBone>& bones,
    size_t parent,const std::vector<Matrix>& bindLocal,const std::vector<CAnimationPoseLayer>& layers,
    const std::vector<AnimationTracks>* tracks=nullptr,const std::vector<std::string>* names=nullptr,
    bool nativeSequenceClock=false,bool retailPsp=false) {
    Matrix pose=local;
    while(parent<bones.size()) {
        const Matrix ancestor=nativeAssociationPose(bindLocal[parent],bones[parent],layers,true,
            tracks,names?&(*names)[parent]:nullptr,true,nullptr,nativeSequenceClock,retailPsp);
        pose=multiply(ancestor,pose);
        parent=bones[parent].parentIndex;
    }
    std::copy_n(pose.begin(),12,torso.begin());
}

void nativePedLook(const std::vector<CModelBone>& bones,std::vector<Matrix>& frames,
    const Matrix& outputFrame,const CPedLookPose* look) {
    if(!look||!look->state)return;
    auto& state=*look->state;
    if(!look->looking&&(!state.initialized||state.restored)) {state.restored=true;return;}
    const auto indexOf=[&](uint32_t id) {
        for(size_t index=0;index<bones.size();++index)if(bones[index].boneId==id)return index;
        return SIZE_MAX;
    };
    const size_t torso=indexOf(3),neck=indexOf(4),head=indexOf(5);
    if(torso==SIZE_MAX||neck==SIZE_MAX||head==SIZE_MAX)
        throw std::runtime_error("Native looking requires authored torso, neck and head bones.");
    Matrix modelWorld;
    std::copy(look->modelWorld.begin(),look->modelWorld.end(),modelWorld.begin());
    const auto worldFrame=[&](size_t index) {
        return multiply(modelWorld,multiply(outputFrame,frames[index]));
    };
    const auto localFrame=[&](size_t index) {
        const size_t parent=bones[index].parentIndex;
        return parent<bones.size()?multiply(inverse(frames[parent]),frames[index]):frames[index];
    };
    const auto normalized=[](Matrix matrix) {
        for(size_t column=0;column<3;++column) {
            const double length=std::hypot(matrix[column*4],matrix[column*4+1],matrix[column*4+2]);
            if(!std::isfinite(length)||length<1e-8)
                throw std::runtime_error("Native look reference bone has a singular rotation.");
            for(size_t row=0;row<3;++row)matrix[column*4+row]/=length;
        }
        return matrix;
    };
    constexpr float pi=3.14159265358979323846f;
    constexpr float degrees=57.29577951308232f;
    const auto wrap=[](float angle) {return std::remainder(angle,6.28318530717958647692f);};
    const Matrix reference=normalized(worldFrame(neck));
    const float referenceYaw=float(std::atan2(-reference[9],-reference[8]));
    const float referencePitch=float(std::asin(std::clamp(-reference[6],-1.0,1.0)));
    if(!state.initialized) {
        const float angle=look->modelForwardAngle/degrees;
        const double forwardX=modelWorld[0]*std::cos(angle)+modelWorld[4]*std::sin(angle);
        const double forwardY=modelWorld[1]*std::cos(angle)+modelWorld[5]*std::sin(angle);
        const float heading=float(std::atan2(-forwardX,forwardY));
        state.headYaw=wrap(referenceYaw-heading);
        state.headPitch=referencePitch;
        state.sampledAt=look->milliseconds;
        state.tickRemainder=1000;
        state.initialized=true;
    }
    const uint32_t elapsed=look->milliseconds-state.sampledAt;
    state.sampledAt=look->milliseconds;
    const uint64_t accumulated=uint64_t(state.tickRemainder)+uint64_t(std::min(elapsed,1000u))*30u;
    const unsigned ticks=unsigned(accumulated/1000u);
    state.tickRemainder=uint32_t(accumulated%1000u);
    float targetYaw=0,targetPitch=0,relativeYaw=0,relativePitch=0;
    if(look->looking) {
        const Matrix origin=worldFrame(torso);
        const auto& target=look->targetPosition;
        targetYaw=std::atan2(float(origin[12])-target[0],target[1]-float(origin[13]));
        targetPitch=std::atan2(float(origin[14])-target[2],
            std::hypot(look->actorPosition[0]-target[0],look->actorPosition[1]-target[1]));
        relativeYaw=wrap(targetYaw-referenceYaw);
        relativePitch=wrap(targetPitch-referencePitch)*std::cos(std::min(std::fabs(relativeYaw),pi*.5f));
    }
    const Matrix animatedHead=normalized(localFrame(head));
    float restoreYaw=float(std::acos(std::clamp(animatedHead[10],-1.0,1.0)));
    if(animatedHead[9]>0)restoreYaw=-restoreYaw;
    for(unsigned tick=0;tick<ticks;++tick) {
        if(look->looking) {
            const int result=MoveNativeLookLimb(state.headYaw,state.headPitch,
                relativeYaw,relativePitch,NativeLookHeadLimits);
            if(result!=2&&look->allowTorso)
                MoveNativeLookLimb(state.torsoYaw,state.torsoPitch,
                    relativeYaw,targetPitch,NativeLookTorsoLimits);
            state.restoreStarted=false;
        } else {
            if(!state.restoreStarted)state.restoreStarted=true;
            else state.restored=MoveNativeLookLimb(state.headYaw,state.headPitch,
                restoreYaw,0,NativeLookRestoreLimits)==2;
            if(look->allowTorso)
                MoveNativeLookLimb(state.torsoYaw,state.torsoPitch,0,0,
                    NativeLookTorsoLimits);
            if(state.restored)break;
        }
    }
    const auto rotate=[&](size_t index,const Matrix& rotation) {
        const auto parent=bones[index].parentIndex;
        const Matrix local=localFrame(index);
        const Matrix posed=blendNativeRotation(local,rotation,1);
        const Matrix next=parent<bones.size()?multiply(frames[parent],posed):posed;
        const Matrix change=multiply(next,inverse(frames[index]));
        for(size_t child=0;child<bones.size();++child) {
            size_t ancestor=child;
            for(size_t depth=0;ancestor<bones.size()&&depth<=bones.size();++depth) {
                if(ancestor==index) {frames[child]=multiply(change,frames[child]);break;}
                ancestor=bones[ancestor].parentIndex;
            }
        }
    };
    const Matrix headYaw=axisRotation(1,0,0,state.headYaw*degrees);
    const Matrix headPitch=axisRotation(0,0,1,state.headPitch*degrees);
    rotate(head,look->looking?multiply(headPitch,headYaw):multiply(headYaw,headPitch));
    if(look->allowTorso)rotate(torso,multiply(axisRotation(1,0,0,state.torsoYaw*degrees),
        axisRotation(0,0,1,state.torsoPitch*degrees)));
}
}

static void RelativeRootTranslation(Matrix& posed,const Matrix& bind,
    const CAnimTrack* first,float firstSeconds,const CAnimTrack* second,
    float secondSeconds,float secondWeight,bool retainFirstRootOffset,bool nativeSequenceClock=false) {
    const auto offset=[nativeSequenceClock](const CAnimTrack* track,float seconds) {
        std::array<double,3> result{};
        if(!track||track->keys.empty()||!(track->channelFlags&2u))return result;
        const auto now=nativeSequenceClock?sampleNativeSequenceKey(*track,seconds):sample(*track,seconds);
        const auto& start=track->keys.front();
        return std::array<double,3>{now.tx-start.tx,now.ty-start.ty,now.tz-start.tz};
    };
    const auto firstOffset=offset(first,firstSeconds);
    auto secondOffset=second?offset(second,secondSeconds):firstOffset;
    if(retainFirstRootOffset&&second)
        for(size_t axis=0;axis<3;++axis)secondOffset[axis]+=firstOffset[axis];
    for(size_t axis=0;axis<3;++axis)
        posed[12+axis]=bind[12+axis]+firstOffset[axis]+(secondOffset[axis]-firstOffset[axis])*secondWeight;
}

bool BlendAnimationFrames(const std::vector<uint32_t>& parents,
    std::vector<std::array<float,16>>& frames,CAnimationTransition& transition,std::string& error) {
    try {
        if(parents.size()!=frames.size()||!std::isfinite(transition.seconds)||
            !std::isfinite(transition.blendRate)||transition.blendRate<=0)
            throw std::runtime_error("Pose transition requires finite time, rate and matching bone parents.");
        std::vector<Matrix> current(frames.size()),local(frames.size()),world(frames.size());
        for(size_t i=0;i<frames.size();++i) {
            for(size_t cell=0;cell<16;++cell) {
                if(!std::isfinite(frames[i][cell]))throw std::runtime_error("Pose transition received a non-finite bone.");
                current[i][cell]=frames[i][cell];
            }
        }
        for(size_t i=0;i<frames.size();++i) {
            if(parents[i]!=UINT32_MAX&&parents[i]>=frames.size())throw std::runtime_error("Pose transition parent is outside the skeleton.");
            local[i]=parents[i]==UINT32_MAX?current[i]:multiply(inverse(current[parents[i]]),current[i]);
        }
        const bool ready=transition.initialized&&transition.previousLocal.size()==frames.size()&&
            std::isfinite(transition.lastSeconds)&&std::isfinite(transition.weight);
        const bool changed=ready&&transition.appliedKey!=transition.key;
        const float elapsed=ready?transition.seconds-transition.lastSeconds:0.0f;
        // # A seek within one clip discards stale history. A new clip can have its own clock.
        const bool reset=!ready||(!changed&&elapsed<-.00001f);
        const float previousWeight=changed?0.0f:transition.weight;
        const float advance=std::max(0.0f,elapsed)*transition.blendRate;
        const auto& sourcePose=changed?transition.previousLocal:transition.sourceLocal;
        const float progress=reset||sourcePose.size()!=frames.size()?1.0f:
            std::clamp(previousWeight+advance,0.0f,1.0f);
        const float weight=VcsMovement::isRageTransition(transition.key)?
            VcsMovement::ease(progress):progress;
        if(weight<1)for(size_t i=0;i<frames.size();++i) {
            Matrix source;for(size_t cell=0;cell<16;++cell)source[cell]=sourcePose[i][cell];
            Matrix blended=blendNativeRotation(source,local[i],weight);
            for(size_t axis=0;axis<3;++axis) {
                const double sourceScale=std::hypot(source[axis*4],source[axis*4+1],source[axis*4+2]);
                const double targetScale=std::hypot(local[i][axis*4],local[i][axis*4+1],local[i][axis*4+2]);
                if(sourceScale>1e-12)for(size_t row=0;row<3;++row)
                    blended[axis*4+row]*=(sourceScale+(targetScale-sourceScale)*weight)/sourceScale;
                blended[12+axis]=source[12+axis]+(local[i][12+axis]-source[12+axis])*weight;
            }
            local[i]=blended;
        }
        std::vector<uint8_t> visited(frames.size(),0);
        std::function<void(size_t)> compose=[&](size_t index) {
            if(visited[index]==2)return;
            if(visited[index]==1)throw std::runtime_error("Pose transition skeleton contains a parent cycle.");
            visited[index]=1;
            if(parents[index]!=UINT32_MAX) {compose(parents[index]);world[index]=multiply(world[parents[index]],local[index]);}
            else world[index]=local[index];
            visited[index]=2;
        };
        for(size_t i=0;i<frames.size();++i)compose(i);
        if(weight>=1)transition.sourceLocal.clear();
        else if(changed)transition.sourceLocal=transition.previousLocal;
        transition.lastSeconds=transition.seconds;
        transition.appliedKey=transition.key;
        transition.initialized=true;
        transition.weight=progress;
        transition.previousLocal.resize(frames.size());
        for(size_t i=0;i<frames.size();++i)for(size_t cell=0;cell<16;++cell) {
            frames[i][cell]=float(world[i][cell]);
            transition.previousLocal[i][cell]=float(local[i][cell]);
        }
        error.clear();return true;
    } catch(const std::exception& exception) {error=exception.what();return false;}
}

static void blendAnimationWorld(const std::vector<CModelBone>& bones,
    std::vector<Matrix>& world,CAnimationTransition* transition) {
    if(!transition)return;
    std::vector<uint32_t> parents;std::vector<std::array<float,16>> frames(world.size());
    parents.reserve(bones.size());
    for(size_t i=0;i<bones.size();++i) {
        parents.push_back(bones[i].parentIndex);
        for(size_t cell=0;cell<16;++cell)frames[i][cell]=float(world[i][cell]);
    }
    std::string error;
    if(!BlendAnimationFrames(parents,frames,*transition,error))throw std::runtime_error(error);
    for(size_t i=0;i<world.size();++i)for(size_t cell=0;cell<16;++cell)world[i][cell]=frames[i][cell];
}

namespace {
using LegVector=std::array<double,3>;

double legDot(const LegVector& a,const LegVector& b) {
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
}

double legLength(const LegVector& v) {
    return std::sqrt(legDot(v,v));
}

void rotateLegBone(Matrix& frame,const LegVector& original,const LegVector& bent) {
    const LegVector axis{original[1]*bent[2]-original[2]*bent[1],
        original[2]*bent[0]-original[0]*bent[2],original[0]*bent[1]-original[1]*bent[0]};
    const double sine=legLength(axis);
    if(sine<1.e-10)return;
    const double degrees=std::atan2(sine,legDot(original,bent))*57.29577951308232;
    const auto turn=axisRotation(axis[0]/sine,axis[1]/sine,axis[2]/sine,degrees);
    const auto rotated=multiply(turn,frame);
    std::copy_n(rotated.begin(),12,frame.begin());
}

struct FootTarget {
    size_t hip=0,knee=0,ankle=0;
    LegVector thigh{},shin{},axis{},goal{};
    double upper=0,lower=0,length=0,lift=0;
};

template<class BindingMatrix>
std::array<double,2> pedSoleHeights(const CModelFile& model,const std::vector<Matrix>& poseWorld,
    const Matrix& outputFrame,const CPedAimPose& aim,const CSkinBoneBinding& skinBinding,
    const BindingMatrix& bindingMatrix) {
    // # Evaluate the vertical skin weights of the shoes before solving the knees. The toe joint alone can sit well behind the sole.
    const auto& bones=model.armatureBones();
    const auto& paletteBones=skinBinding.paletteBones;
    const size_t count=paletteBones.size();
    std::array<double,2> soles;
    soles.fill(std::numeric_limits<double>::infinity());
    const auto& vertices=model.previewPoints();
    const auto& weights=model.previewSkinWeights();
    const double scale=aim.standingFrame[10];
    const double height=aim.standingFrame[14]-aim.contacts->position[2];
    std::vector<std::array<double,4>> rows(count);
    for(size_t k=0;k<count;++k) {
        const auto bone=paletteBones[k];
        if(bone>=bones.size())continue;
        const auto tag=bones[bone].boneId;
        if(tag<41||tag>55)continue;
        const auto matrix=multiply(outputFrame,multiply(poseWorld[bone],bindingMatrix(k)));
        rows[k]={matrix[2]*scale,matrix[6]*scale,matrix[10]*scale,matrix[14]*scale+height};
    }
    for(size_t v=0;v<std::min(weights.size(),vertices.size());++v) {
        const auto& point=vertices[v];
        if(point.z*scale+height>.20)continue;
        const auto& vertex=weights[v];
        if(!vertex.valid||!vertex.influenceCount)continue;
        const auto bone=skinBinding.boneIndex(vertex.influences[0]);
        if(bone>=bones.size())continue;
        const auto tag=bones[bone].boneId;
        if(tag!=43&&tag!=53&&tag!=54&&tag!=55)continue;
        double z=0,total=0;
        for(uint32_t j=0;j<std::min(CModelSkinWeights::MaxInfluences,vertex.influenceCount);++j) {
            const auto& item=vertex.influences[j];
            const auto index=skinBinding.paletteIndex(item);
            if(item.weight<=0||index>=count||paletteBones[index]>=bones.size())continue;
            const auto id=bones[paletteBones[index]].boneId;
            if(id<41||id>55)continue;
            const auto& row=rows[index];
            z+=item.weight*(row[0]*point.x+row[1]*point.y+row[2]*point.z+row[3]);
            total+=item.weight;
        }
        auto& sole=soles[tag==43||tag==54?0:1];
        if(total>0)sole=std::min(sole,z/total);
    }
    return soles;
}

void plantPedFeet(const std::vector<CModelBone>& bones,std::vector<Matrix>& pose,
    const Matrix& outputFrame,const CPedAimPose* aim,
    const std::array<double,2>* soleHeights=nullptr) {
    if(!aim||!aim->contacts)return;
    Matrix standing;
    std::copy(aim->standingFrame.begin(),aim->standingFrame.end(),standing.begin());
    const auto world=multiply(standing,outputFrame);
    const auto skeleton=inverse(world);
    const auto& state=*aim->contacts;
    const LegVector up{skeleton[8],skeleton[9],skeleton[10]};
    const double upSquared=legDot(up,up);
    if(upSquared<1.e-10)return;
    std::array<FootTarget,2> targets{};
    size_t count=0;
    LegVector bodyShift{};
    for(size_t side=0;side<2;++side) {
        const uint32_t footTag=side==0?43u:53u;
        const auto foot=std::find_if(bones.begin(),bones.end(),
            [footTag](const auto& bone){return bone.boneId==footTag;});
        if(foot==bones.end())continue;
        const size_t ankle=size_t(foot-bones.begin());
        const size_t knee=foot->parentIndex;
        if(knee>=bones.size()||bones[knee].boneId!=footTag-1)continue;
        const size_t hip=bones[knee].parentIndex;
        if(hip>=bones.size()||bones[hip].boneId!=footTag-2)continue;
        auto& contact=aim->contacts->feet[side];
        const auto position=multiply(world,pose[ankle]);
        const double height=position[14]-state.position[2];
        // # Heel thickness differs between skeletons. Measure the ankle above its own bind-pose sole before testing for contact or toe-off.
        const double restHeight=foot->hasPreviewPosition?
            standing[10]*foot->previewPosition.z+standing[14]-state.position[2]:.075;
        double clearance=height-std::clamp(restHeight,.05,.15);
        double soleLift=0;
        if(soleHeights&&std::isfinite((*soleHeights)[side])) {
            soleLift=std::max(0.,-(*soleHeights)[side]);
            clearance=(*soleHeights)[side]+soleLift;
        } else if(state.speed>0&&foot->hasPreviewPosition) {
            // # A longer shoe can strike the ground toe first. Bend the knee just enough to clear the sole without lifting the whole pose.
            soleLift=std::max(0.,-clearance);
            const auto toe=std::find_if(bones.begin(),bones.end(),[&](const auto& bone) {
                return bone.parentIndex==ankle&&bone.boneId==54u+side&&bone.hasPreviewPosition;
            });
            if(toe!=bones.end()) {
                const auto tip=multiply(world,pose[size_t(toe-bones.begin())]);
                const double rest=standing[10]*toe->previewPosition.z+standing[14];
                soleLift=std::max(soleLift,rest-tip[14]);
            }
            clearance+=soleLift;
        }
        if(contact.clock!=state.clock) {
            const double dt=contact.clock<0?0:state.clock-contact.clock;
            contact.clock=state.clock;
            const double dx=contact.x-position[12],dy=contact.y-position[13];
            const double speed=dt>0?std::hypot(dx-contact.offsetX,dy-contact.offsetY)/dt:0;
            const bool supported=contact.planted;
            // # A swinging foot also passes close to the road. Catch it only once it has slowed and release smoothly as it pushes off.
            if(clearance>.075||height<-.12||speed>std::max(2.5,double(state.speed))||std::hypot(dx,dy)>.12)
                contact.planted=false;
            if(!contact.planted) {
                const double fade=std::exp(-dt*28.);
                contact.offsetX*=fade;
                contact.offsetY*=fade;
                contact.x=position[12]+contact.offsetX;
                contact.y=position[13]+contact.offsetY;
                contact.planted=!supported&&height>=-.12&&clearance<=.05&&speed<std::max(1.2,.7*state.speed);
            } else {
                contact.offsetX=dx;
                contact.offsetY=dy;
            }
        }
        const double dx=contact.offsetX,dy=contact.offsetY;
        auto& target=targets[count];
        target.hip=hip;target.knee=knee;target.ankle=ankle;
        for(size_t i=0;i<3;++i) {
            target.thigh[i]=pose[knee][12+i]-pose[hip][12+i];
            target.shin[i]=pose[ankle][12+i]-pose[knee][12+i];
            target.axis[i]=target.thigh[i]+target.shin[i];
            target.goal[i]=target.axis[i]+skeleton[i]*dx+skeleton[4+i]*dy+up[i]*soleLift;
        }
        target.upper=legLength(target.thigh);
        target.lower=legLength(target.shin);
        target.length=legLength(target.axis);
        const double reach=legLength(target.goal),span=target.upper+target.lower;
        if(target.upper<1.e-5||target.lower<1.e-5||reach<1.e-5||target.length<1.e-5)continue;
        ++count;
        if(reach<=span)continue;
        // # Transfer weight toward the supporting foot at full extension.
        const double vertical=legDot(target.goal,up)/upSquared;
        const double excess=1.-span/reach;
        for(size_t i=0;i<3;++i)bodyShift[i]+=(target.goal[i]-vertical*up[i])*excess;
    }

    // # Both legs share one pelvis. Split the remaining vertical correction between lowering the hips and lifting the heel during push-off.
    double drop=0;
    for(size_t n=0;n<count;++n) {
        auto& target=targets[n];
        for(size_t i=0;i<3;++i)target.goal[i]-=bodyShift[i];
        const double span=target.upper+target.lower;
        const double over=legDot(target.goal,target.goal)-span*span;
        if(over<=0)continue;
        const double vertical=legDot(target.goal,up);
        const double discriminant=vertical*vertical-upSquared*over;
        if(vertical>=0||discriminant<0)continue;
        target.lift=std::min(.12,over/(-vertical+std::sqrt(discriminant)));
        drop=std::max(drop,.5*target.lift);
    }
    for(size_t i=0;i<3;++i)bodyShift[i]-=up[i]*drop;
    if(legDot(bodyShift,bodyShift)>0)
        for(auto& frame:pose)for(size_t i=0;i<3;++i)frame[12+i]+=bodyShift[i];

    for(size_t n=0;n<count;++n) {
        auto& target=targets[n];
        auto& goal=target.goal;
        for(size_t i=0;i<3;++i)goal[i]+=up[i]*std::max(drop,target.lift);
        const double reach=legLength(goal);
        if(reach<1.e-5||goal==target.axis)continue;
        const double upper=target.upper,lower=target.lower;
        const double distance=std::clamp(reach,std::abs(upper-lower)+1.e-6,upper+lower);
        const double along=(upper*upper-lower*lower+distance*distance)/(2*distance);
        const double across=std::sqrt(std::max(0.,upper*upper-along*along));
        LegVector bend{},newThigh{},newShin{},shift{};
        const double projection=legDot(target.thigh,target.axis)/(target.length*target.length);
        for(size_t i=0;i<3;++i)bend[i]=target.thigh[i]-target.axis[i]*projection;
        // # A fully straight leg has no bend plane. Start flexing forward.
        if(legLength(bend)<1.e-6) {
            const double yaw=state.heading*.017453292519943295;
            for(size_t i=0;i<3;++i)bend[i]=skeleton[i]*std::cos(yaw)+skeleton[4+i]*std::sin(yaw);
        }
        const double correction=legDot(bend,goal)/(reach*reach);
        for(size_t i=0;i<3;++i)bend[i]-=goal[i]*correction;
        const double normal=legLength(bend);
        if(normal<1.e-10)continue;
        for(size_t i=0;i<3;++i) {
            newThigh[i]=goal[i]*along/reach+bend[i]*across/normal;
            newShin[i]=goal[i]*distance/reach-newThigh[i];
            shift[i]=goal[i]*distance/reach-target.axis[i];
            pose[target.knee][12+i]=pose[target.hip][12+i]+newThigh[i];
        }
        rotateLegBone(pose[target.hip],target.thigh,newThigh);
        rotateLegBone(pose[target.knee],target.shin,newShin);
        for(size_t joint=0;joint<bones.size();++joint) {
            size_t parent=joint;
            for(size_t depth=0;depth<bones.size()&&parent<bones.size()&&parent!=target.ankle;++depth)
                parent=bones[parent].parentIndex;
            if(parent==target.ankle)
                for(size_t i=0;i<3;++i)pose[joint][12+i]+=shift[i];
        }
    }
}
}

namespace {
uint32_t nativeU32(const std::vector<uint8_t>& bytes, size_t offset) {
    if (offset > bytes.size() || bytes.size()-offset < 4u) throw std::runtime_error("Model pointer is outside the file.");
    return uint32_t(bytes[offset]) | (uint32_t(bytes[offset+1])<<8u) |
        (uint32_t(bytes[offset+2])<<16u) | (uint32_t(bytes[offset+3])<<24u);
}
Matrix nativeMatrix(const std::vector<uint8_t>& bytes, size_t offset) {
    Matrix result=identity();
    for(size_t column=0; column<4; ++column)
        for(size_t row=0; row<3; ++row) result[column*4+row]=readFloat(bytes,offset+column*16u+row*4u);
    return result;
}
size_t singleSkinAtomicOffset(const CModelFile& model) {
    const auto& bytes = model.rawBytes();
    const auto& bones = model.armatureBones();
    if ((model.modelKind() != eModelKind::PedModel &&
         model.modelKind() != eModelKind::CutsceneModel) ||
        bytes.size() < 0x28u) return 0;
    const uint32_t clump = model.modelKind() == eModelKind::CutsceneModel ?
        0x20u : nativeU32(bytes, 0x24u);
    if (!clump || uint64_t(clump) + 0x10u > bytes.size()) return 0;
    const uint32_t type = nativeU32(bytes, clump);
    if (type != 0x00000002u && type != 0x0000AA02u) return 0;
    const uint32_t sentinel = clump + 8u;
    const uint32_t link = nativeU32(bytes, sentinel);
    if (link < 0x1Cu || uint64_t(link) + 8u > bytes.size() || link == sentinel ||
        nativeU32(bytes, size_t(sentinel) + 4u) != link ||
        nativeU32(bytes, link) != sentinel) return 0;
    const size_t atomic = size_t(link) - 0x1Cu;
    if ((atomic & 3u) || atomic + 0x34u > bytes.size()) return 0;
    const uint32_t tag = nativeU32(bytes, atomic);
    if ((tag != 0x0004AA01u && tag != 0x0000AA01u && tag != 0x01050001u &&
        (tag & 0xFFFF00FFu) != 0x00040001u) || nativeU32(bytes, atomic + 0x18u) != clump) return 0;
    const uint32_t frame = nativeU32(bytes, atomic + 4u);
    const uint32_t geometry = nativeU32(bytes, atomic + 0x14u);
    const uint32_t hierarchy = nativeU32(bytes, atomic + 0x2Cu);
    if (!frame || uint64_t(frame) + 0x90u > bytes.size() ||
        !geometry || uint64_t(geometry) + 0x20u > bytes.size() ||
        !hierarchy || uint64_t(hierarchy) + 0x38u > bytes.size() ||
        nativeU32(bytes, hierarchy) != 0x3000u) return 0;
    const uint32_t anchor = nativeU32(bytes, size_t(hierarchy) + 0x34u);
    return std::any_of(bones.begin(), bones.end(),
        [anchor](const CModelBone& bone) { return bone.offset == anchor; }) ? atomic : 0;
}

std::vector<size_t> mirroredBoneSources(const std::vector<std::string>& names) {
    std::vector<size_t> sources(names.size());
    for(size_t index=0;index<names.size();++index) {
        sources[index]=index;
        std::string counterpart=names[index];
        if(counterpart.empty()||(counterpart[0]!='l'&&counterpart[0]!='r'))continue;
        counterpart[0]=counterpart[0]=='l'?'r':'l';
        for(size_t candidate=0;candidate<names.size();++candidate)
            if(names[candidate]==counterpart) {sources[index]=candidate;break;}
    }
    return sources;
}
std::vector<Matrix> mirroredNativePose(const std::vector<Matrix>& bindWorld,
    const std::vector<Matrix>& poseWorld,const std::vector<size_t>& sources,const Matrix& reflection) {
    std::vector<Matrix> mirroredWorld(poseWorld.size());
    for(size_t index=0;index<poseWorld.size();++index) {
        const size_t source=sources[index];
        const Matrix displacement=multiply(poseWorld[source],inverse(bindWorld[source]));
        mirroredWorld[index]=multiply(reflection,
            multiply(displacement,multiply(reflection,bindWorld[index])));
    }
    return mirroredWorld;
}
std::vector<CAnimTrack> mirroredNativeAssociationTracks(const CModelFile& model,
    const CAnimationPoseLayer& association,bool lockRootMotion,
    const std::vector<std::string>& names,const Matrix& reflection,bool nativeSequenceClock) {
    const auto& bones=model.armatureBones();
    const auto& bytes=model.rawBytes();
    const AnimationTracks tracks(association.animation,association.tracks,&model,false,association.canonicalTracks);
    std::vector<Matrix> bindWorld(bones.size()),poseWorld(bones.size());
    std::vector<const CAnimTrack*> authored(bones.size(),nullptr);
    std::vector<uint8_t> state(bones.size(),0u);
    std::function<void(size_t)> compose=[&](size_t index) {
        if(state[index]==2u)return;
        if(state[index]==1u)throw std::runtime_error("Model skeleton contains a parent cycle.");
        state[index]=1u;
        const auto& bone=bones[index];
        const Matrix bind=nativeMatrix(bytes,size_t(bone.offset)+0x10u);
        authored[index]=tracks.find(bone,names[index]);
        const bool lock=lockRootMotion&&bone.boneId==0u;
        const Matrix pose=authored[index]?poseLocalKey(bind,
            nativeSequenceClock?sampleNativeSequenceKey(*authored[index],association.seconds):sample(*authored[index],association.seconds),
            authored[index]->channelFlags&3u,lock):bind;
        if(bone.parentIndex!=UINT32_MAX) {
            if(bone.parentIndex>=bones.size())throw std::runtime_error("Model bone parent is out of range.");
            compose(bone.parentIndex);
            bindWorld[index]=multiply(bindWorld[bone.parentIndex],bind);
            poseWorld[index]=multiply(poseWorld[bone.parentIndex],pose);
        } else {bindWorld[index]=bind;poseWorld[index]=pose;}
        state[index]=2u;
    };
    for(size_t index=0;index<bones.size();++index)compose(index);
    const auto sources=mirroredBoneSources(names);
    const auto mirroredWorld=mirroredNativePose(bindWorld,poseWorld,sources,reflection);
    std::vector<CAnimTrack> result;
    result.reserve(bones.size());
    for(size_t index=0;index<bones.size();++index) {
        const auto* source=authored[sources[index]];
        if(!source)continue;
        const auto& bone=bones[index];
        const Matrix local=bone.parentIndex==UINT32_MAX?mirroredWorld[index]:
            multiply(inverse(mirroredWorld[bone.parentIndex]),mirroredWorld[index]);
        const auto rotation=rotationQuaternion(local);
        CAnimTrack track;
        track.index=uint32_t(result.size());track.boneId=bone.boneId;
        track.boneIndex=uint32_t(index);track.parentIndex=bone.parentIndex;
        track.name=bone.name;track.hasNativeBoneTag=bone.boneId!=UINT32_MAX;
        track.channelFlags=source->channelFlags;
        CAnimKey key;
        key.qx=float(rotation[0]);key.qy=float(rotation[1]);
        key.qz=float(rotation[2]);key.qw=float(rotation[3]);
        key.tx=float(local[12]);key.ty=float(local[13]);key.tz=float(local[14]);
        track.keys.push_back(key);
        result.push_back(std::move(track));
    }
    return result;
}
std::vector<CAnimTrack> mirroredNativeRootAssociationTracks(const CModelFile& model,
    const CAnimationPoseLayer& association,const std::vector<std::string>& names,
    bool nativeSequenceClock) {
    const auto& bones=model.armatureBones();
    const AnimationTracks tracks(association.animation,association.tracks,&model,false,association.canonicalTracks);
    std::vector<CAnimTrack> result;
    result.reserve(bones.size());
    for(size_t index=0;index<bones.size();++index) {
        const auto& bone=bones[index];
        uint32_t sourceId=bone.boneId;
        // # VCS18E748 binds mirrored sequences to their opposite native limb.
        if((sourceId>=21&&sourceId<=25)||(sourceId>=41&&sourceId<=43))sourceId+=10;
        else if((sourceId>=31&&sourceId<=35)||(sourceId>=51&&sourceId<=53))sourceId-=10;
        const auto sourceBone=std::find_if(bones.begin(),bones.end(),
            [&](const auto& candidate){return candidate.boneId==sourceId;});
        if(sourceBone==bones.end())continue;
        const auto* source=tracks.find(*sourceBone,names[size_t(sourceBone-bones.begin())]);
        if(!source||source->keys.empty())continue;
        auto key=nativeSequenceClock?sampleNativeSequenceKey(*source,association.seconds):
            sample(*source,association.seconds);
        key.tx=-key.tx;
        // # VCS2F1D38 converts root, pelvis and ordinary bone quaternions; native jaw6 is excluded by its caller at280850.
        const auto original=key;
        if(sourceId==0) {
            key.qx=original.qy;key.qy=original.qx;
            key.qz=-original.qw;key.qw=-original.qz;
        } else if(sourceId==1) {
            key.qx=original.qw;key.qy=-original.qz;
            key.qz=-original.qy;key.qw=original.qx;
        } else if(source->boneId!=6) {
            key.qz=-original.qz;key.qw=-original.qw;
        }
        CAnimTrack track;
        track.index=uint32_t(result.size());track.boneId=bone.boneId;
        track.boneIndex=uint32_t(index);track.parentIndex=bone.parentIndex;
        track.name=bone.name;track.hasNativeBoneTag=bone.boneId!=UINT32_MAX;
        track.channelFlags=source->channelFlags;
        track.keys.push_back(key);
        result.push_back(std::move(track));
    }
    return result;
}
const CAnimTrack* runningTrack(const CAnimationPoseLayer& layer,
    const CModelBone& bone,bool upperBody) {
    if(upperBody&&layer.carry)return layer.carry->track(bone.boneId);
    if(!layer.running||(layer.keepWeaponPose&&upperBody))return nullptr;
    return layer.running->track(bone.boneId);
}

bool nativeAssociationHasPoseTrack(const CModelBone& bone,
    const std::vector<CAnimationPoseLayer>& associations,bool lockTranslation,
    const std::vector<AnimationTracks>* resolved,const std::string* boneName,bool upperBodyBone) {
    for(size_t index=0;index<associations.size();++index) {
        const auto& association=associations[index];
        if(!association.animation||association.weight<=0)continue;
        if((association.upperBodyOnly&&!upperBodyBone)||(association.lowerBodyOnly&&upperBodyBone))continue;
        const auto* track=resolved?(*resolved)[index].find(bone,*boneName):
            AnimationTracks(association.animation,association.tracks).find(bone,normalizedName(bone.name));
        if(activePoseTrack(track,association.weight,lockTranslation,false)||
            activePoseTrack(runningTrack(association,bone,upperBodyBone),association.weight,lockTranslation,false))return true;
    }
    return false;
}
Matrix nativeAssociationPose(const Matrix& bind,const CModelBone& bone,
    const std::vector<CAnimationPoseLayer>& associations,bool lockTranslation,
    const std::vector<AnimationTracks>* resolved,const std::string* boneName,
    bool upperBodyBone,const std::vector<uint16_t>* nativeRootFlags,bool nativeSequenceClock,bool retailPsp,
    bool keepNeutralJaw,eNativeRootPose rootPose) {
    std::array<const CAnimTrack*,11> tracks{};
    std::array<const CAnimTrack*,11> runningTracks{};
    std::array<unsigned,11> channels{};
    float runningRootHeight=0;
    float partialRotationWeight=0;
    float partialTranslationWeight=0;
    float partialSequenceWeight=0;
    bool translatedSequence=false;
    for(size_t index=0;index<associations.size();++index) {
        const auto& association=associations[index];
        if((association.upperBodyOnly&&!upperBodyBone)||(association.lowerBodyOnly&&upperBodyBone))continue;
        tracks[index]=resolved?(*resolved)[index].find(bone,*boneName):
            AnimationTracks(association.animation,association.tracks).find(bone,normalizedName(bone.name));
        runningTracks[index]=runningTrack(association,bone,upperBodyBone);
        channels[index]=(tracks[index]?tracks[index]->channelFlags:0u)|
            (runningTracks[index]?runningTracks[index]->channelFlags:0u);
        if(channels[index]==0)continue;
        translatedSequence=translatedSequence||(channels[index]&2u)!=0;
        if(!association.partial)continue;
        partialSequenceWeight+=association.weight;
        if(channels[index]&1u)partialRotationWeight+=association.weight;
        if(channels[index]&2u)partialTranslationWeight+=association.weight;
    }
    float rotation[4]{},translation[3]{},translationWeight=0;
    for(size_t index=0;index<associations.size();++index) {
        const auto* track=tracks[index];
        const auto* donor=runningTracks[index];
        const auto& association=associations[index];
        if(channels[index]==0||association.weight<=0)continue;
        CAnimKey key;
        const bool donorHeight=donor&&bone.boneId==0u&&(donor->channelFlags&2u);
        if(track&&(!donor||((track->channelFlags&2u)&&!donorHeight)))
            key=nativeSequenceClock?sampleNativeSequenceKey(*track,association.seconds):sample(*track,association.seconds);
        if(donor) {
            const auto running=sample(*donor,upperBodyBone&&association.carry?association.carrySeconds:association.runningSeconds);
            key.qx=running.qx;key.qy=running.qy;key.qz=running.qz;key.qw=running.qw;
            if(donorHeight) {
                key.tx=0;key.ty=0;key.tz=running.tz;
            }
        }
        if(nativeRootFlags&&((*nativeRootFlags)[index]&0x40u)) {
            key.ty=0;
            if((*nativeRootFlags)[index]&0x80u)key.tx=0;
        }
        if(channels[index]&2u) {
            const float weight=retailPsp?association.weight*(association.partial?1.0f:1.0f-partialSequenceWeight):association.partial?
                association.weight/std::max(1.0f,partialTranslationWeight):
                association.weight*(1.0f-std::min(1.0f,partialTranslationWeight));
            translationWeight+=weight;
            if(donorHeight)runningRootHeight+=key.tz*weight;
            translation[0]+=key.tx*weight;
            translation[1]+=key.ty*weight;
            translation[2]+=key.tz*weight;
        }
        if(channels[index]&1u) {
            const float weight=retailPsp?association.weight*(association.partial?1.0f:1.0f-partialSequenceWeight):association.partial?
                association.weight/std::max(1.0f,partialRotationWeight):
                association.weight*(1.0f-std::min(1.0f,partialRotationWeight));
            const float quaternion[]={key.qx*weight,key.qy*weight,key.qz*weight,key.qw*weight};
            float dot=0;
            for(size_t axis=0;axis<4;++axis)dot+=rotation[axis]*quaternion[axis];
            for(size_t axis=0;axis<4;++axis)
                rotation[axis]+=dot<0?-quaternion[axis]:quaternion[axis];
        }
    }
    Matrix result=bind;
    const float length=std::sqrt(rotation[0]*rotation[0]+rotation[1]*rotation[1]+
        rotation[2]*rotation[2]+rotation[3]*rotation[3]);
    if(length>0) {
        const double x=rotation[0]/length,y=rotation[1]/length,z=rotation[2]/length,w=rotation[3]/length;
        double scale[3];
        for(size_t axis=0;axis<3;++axis)
            scale[axis]=std::sqrt(bind[axis*4]*bind[axis*4]+bind[axis*4+1]*bind[axis*4+1]+bind[axis*4+2]*bind[axis*4+2]);
        result[0]=(1-2*(y*y+z*z))*scale[0];result[1]=2*(x*y+z*w)*scale[0];result[2]=2*(x*z-y*w)*scale[0];
        result[4]=2*(x*y-z*w)*scale[1];result[5]=(1-2*(x*x+z*z))*scale[1];result[6]=2*(y*z+x*w)*scale[1];
        result[8]=2*(x*z+y*w)*scale[2];result[9]=2*(y*z-x*w)*scale[2];result[10]=(1-2*(x*x+y*y))*scale[2];
    } else if(retailPsp&&length==0&&!keepNeutralJaw) {
        // The VCS gameplay jaw has a rotated neutral hinge. A
        // locomotion association without a jaw rotation must retain that bind
        // basis. An authored jaw channel still contributes its quaternion above.
        // Other PSP frames use the zero-accumulator identity rotation.
        const CAnimKey identityRotation;
        result=poseLocalKey(bind,identityRotation,1u,true);
    }
    if(lockTranslation&&bone.boneId==0u)result[14]+=runningRootHeight;
    if(!lockTranslation) {
        if(retailPsp) {
            // # PSP 0x48FFC uses one partial complement per bound sequence. A translated channel writes its weighted sum without a bind residual.
            if(translatedSequence)for(size_t axis=0;axis<3;++axis)result[12+axis]=translation[axis];
            if(nativeRootFlags) {
                result[12]=translation[0]+bind[12];result[13]=translation[1]+bind[13];
                const double height=translation[2];
                // # Landing and swimming clips lower the pelvis relative to the standing root. Fading that origin too applies the drop twice.
                const double bindWeight=rootPose==eNativeRootPose::VcsRelativeRoot ?
                    1.0 : std::clamp(2.5*height+2.0,0.0,1.0);
                result[14]=height+bind[14]*bindWeight;
            }
        } else for(size_t axis=0;axis<3;++axis) {
            const float bindWeight=nativeRootFlags?1.0f:1.0f-std::min(1.0f,translationWeight);
            result[12+axis]=translation[axis]/std::max(1.0f,translationWeight)+
                bindWeight*float(bind[12+axis]);
        }
    }
    if(!std::all_of(result.begin(),result.end(),[](double value){return std::isfinite(value);}))
        throw std::runtime_error("Native animation associations produced a non-finite bone frame.");
    return result;
}
}

std::array<float,2> NativeAnimationRootDelta(const CAnimFile& animation,
    uint16_t associationFlags,float fromSeconds,float toSeconds,bool mirrored) {
    if(!(associationFlags&0x40u)||!std::isfinite(fromSeconds)||!std::isfinite(toSeconds))return {};
    const auto root=std::find_if(animation.tracks().begin(),animation.tracks().end(),
        [](const auto& track){return track.boneId==0&&(track.channelFlags&2u)&&!track.keys.empty();});
    if(root==animation.tracks().end())return {};
    const float duration=std::max(0.0f,animation.durationSeconds());
    const auto first=sampleNativeSequenceKey(*root,std::clamp(fromSeconds,0.0f,duration));
    const auto last=sampleNativeSequenceKey(*root,std::clamp(toSeconds,0.0f,duration));
    const float x=(associationFlags&0x80u)?(last.tx-first.tx)*(mirrored?-1.0f:1.0f):0.0f;
    const float y=last.ty-first.ty;
    return std::isfinite(x)&&std::isfinite(y)?std::array<float,2>{x,y}:std::array<float,2>{};
}

bool NativeAnimationForwardAngle(const CModelFile& model,float& degrees) {
    const auto& bytes=model.rawBytes();
    const auto& bones=model.armatureBones();
    if(bones.empty() || bytes.size()<0x28u ||
        nativeU32(bytes,0)!=0x006D646Cu ||
        (model.modelKind()!=eModelKind::PedModel &&
            model.modelKind()!=eModelKind::CutsceneModel))return false;
    try {
        const uint32_t clump=nativeU32(bytes,0x24u);
        if(!clump || uint64_t(clump)+0x10u>bytes.size())return false;
        const uint32_t clumpType=nativeU32(bytes,clump);
        if(clumpType!=0x00000002u && clumpType!=0x0000AA02u)return false;
        const uint32_t sentinel=clump+8u;
        std::vector<uint32_t> visited;
        for(uint32_t link=nativeU32(bytes,sentinel);link && link!=sentinel;) {
            if(link<0x1Cu || uint64_t(link)+8u>bytes.size() ||
                std::find(visited.begin(),visited.end(),link)!=visited.end())return false;
            visited.push_back(link);
            const uint32_t atomic=link-0x1Cu;
            if(uint64_t(atomic)+0x34u>bytes.size())return false;
            const uint32_t tag=nativeU32(bytes,atomic);
            if((tag!=0x0004AA01u && tag!=0x0000AA01u && tag!=0x01050001u &&
                (tag&0xFFFF00FFu)!=0x00040001u) ||
                nativeU32(bytes,size_t(atomic)+0x18u)!=clump)return false;
            const uint32_t frame=nativeU32(bytes,size_t(atomic)+4u);
            const uint32_t hierarchy=nativeU32(bytes,size_t(atomic)+0x2Cu);
            if(frame && uint64_t(frame)+0x90u<=bytes.size() && hierarchy &&
                uint64_t(hierarchy)+0x38u<=bytes.size() && nativeU32(bytes,hierarchy)==0x3000u) {
                const uint32_t anchor=nativeU32(bytes,size_t(hierarchy)+0x34u);
                if(std::any_of(bones.begin(),bones.end(),[&](const auto& bone){return bone.offset==anchor;})) {
                    // # Native ped clips face +Y before the sampler removes the atomic frame.
                    const Matrix outputFrame=inverse(nativeMatrix(bytes,size_t(frame)+0x50u));
                    if(std::hypot(outputFrame[4],outputFrame[5])<=1e-8)return false;
                    degrees=float(std::atan2(outputFrame[5],outputFrame[4])*57.29577951308232);
                    return std::isfinite(degrees);
                }
            }
            link=nativeU32(bytes,link);
        }
    } catch(const std::exception&) {
        return false;
    }
    return false;
}

static bool SampleModelAnimationImpl(const CModelFile& model,const CAnimFile& animation,
    float seconds,bool lockRootMotion,const std::vector<CModelPoint>& sourcePoints,
    std::vector<CModelPoint>& animatedPoints,std::vector<CModelPoint>& animatedBones,std::string& errorMessage,
    const CAnimFile* secondary, float secondarySeconds, float secondaryWeight,
    const CAnimFile* upper, float upperSeconds, float upperWeight,
    std::vector<std::array<float,16>>* animatedFrames=nullptr,bool mirror=false,bool cutsceneSpace=false,
    bool nativePartialTracks=false,const std::vector<CAnimationPoseLayer>* associations=nullptr,
    unsigned relativeRoot=0,const CPedAimPose* aim=nullptr,CAnimationTransition* transition=nullptr,
    bool staticBindPose=false,const std::vector<std::array<float,16>>* suppliedFrames=nullptr,
    const CPedLookPose* look=nullptr,
    const std::vector<uint16_t>* nativeScriptRootFlags=nullptr,
    unsigned rootVerticalMode=0,bool nativeSequenceClock=false,
    eNativeRootPose rootPose=eNativeRootPose::Script,bool strictViewer=false,
    size_t requestedBone=SIZE_MAX,CModelPoint* requestedPosition=nullptr,
    const std::vector<CAnimTrack>* primaryTracks=nullptr) {
    if(animatedFrames)animatedFrames->clear();
    try {
        const auto& bones=model.armatureBones();const auto& bytes=model.rawBytes();
        if(bytes.size()<4u || nativeU32(bytes,0)!=0x006D646Cu || bones.empty() || !std::isfinite(seconds))
            throw std::runtime_error("Open a Leeds model with a skeleton to preview this animation.");
        const bool retailPsp=model.hasNativePspSkinPalette()&&animation.usesVcsNativeSequenceIds();
        nativeSequenceClock=nativeSequenceClock||retailPsp;
        const bool strictPed=strictViewer && model.modelKind()==eModelKind::PedModel && !model.isDesktopRwDff();
        const bool nativePspCut = model.modelKind()==eModelKind::CutsceneModel &&
            model.hasNativePspSkinPalette() &&
            std::any_of(model.previewSkinWeights().begin(),model.previewSkinWeights().end(),[](const auto& w){return w.valid;});
        const bool strictBind = strictPed || nativePspCut;
        if(strictBind && !model.pspBindPoseError().empty())throw std::runtime_error(model.pspBindPoseError());
        if(strictPed && !animation.rawBytes().empty()) {
            if(!animation.nativeSequenceIdFlag() || animation.isIfp() || !animation.hasDecodedMotion())throw std::runtime_error("Select the source game before playing a native ANIM.");
            for(const auto& track:animation.tracks()) {
                const auto channels=track.channelFlags&7u;
                if((channels!=1u&&channels!=3u)||track.keyStride!=(channels==3u?16u:10u))throw std::runtime_error("Unsupported native pedestrian ANIM flags or key stride.");
            }
        }
        Matrix atomic=identity();size_t paletteOffset=0u;uint32_t paletteCount=0u;
        for(size_t offset=singleSkinAtomicOffset(model);offset+0x34u<=bytes.size();offset+=4u){
            const uint32_t tag=nativeU32(bytes,offset);
            if(tag!=0x0004AA01u && tag!=0x0000AA01u && tag!=0x01050001u && (tag&0xFFFF00FFu)!=0x00040001u)continue;
            const uint32_t frame=nativeU32(bytes,offset+4u),geometry=nativeU32(bytes,offset+0x14u),hierarchy=nativeU32(bytes,offset+0x2Cu);
            if(!frame || uint64_t(frame)+0x90u>bytes.size() || !geometry || uint64_t(geometry)+0x20u>bytes.size() || !hierarchy || uint64_t(hierarchy)+0x38u>bytes.size())continue;
            if(nativeU32(bytes,hierarchy)!=0x3000u)continue;
            const uint32_t anchor=nativeU32(bytes,hierarchy+0x34u);
            if(std::none_of(bones.begin(),bones.end(),[&](const CModelBone& bone){return bone.offset==anchor;}))continue;
            const bool nativePspPed = strictBind || (model.hasNativePspSkinPalette() &&
                model.modelKind()==eModelKind::PedModel);

            const bool sharedGameplayRoot = frame == anchor && !strictViewer && !cutsceneSpace &&
                model.modelKind() == eModelKind::PedModel && !animation.usesVcsNativeSequenceIds();
            if (nativePspPed && !sharedGameplayRoot) {
                std::array<float,16> attachment;
                if (!NativeFrameMatrixRelativeToParent(bytes, frame,
                    nativeU32(bytes,size_t(anchor)+4u), attachment))
                    throw std::runtime_error("The model's mesh is not attached to its bones.");
                std::copy(attachment.begin(), attachment.end(), atomic.begin());
            } else atomic=nativeMatrix(bytes,size_t(frame)+0x50u);
            const uint32_t auxiliary=nativeU32(bytes,size_t(geometry)+0x18u);
            if(auxiliary && uint64_t(auxiliary)+16u<=bytes.size()) {
                const uint32_t skinBoneCount=nativeU32(bytes,auxiliary);
                const uint32_t hierarchyBoneCount=nativeU32(bytes,size_t(hierarchy)+4u);
                if(skinBoneCount && skinBoneCount==hierarchyBoneCount) {
                    paletteOffset=nativeU32(bytes,size_t(auxiliary)+12u);
                    paletteCount=skinBoneCount;
                    if(!paletteOffset || paletteCount>256u ||
                        uint64_t(paletteOffset)+uint64_t(paletteCount)*64u>bytes.size())
                        throw std::runtime_error("The model's bone matrix table is incomplete.");
                }
            }
            break;
        }
        if(strictBind && (!paletteOffset || paletteCount!=bones.size()))throw std::runtime_error("The model's rest-pose bone matrices are missing or incomplete.");
        const Matrix inverseAtomic=inverse(atomic);
        const Matrix outputFrame=cutsceneSpace?identity():inverseAtomic;
        std::vector<std::string> boneNames;
        boneNames.reserve(bones.size());
        for(const auto& bone:bones)boneNames.push_back(normalizedName(bone.name));
        std::vector<CAnimationPoseLayer> preparedAssociations;
        std::vector<std::vector<CAnimTrack>> mirroredTracks;
        if(associations&&std::any_of(associations->begin(),associations->end(),
            [retailPsp](const auto& association){return association.mirrored&&(association.weight>0||retailPsp);})) {
            Matrix reflection=identity();reflection[0]=-1;
            const Matrix nativeReflection=multiply(atomic,multiply(reflection,inverseAtomic));
            preparedAssociations=*associations;
            mirroredTracks.resize(associations->size());
            for(size_t index=0;index<preparedAssociations.size();++index) {
                auto& association=preparedAssociations[index];
                if(!association.mirrored||(association.weight<=0&&!retailPsp))continue;
                // Mirror this association's authored channels before mixing.
                // Missing partial tracks continue to use the unmirrored base.
                mirroredTracks[index]=nativeScriptRootFlags?
                    mirroredNativeRootAssociationTracks(model,association,boneNames,nativeSequenceClock):
                    mirroredNativeAssociationTracks(model,association,lockRootMotion,boneNames,nativeReflection,nativeSequenceClock);
                association.tracks=&mirroredTracks[index];association.mirrored=false;
                association.canonicalTracks=true;
            }
            associations=&preparedAssociations;
        }
        const AnimationTracks firstTracks(associations?nullptr:&animation,primaryTracks,&model,strictPed);
        const AnimationTracks secondTracks(associations?nullptr:secondary,nullptr,&model);
        const AnimationTracks upperTracks(associations?nullptr:upper,nullptr,&model);
        std::vector<AnimationTracks> associationTracks;
        const bool upperBodyMask=associations&&std::any_of(associations->begin(),associations->end(),
            [](const auto& association){return association.upperBodyOnly||association.lowerBodyOnly||association.keepWeaponPose;});
        if(associations) {
            associationTracks.reserve(associations->size());
            for(const auto& association:*associations)
                associationTracks.emplace_back(association.animation,association.tracks,&model,false,association.canonicalTracks);
        }
        std::vector<Matrix> bindLocal(bones.size()),bindWorld(bones.size()),poseWorld(bones.size());
        std::vector<uint8_t> state(bones.size(),0u);
        bool hasPoseTrack=false;
        std::function<void(size_t)> compose=[&](size_t index){
            if(state[index]==2u)return;
            if(state[index]==1u)throw std::runtime_error("Model skeleton contains a parent cycle.");
            state[index]=1u;const auto& bone=bones[index];
            bindLocal[index]=nativeMatrix(bytes,size_t(bone.offset)+0x10u);
            const bool scriptRoot=nativeScriptRootFlags&&bone.boneId==0u;
            const bool lock=(!scriptRoot&&lockRootMotion&&
                bone.boneId==0u);
            Matrix local;
            if(associations) {
                const bool upperBody=!upperBodyMask||nativeWeaponUpperBodyBone(bones,index);
                hasPoseTrack=hasPoseTrack||nativeAssociationHasPoseTrack(bone,*associations,
                    lock,&associationTracks,&boneNames[index],upperBody);
                const bool gameplayJaw=retailPsp&&model.modelKind()==eModelKind::PedModel&&
                    boneNames[index]=="jaw"&&(bone.retailHierarchyId==6u||unnumberedGameplayJaw(model,bone));
                local=nativeAssociationPose(bindLocal[index],bone,*associations,lock,&associationTracks,
                    &boneNames[index],upperBody,scriptRoot?nativeScriptRootFlags:nullptr,nativeSequenceClock,
                    retailPsp,gameplayJaw,rootPose);
                applyTurnToTorso(local,bone,aim);
            }
            else {
                const auto* track=firstTracks.find(bone,boneNames[index]);
                const auto* other=secondTracks.find(bone,boneNames[index]);
                const float upperMask=upper?upperBodyBoneWeight(boneNames[index]):0.0f;
                const auto* upperTrack=(upper&&(nativePartialTracks||upperMask>0))?upperTracks.find(bone,boneNames[index]):nullptr;
                if(nativePartialTracks) {
                    hasPoseTrack=hasPoseTrack||activePoseTrack(upperTrack?upperTrack:track,1.0f,lock);
                } else hasPoseTrack=hasPoseTrack||
                    activePoseTrack(track,secondary?1.0f-secondaryWeight:1.0f,lock)||
                    activePoseTrack(other,secondaryWeight,lock)||
                    activePoseTrack(upperTrack,upperWeight*upperMask,lock);
                local=(secondary||upper)?blendedPoseLocal(bindLocal[index],track,seconds,other,secondarySeconds,secondaryWeight,lock,
                    upperTrack,upperSeconds,upperWeight*upperMask,nativeSequenceClock):
                    (track?((strictPed||nativeSequenceClock)?poseLocalKey(bindLocal[index],sampleNativeSequenceKey(*track,seconds),track->channelFlags,lock):poseLocal(bindLocal[index],*track,seconds,lock)):bindLocal[index]);
                if(UltraCutsceneBlend&&track&&!secondary&&!upper&&!nativePartialTracks&&
                   index!=0&&track->keys.size()>2&&seconds>track->keys.front().time&&seconds<track->keys.back().time) {
                    const auto& name=boneNames[index];
                    const bool mouth=name.find("jaw")!=std::string::npos||name.find("lip")!=std::string::npos||
                        name.find("corner")!=std::string::npos;
                    const auto sampleAt=[&](float time) {
                        return (strictPed||nativeSequenceClock)?sampleNativeSequenceKey(*track,time):sample(*track,time);
                    };
                    const float window=mouth?.009f:.013f;
                    const auto before=sampleAt(seconds-window);
                    auto center=sampleAt(seconds);
                    const auto after=sampleAt(seconds+window);
                    const auto sign=[&](const CAnimKey& key) {
                        return center.qx*key.qx+center.qy*key.qy+center.qz*key.qz+center.qw*key.qw<0?-1.f:1.f;
                    };
                    const float a=.18f*sign(before),b=.18f*sign(after);
                    const auto blend=[&](float x,float y,float z){return a*x+.64f*y+b*z;};
                    center.qx=blend(before.qx,center.qx,after.qx);
                    center.qy=blend(before.qy,center.qy,after.qy);
                    center.qz=blend(before.qz,center.qz,after.qz);
                    center.qw=blend(before.qw,center.qw,after.qw);
                    const float length=std::sqrt(center.qx*center.qx+center.qy*center.qy+
                        center.qz*center.qz+center.qw*center.qw);
                    if(length>.001f) {
                        center.qx/=length;center.qy/=length;center.qz/=length;center.qw/=length;
                        const auto translate=[&](float x,float y,float z,float rest) {
                            const float smooth=y+std::clamp(.18f*(x+z-2*y),-.001f,.001f);
                            return mouth?smooth+std::clamp(.16f*(smooth-rest),-.002f,.002f):smooth;
                        };
                        center.tx=translate(before.tx,center.tx,after.tx,bindLocal[index][12]);
                        center.ty=translate(before.ty,center.ty,after.ty,bindLocal[index][13]);
                        center.tz=translate(before.tz,center.tz,after.tz,bindLocal[index][14]);
                        local=poseLocalKey(bindLocal[index],center,track->channelFlags,lock);
                    }
                }
                if(nativePartialTracks) {
                    const auto* selected=upperTrack?upperTrack:track;
                    const float selectedTime=upperTrack?upperSeconds:seconds;
                    local=selected?(nativeSequenceClock?poseLocalKey(bindLocal[index],
                        sampleNativeSequenceKey(*selected,selectedTime),selected->channelFlags,lock):
                        poseLocal(bindLocal[index],*selected,selectedTime,lock)):bindLocal[index];
                }
                if(cutsceneSpace&&nativePspCut&&retailPsp&&!staticBindPose&&!lock&&
                    !secondary&&!upper&&!nativePartialTracks&&bone.retailHierarchyId==8u&&
                    track&&track->keys.size()>1&&(track->channelFlags&2u)&&
                    (track->channelFlags&animation.nativeSequenceIdFlag())&&(track->tag&255u)==8u) {
                    // Use the opening translation as the reference on a simple
                    // converted rig. Keep subsequent authored deltas and rotation.
                    const auto& origin=track->keys.front();
                    const float x=bindLocal[index][12]-origin.tx;
                    const float y=bindLocal[index][13]-origin.ty;
                    const float z=bindLocal[index][14]-origin.tz;
                    const float offset2=x*x+y*y+z*z;
                    if(std::isfinite(offset2)&&offset2>0.004f*0.004f&&offset2<0.080f*0.080f&&
                        sparseVcsCutsceneJaw(model,bone)) {
                        local[12]+=x;local[13]+=y;local[14]+=z;
                    }
                }
                if (rootVerticalMode && lock && bone.boneId == 0u && track &&
                    (track->channelFlags & 2u)) {
                    const float firstHeight=rootVerticalMode==2u?0.0f:
                        (nativeSequenceClock?sampleNativeSequenceKey(*track,seconds):sample(*track,seconds)).tz;
                    const float secondHeight=other&&(other->channelFlags&2u)?
                        (nativeSequenceClock?sampleNativeSequenceKey(*other,secondarySeconds):sample(*other,secondarySeconds)).tz:firstHeight;
                    local[14]=bindLocal[index][14]+firstHeight+
                        (secondHeight-firstHeight)*secondaryWeight;
                }
                if(relativeRoot&&bone.boneId==0)
                    RelativeRootTranslation(local,bindLocal[index],track,seconds,other,secondarySeconds,secondaryWeight,relativeRoot==2,nativeSequenceClock);
            }
            if(bone.parentIndex!=0xFFFFFFFFu){
                if(bone.parentIndex>=bones.size())throw std::runtime_error("Model bone parent is out of range.");
                compose(bone.parentIndex);bindWorld[index]=multiply(bindWorld[bone.parentIndex],bindLocal[index]);poseWorld[index]=multiply(poseWorld[bone.parentIndex],local);
            }else{bindWorld[index]=bindLocal[index];poseWorld[index]=local;}
            if(aim&&aim->weight>0&&upperBodyMask&&bone.boneId==3u)
                composeAimedTorso(poseWorld[index],local,bones,bone.parentIndex,bindLocal,*associations,
                    &associationTracks,&boneNames,nativeSequenceClock,retailPsp);
            state[index]=2u;
        };
        if(requestedPosition) {
            if(requestedBone>=bones.size())throw std::runtime_error("The requested animation bone is out of range.");
            compose(requestedBone);
            Matrix pose=poseWorld[requestedBone];
            if(mirror) {
                const size_t source=mirroredBoneSources(boneNames)[requestedBone];
                compose(source);
                Matrix reflection=identity();reflection[0]=-1;
                const Matrix nativeReflection=multiply(atomic,multiply(reflection,inverseAtomic));
                const Matrix displacement=multiply(poseWorld[source],inverse(bindWorld[source]));
                pose=multiply(nativeReflection,
                    multiply(displacement,multiply(nativeReflection,bindWorld[requestedBone])));
            }
            if(hasPoseTrack) {
                *requestedPosition=transform(outputFrame,{float(pose[12]),float(pose[13]),float(pose[14])});
                animatedPoints.clear();animatedBones.clear();errorMessage.clear();
                return true;
            }
        }
        for(size_t index=0;index<bones.size();++index)compose(index);
        if(suppliedFrames) {
            if(suppliedFrames->size()!=bones.size())throw std::runtime_error("Native look requires a complete sampled skeleton.");
            for(size_t index=0;index<bones.size();++index) {
                Matrix supplied;
                std::copy((*suppliedFrames)[index].begin(),(*suppliedFrames)[index].end(),supplied.begin());
                poseWorld[index]=multiply(atomic,supplied);
            }
        }
        nativeWeaponAim(bones,poseWorld,outputFrame,aim);
        if(mirror) {
            Matrix reflection=identity();reflection[0]=-1;
            const Matrix nativeReflection=multiply(atomic,multiply(reflection,inverseAtomic));
            poseWorld=mirroredNativePose(bindWorld,poseWorld,mirroredBoneSources(boneNames),nativeReflection);
        }
        auto* poseTransition=transition?transition:aim?aim->transition:nullptr;
        blendAnimationWorld(bones,poseWorld,poseTransition);
        // # Queries and drawing use the same sole, even if only the bones were requested.
        CSkinBoneBinding skinBinding;
        const bool planting=aim&&aim->contacts;
        if((planting||!sourcePoints.empty())&&
            !ResolveSkinBoneBinding(model,skinBinding,errorMessage,strictBind,paletteCount))
            throw std::runtime_error(errorMessage);
        const auto& paletteBones=skinBinding.paletteBones;
        const size_t count=paletteBones.size();
        const bool direct=model.skinWeightsUseBoneIndices();
        const auto bindingMatrix=[&](size_t index) {
            const uint32_t bone=paletteBones[index];
            const size_t matrixIndex=strictBind?index:direct?
                (model.hasNativePspSkinPalette()?bones[bone].retailHierarchyOrdinal:
                    bones[bone].nodeId):index;
            if(paletteOffset&&matrixIndex<paletteCount)return nativeMatrix(bytes,paletteOffset+matrixIndex*64u);
            return multiply(inverse(bindWorld[bone]),atomic);
        };
        if(planting) {
            const auto soles=pedSoleHeights(model,poseWorld,outputFrame,*aim,skinBinding,bindingMatrix);
            plantPedFeet(bones,poseWorld,outputFrame,aim,&soles);
        }
        if(aim)alignPedGrip(bones,poseWorld,outputFrame,*aim,poseTransition);
        nativePedLook(bones,poseWorld,outputFrame,look);
        animatedBones.resize(bones.size());
        for(size_t index=0;index<bones.size();++index)animatedBones[index]=transform(outputFrame,{float(poseWorld[index][12]),float(poseWorld[index][13]),float(poseWorld[index][14])});
        if(animatedFrames) {
            animatedFrames->resize(poseWorld.size());
            for(size_t index=0;index<poseWorld.size();++index) {
                const auto frame=multiply(outputFrame,poseWorld[index]);
                for(size_t cell=0;cell<16;++cell)(*animatedFrames)[index][cell]=float(frame[cell]);
            }
        }
        if(requestedPosition)*requestedPosition=animatedBones[requestedBone];
        if(sourcePoints.empty()) {
            if(!hasPoseTrack&&!staticBindPose)
                throw std::runtime_error("Animation has no active authored tracks matching the model skeleton.");
            animatedPoints.clear();errorMessage.clear();
            return true;
        }
        std::vector<Matrix> skinMatrices;
        skinMatrices.reserve(count);
        for(size_t index=0;index<count;++index) {
            const auto bone=paletteBones[index];
            skinMatrices.push_back(bone<bones.size()?
                multiply(outputFrame,multiply(poseWorld[bone],bindingMatrix(index))):identity());
        }
        std::vector<NormalTransform> skinNormals;
        skinNormals.reserve(skinMatrices.size());
        for (const auto& matrix : skinMatrices) skinNormals.push_back(prepareNormalTransform(matrix));
        animatedPoints=sourcePoints;
        const auto& skin=model.previewSkinWeights();
        if(strictBind && !sourcePoints.empty() && skin.size()!=sourcePoints.size())throw std::runtime_error("Native skin does not cover every vertex.");
        // # Blended ankle and calf weights can leave the edge of a shoe a few millimetres below its support after the knee has flexed.
        const float ground=planting&&aim->standingFrame[10]>0?
            (aim->contacts->position[2]-aim->standingFrame[14])/aim->standingFrame[10]:
            std::numeric_limits<float>::lowest();
        const bool checkAlignment=strictBind&&!model.hasNativePspSkinPalette();
        size_t skinnedVertices=0;
        uint32_t rigidBone=UINT32_MAX;
        bool rigidBinding=true;
        for(size_t index=0;index<sourcePoints.size() && index<skin.size();++index){
            const auto& weights=skin[index];
            if(!weights.valid) {
                if(strictBind)throw std::runtime_error("Missing native vertex weights.");
                rigidBinding=false;
                if(cutsceneSpace)animatedPoints[index]=transform(atomic,sourcePoints[index]);
                continue;
            }
            CModelPoint result{};double total=0.0;
            for(uint32_t influence=0;influence<std::min(CModelSkinWeights::MaxInfluences,weights.influenceCount);++influence){
                const auto& item=weights.influences[influence];
                if(item.weight<=0.0f)continue;
                const uint32_t raw=item.rawMatrixIndex;
                if(checkAlignment&&(raw&3u))throw std::runtime_error("Unaligned PS2 matrix token.");
                const uint32_t matrixIndex=skinBinding.paletteIndex(item);
                if(matrixIndex>=skinMatrices.size() || paletteBones[matrixIndex]==0xFFFFFFFFu)
                    throw std::runtime_error("Vertex "+std::to_string(index)+" references unresolved skin palette entry "+
                        std::to_string(item.boneIndex)+" of "+std::to_string(skinMatrices.size())+
                        " (native palette "+std::to_string(paletteCount)+", direct="+std::to_string(direct)+
                        ", skeleton="+std::to_string(bones.size())+").");
                const uint32_t boundBone=paletteBones[matrixIndex];
                if(rigidBone==UINT32_MAX)rigidBone=boundBone;
                else if(rigidBone!=boundBone)rigidBinding=false;
                const auto p=transform(skinMatrices[matrixIndex],sourcePoints[index],skinNormals[matrixIndex]);
                result.x+=p.x*item.weight;result.y+=p.y*item.weight;result.z+=p.z*item.weight;
                if(p.hasNormal) {
                    result.nx+=p.nx*item.weight;result.ny+=p.ny*item.weight;result.nz+=p.nz*item.weight;
                    result.hasNormal=true;
                }
                if(p.hasPs2Normal) {
                    result.ps2Nx+=p.ps2Nx*item.weight;result.ps2Ny+=p.ps2Ny*item.weight;result.ps2Nz+=p.ps2Nz*item.weight;
                    result.hasPs2Normal=true;
                }
                total+=item.weight;
            }
            if(total>0.0) {
                ++skinnedVertices;
                if(total!=1.0) {
                    const double scale=1.0/total;
                    result.x=float(result.x*scale);result.y=float(result.y*scale);result.z=float(result.z*scale);
                }
                if(result.z<ground)result.z=ground;
                if(result.hasNormal) {
                    const double square=double(result.nx)*result.nx+double(result.ny)*result.ny+double(result.nz)*result.nz;
                    result.hasNormal=std::isfinite(square)&&square>1e-12;
                    if(result.hasNormal) {
                        const float scale=float(1.0/std::sqrt(square));
                        result.nx*=scale;result.ny*=scale;result.nz*=scale;
                    }
                }
                animatedPoints[index]=result;
            } else if(cutsceneSpace) {
                animatedPoints[index]=transform(atomic,sourcePoints[index]);
            }
            const auto& p=animatedPoints[index];if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z))throw std::runtime_error("Animation produced an invalid vertex position.");
        }
        if(cutsceneSpace&&skin.size()<sourcePoints.size())
            for(size_t index=skin.size();index<sourcePoints.size();++index)
                animatedPoints[index]=transform(atomic,sourcePoints[index]);
        const bool requiresSkin=model.modelKind()==eModelKind::PedModel||
            model.modelKind()==eModelKind::CutsceneModel;
        if(!sourcePoints.empty()&&(requiresSkin||paletteCount>0||direct)&&skinnedVertices==0)
            throw std::runtime_error("The skinned model has no vertices bound to its native skeleton.");
        const bool staticCutsceneProp=cutsceneSpace&&!sourcePoints.empty()&&
            skinnedVertices==sourcePoints.size()&&rigidBinding&&rigidBone!=UINT32_MAX;
        if(!hasPoseTrack&&!staticCutsceneProp&&!staticBindPose)
            throw std::runtime_error("Animation has no active authored tracks matching the model skeleton.");
        errorMessage.clear();return true;
    }catch(const std::exception& exception){errorMessage=exception.what();animatedPoints.clear();animatedBones.clear();if(animatedFrames)animatedFrames->clear();return false;}
}

bool SampleModelAnimation(const CModelFile& model,const CAnimFile& animation,
    float seconds,bool lockRootMotion,const std::vector<CModelPoint>& sourcePoints,
    std::vector<CModelPoint>& animatedPoints,std::vector<CModelPoint>& animatedBones,std::string& errorMessage) {
    return SampleModelAnimationImpl(model,animation,seconds,lockRootMotion,sourcePoints,
        animatedPoints,animatedBones,errorMessage,nullptr,0,0,nullptr,0,0,
        nullptr,false,false,false,nullptr,0,nullptr,nullptr,
        (model.modelKind()==eModelKind::PedModel ||
         (model.modelKind()==eModelKind::CutsceneModel && model.hasNativePspSkinPalette())) && animation.rawBytes().empty() &&
            !animation.hasDecodedMotion(),nullptr,nullptr,nullptr,0,false,eNativeRootPose::Script,true);
}

bool SampleGameModelAnimation(const CModelFile& model,const CAnimFile& animation,
    float seconds,bool lockRootMotion,const std::vector<CModelPoint>& sourcePoints,
    std::vector<CModelPoint>& animatedPoints,std::vector<CModelPoint>& animatedBones,std::string& errorMessage) {
    if(!animation.hasDecodedMotion()) {
        errorMessage="The game animation has no readable movement.";
        animatedPoints.clear();
        animatedBones.clear();
        return false;
    }
    // # Game loading already selects VCS. Merged native banks use the decoded IFP storage, so the standalone file-preview checks do not apply.
    return SampleModelAnimationImpl(model,animation,seconds,lockRootMotion,sourcePoints,
        animatedPoints,animatedBones,errorMessage,nullptr,0,0,nullptr,0,0);
}

bool SampleGameModelBonePosition(const CModelFile& model,
    const CAnimFile& animation,float seconds,bool lockRootMotion,bool mirrored,
    size_t boneIndex,CModelPoint& position,std::string& error) {
    position={};
    if(!animation.hasDecodedMotion()||boneIndex>=model.armatureBones().size()) {
        error="The game animation or requested bone is unavailable.";
        return false;
    }
    std::vector<CModelPoint> points,bones;
    return SampleModelAnimationImpl(model,animation,seconds,lockRootMotion,{},points,bones,error,
        nullptr,0,0,nullptr,0,0,nullptr,mirrored,false,false,nullptr,0,nullptr,nullptr,
        false,nullptr,nullptr,nullptr,0,false,eNativeRootPose::Script,false,boneIndex,&position);
}

bool SampleNativeRootAssociations(const CModelFile& model,
    const std::vector<CAnimationPoseLayer>& associations,
    const std::vector<uint16_t>& nativeFlags,
    const std::vector<CModelPoint>& sourcePoints,std::vector<CModelPoint>& points,
    std::vector<CModelPoint>& bones,std::string& error,
    std::vector<std::array<float,16>>* frames,CAnimationTransition* transition,
    eNativeRootPose pose) {
    if(frames)frames->clear();
    if(model.modelKind()!=eModelKind::PedModel||associations.empty()||
        associations.size()>11||nativeFlags.size()!=associations.size()) {
        error="Native root pose requires an original pedestrian model and matching association flags.";
        return false;
    }
    for(const auto& association:associations)
        if(!association.animation||(!association.tracks&&!association.animation->hasDecodedMotion())||
            (association.tracks&&association.tracks->empty())||
            !std::isfinite(association.seconds)||!std::isfinite(association.weight)||
            association.weight<0||association.weight>1) {
            error="Native root pose requires decoded associations, finite times and bounded weights.";
            return false;
        }
    // VCS 0x155338 retain authored Z and subtract flagged X/Y.
    // The preview retains its bind origin, unlike native19B5E8/17C8B0;
    // add the sampled displacement in that basis before both skinning and bone queries.
    const auto& first=associations.front();
    return SampleModelAnimationImpl(model,*first.animation,first.seconds,true,
        sourcePoints,points,bones,error,nullptr,0,0,nullptr,0,0,frames,false,false,false,
        &associations,0,nullptr,transition,false,nullptr,nullptr,&nativeFlags,0,
        pose!=eNativeRootPose::Script,pose);
}

bool SampleVcsScriptAssociations(const CModelFile& model,
    const std::vector<CAnimationPoseLayer>& associations,
    const std::vector<uint16_t>& nativeFlags,
    const std::vector<CModelPoint>& sourcePoints,std::vector<CModelPoint>& points,
    std::vector<CModelPoint>& bones,std::string& error,
    std::vector<std::array<float,16>>* frames,CAnimationTransition* transition) {
    return SampleNativeRootAssociations(model,associations,nativeFlags,
        sourcePoints,points,bones,error,frames,transition);
}

bool SampleVcsPedEntityPose(const CModelFile& model,
    const CAnimFile& animation,float seconds,
    std::vector<CNativePedBoneFrame>& frames,std::string& error) {
    frames.clear();
    try {
        const auto& bytes=model.rawBytes();
        const auto range=[&](size_t offset,size_t size) {
            return offset<=bytes.size()&&size<=bytes.size()-offset;
        };
        if(!range(0,0x28)||nativeU32(bytes,0)!=0x006D646Cu||
            !std::isfinite(seconds))
            throw std::runtime_error("Native VCS pedestrian pose requires a finite time and an original Leeds model.");
        const uint32_t clump=nativeU32(bytes,0x24);
        if(!clump||!range(clump,0x0C))
            throw std::runtime_error("Native pedestrian clump is unavailable.");
        const uint32_t atomicLink=nativeU32(bytes,size_t(clump)+8);
        if(atomicLink<0x1C||!range(size_t(atomicLink)-0x1C,0x30))
            throw std::runtime_error("Native pedestrian skinned atomic is unavailable.");
        const size_t atomic=size_t(atomicLink)-0x1C;
        const uint32_t geometry=nativeU32(bytes,atomic+0x14);
        const uint32_t hierarchy=nativeU32(bytes,atomic+0x2C);
        if(!geometry||!range(geometry,0x1C)||!hierarchy||!range(hierarchy,0x38)||
            nativeU32(bytes,hierarchy)!=0x3000)
            throw std::runtime_error("Native pedestrian geometry or HAnim hierarchy is incomplete.");
        const uint32_t count=nativeU32(bytes,size_t(hierarchy)+4);
        const uint32_t information=nativeU32(bytes,size_t(hierarchy)+0x30);
        const uint32_t skin=nativeU32(bytes,size_t(geometry)+0x18);
        if(count==0||count>256||!information||!range(information,size_t(count)*8)||
            !skin||!range(skin,16)||nativeU32(bytes,skin)!=count)
            throw std::runtime_error("Native pedestrian skin and HAnim node counts disagree.");
        const uint32_t palette=nativeU32(bytes,size_t(skin)+12);
        if(!palette||!range(palette,size_t(count)*64))
            throw std::runtime_error("Native pedestrian inverse-bind palette is incomplete.");

        std::vector<Matrix> inverseBinds(count);
        for(size_t index=0;index<count;++index) {
            inverseBinds[index]=identity();
            for(size_t column=0;column<4;++column)for(size_t row=0;row<3;++row)
                inverseBinds[index][column*4+row]=readFloat(bytes,size_t(palette)+index*64+column*16+row*4);
        }
        std::vector<Matrix> nativeFrames(count);
        std::vector<int> parents;
        int parent=-1;
        size_t matchedTracks=0;
        const bool retailPsp=model.hasNativePspSkinPalette();
        std::vector<const CAnimTrack*> bound(count,nullptr);
        if(retailPsp) {
            std::vector<uint32_t> ids;
            for(size_t i=0;i<count;++i) ids.push_back(bytes[size_t(information)+i*8]);
            for(const auto& track:animation.tracks()) {
                if(track.keys.empty())continue;
                const auto ordinal=PspAnimation::lastOrdinal(ids,
                    PspAnimation::boneId(track.channelFlags,track.tag));
                if(ordinal<count)bound[ordinal]=&track;
            }
        }
        frames.reserve(count);
        for(size_t index=0;index<count;++index) {
            const size_t node=size_t(information)+index*8;
            const uint32_t tag=bytes[node];
            const unsigned flags=bytes[node+2]&3u;
            if(bytes[node+1]>=count||(index==0&&(tag!=0||flags!=0)))
                throw std::runtime_error("Native pedestrian HAnim root or node index is invalid.");
            Matrix local=identity();
            if(index!=0) {
                if(parent<0||size_t(parent)>=index)
                    throw std::runtime_error("Native pedestrian HAnim parent is unavailable.");
                const auto& child=inverseBinds[index];
                std::array<float,3> childOrigin{};
                for(size_t row=0;row<3;++row)
                    childOrigin[row]=float(-(child[row*4]*child[12]+child[row*4+1]*child[13]+
                        child[row*4+2]*child[14]));
                const auto& parentBind=inverseBinds[size_t(parent)];
                for(size_t row=0;row<3;++row)
                    local[12+row]=float(parentBind[row]*childOrigin[0]+parentBind[4+row]*childOrigin[1]+
                        parentBind[8+row]*childOrigin[2]+parentBind[12+row]);
            }
            const CAnimTrack* track=bound[index];
            if(!retailPsp) {
                const auto found=std::find_if(animation.tracks().begin(),animation.tracks().end(),
                    [tag](const auto& value) { return (value.tag&0xFFFFu)==tag&&!value.keys.empty(); });
                if(found!=animation.tracks().end())track=&*found;
            }
            if(track) {
                ++matchedTracks;
                if((track->channelFlags&7u)!=1u&&(track->channelFlags&7u)!=3u)
                    throw std::runtime_error("Native pedestrian association has an unsupported channel layout.");
                auto key=sample(*track,seconds);
                const double length=std::sqrt(double(key.qx)*key.qx+double(key.qy)*key.qy+
                    double(key.qz)*key.qz+double(key.qw)*key.qw);
                if(!std::isfinite(length)||length<=0)
                    throw std::runtime_error("Native pedestrian association quaternion is invalid.");
                key.qx=float(key.qx/length);key.qy=float(key.qy/length);
                key.qz=float(key.qz/length);key.qw=float(key.qw/length);
                local=poseLocalKey(local,key,track->channelFlags,false);
            }
            nativeFrames[index]=parent<0?local:multiply(nativeFrames[size_t(parent)],local);
            CNativePedBoneFrame output;
            output.tag=tag;
            for(size_t component=0;component<16;++component) {
                output.matrix[component]=float(nativeFrames[index][component]);
                if(!std::isfinite(output.matrix[component]))
                    throw std::runtime_error("Native pedestrian pose produced a nonfinite matrix.");
                nativeFrames[index][component]=output.matrix[component];
            }
            frames.push_back(output);
            if(flags==2u || (!retailPsp && (flags&2u)))parents.push_back(parent);
            if(flags!=3u || !retailPsp)parent=int(index);
            if(flags==1u || (!retailPsp && (flags&1u))) {
                if(parents.empty()) {
                    if(index+1!=count)
                        throw std::runtime_error("Native pedestrian HAnim parent stack underflowed.");
                    parent=-1;
                } else {
                    parent=parents.back();parents.pop_back();
                }
            }
        }
        if(matchedTracks==0)throw std::runtime_error("Native pedestrian association has no matching original HAnim tags.");
        if(!parents.empty())throw std::runtime_error("Native pedestrian HAnim has unfinished branches.");
        error.clear();return true;
    } catch(const std::exception& exception) {
        frames.clear();error=exception.what();return false;
    }
}

bool BlendSampledPedFrames(const CModelFile& model,const CAnimFile& animation,
    CAnimationTransition& transition,std::vector<std::array<float,16>>& frames,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry) {
    const auto supplied=std::move(frames);
    const std::vector<CModelPoint> noGeometry;
    const std::vector<CAnimTrack> noTracks;
    std::vector<CModelPoint> bones;
    return SampleModelAnimationImpl(model,animation,0,true,
        skinGeometry?model.previewPoints():noGeometry,points,bones,error,nullptr,0,0,nullptr,0,0,
        &frames,false,false,false,nullptr,0,nullptr,&transition,true,&supplied,nullptr,nullptr,
        0,false,eNativeRootPose::Script,false,SIZE_MAX,nullptr,&noTracks);
}

bool SeedPedPoseTransition(const CModelFile& model,const CAnimFile& animation,
    const std::vector<std::array<float,16>>& displayed,CAnimationTransition& transition,
    float clock,std::string& error) {
    // # The retail animation and the converted bank can attach the skeleton to different atomic frames. Seed from the last displayed model-space pose.
    auto frames=displayed;
    CAnimationTransition source;
    source.key=transition.appliedKey;
    source.seconds=clock;
    std::vector<CModelPoint> unused;
    if(!BlendSampledPedFrames(model,animation,source,frames,unused,error,false))return false;
    transition=std::move(source);
    return true;
}

bool SkinSampledBoneFrames(const CModelFile& model,
    const std::vector<std::array<float,16>>& frames,
    std::vector<CModelPoint>& points,std::string& error) {
    if(frames.size()!=model.armatureBones().size()||frames.empty()||
        std::any_of(frames.begin(),frames.end(),[](const auto& frame) {
            return std::any_of(frame.begin(),frame.end(),[](float value){return !std::isfinite(value);});
        })) {
        error="A physical pose requires a complete finite native skeleton.";
        points.clear();return false;
    }
    CAnimFile unusedAnimation;
    std::vector<CModelPoint> bones;
    return SampleModelAnimationImpl(model,unusedAnimation,0,true,
        model.previewPoints(),points,bones,error,nullptr,0,0,nullptr,0,0,nullptr,
        false,false,false,nullptr,0,nullptr,nullptr,true,&frames);
}

bool OffsetPedPose(const CModelFile& model,float lift,
    std::vector<CModelPoint>& points,std::vector<std::array<float,16>>* frames,
    CAnimationTransition* transition,std::string& error) {
    if(!std::isfinite(lift)){error="A pedestrian pose offset must be finite.";return false;}
    if(lift==0)return true;
    if(transition&&frames&&transition->initialized&&transition->previousLocal.size()==frames->size()) {
        // # Transitions store roots before the model's atomic transform. Keep their last displayed position when another association takes over.
        try {
            const auto& bones=model.armatureBones();
            for(size_t i=0;i<bones.size();++i) {
                if(bones[i].parentIndex<bones.size())continue;
                auto& root=transition->previousLocal[i];
                Matrix local,displayed;
                std::copy(root.begin(),root.end(),local.begin());
                std::copy((*frames)[i].begin(),(*frames)[i].end(),displayed.begin());
                const auto toNative=multiply(local,inverse(displayed));
                for(size_t axis=0;axis<3;++axis)root[12+axis]+=float(toNative[8+axis])*lift;
            }
        } catch(const std::exception& e){error=e.what();return false;}
    }
    if(frames)for(auto& matrix:*frames)matrix[14]+=lift;
    for(auto& vertex:points)vertex.z+=lift;
    return true;
}

bool GroundPedPose(const CModelFile& model,const CDeathGround& ground,
    std::vector<CModelPoint>& points,std::vector<std::array<float,16>>* frames,
    CAnimationTransition* transition,std::string& error,bool maintainContact) {
    if(!ground.valid)return true;
    if(points.empty()||!std::isfinite(ground.height)||!std::isfinite(ground.slopeX)||
        !std::isfinite(ground.slopeY)) {
        error="The pedestrian pose requires a skinned body and a finite ground plane.";return false;
    }
    // # A grounded tumble transfers weight from feet to shoulder and back. A blend between those poses can leave every vertex above the surface.
    float lift=maintainContact?std::numeric_limits<float>::lowest():0.f;
    for(const auto& vertex:points) {
        const float penetration=ground.height+ground.slopeX*vertex.x+ground.slopeY*vertex.y-vertex.z;
        if(!std::isfinite(penetration)){error="The pedestrian pose has a non-finite vertex.";return false;}
        lift=std::max(lift,penetration);
    }
    return OffsetPedPose(model,lift,points,frames,transition,error);
}

bool LayerPedLegs(const CModelFile& model,
    const std::vector<std::array<float,16>>& legs,float weight,
    std::vector<std::array<float,16>>& frames,std::string& error) {
    const auto& bones=model.armatureBones();
    if(frames.empty()||frames.size()!=bones.size()||legs.size()!=bones.size()||
        !std::isfinite(weight)||weight<0||weight>1) {
        error="Leg animation requires two complete poses and a weight between zero and one.";return false;
    }
    if(weight==0)return true;
    try {
        const auto matrix=[](const std::array<float,16>& frame) {
            Matrix result;
            std::copy(frame.begin(),frame.end(),result.begin());
            return result;
        };
        // # Transfer rotations below each hip in local space. A world-space substitution would import the other clip's pelvis position and tilt.
        std::vector<uint8_t> state(bones.size());
        auto result=frames;
        const auto compose=[&](auto& self,size_t index)->void {
            const auto id=bones[index].boneId;
            if(state[index]>=2)return;
            const auto parent=bones[index].parentIndex;
            if(state[index]==1)throw std::runtime_error("Invalid leg hierarchy.");
            state[index]=1;
            if(parent<bones.size())self(self,parent);
            if(parent>=bones.size()||(state[parent]!=2&&id!=41&&id!=51)) {
                state[index]=3;
                return;
            }
            const Matrix base=multiply(inverse(matrix(frames[parent])),matrix(frames[index]));
            const Matrix target=multiply(inverse(matrix(legs[parent])),matrix(legs[index]));
            const Matrix posed=multiply(matrix(result[parent]),blendNativeRotation(base,target,weight));
            for(size_t component=0;component<posed.size();++component)
                result[index][component]=float(posed[component]);
            state[index]=2;
        };
        for(size_t index=0;index<bones.size();++index)compose(compose,index);
        frames=std::move(result);
        error.clear();return true;
    } catch(const std::exception& exception) {error=exception.what();return false;}
}

bool LayerPedHit(const CModelFile& model,const CAnimFile& clip,
    float seconds,float end,float weight,std::vector<std::array<float,16>>& frames,
    std::vector<CModelPoint>& points,std::string& error,bool skinGeometry,bool mirrored) {
    const auto& bones=model.armatureBones();
    if(frames.size()!=bones.size()||frames.empty()||!std::isfinite(weight)||
        !std::isfinite(seconds)||!std::isfinite(end)) {
        error="A hit reaction needs a complete pose and finite clip times.";return false;
    }
    if(weight<=0)return true;
    try {
        const AnimationTracks tracks(&clip,nullptr,&model);
        std::vector<Matrix> changes(bones.size());
        std::vector<uint8_t> visited(bones.size());
        auto result=frames;
        const auto compose=[&](auto& self,size_t index)->void {
            if(visited[index]==2)return;
            if(visited[index]==1)throw std::runtime_error("Hit reaction skeleton contains a parent cycle.");
            visited[index]=1;
            const auto& bone=bones[index];
            const auto parent=bone.parentIndex;
            if(parent<bones.size())self(self,parent);
            changes[index]=parent<bones.size()?changes[parent]:identity();
            if(nativeWeaponUpperBodyBone(bones,index)) {
                Matrix base;
                std::copy(frames[index].begin(),frames[index].end(),base.begin());
                Matrix posed=multiply(changes[index],base);
                const auto* source=&bone;
                if(mirrored&&bone.boneId>=21&&bone.boneId<=35) {
                    const auto opposite=bone.boneId<31?bone.boneId+10:bone.boneId-10;
                    const auto found=std::find_if(bones.begin(),bones.end(),
                        [&](const auto& candidate){return candidate.boneId==opposite;});
                    if(found!=bones.end())source=&*found;
                }
                const auto* track=tracks.find(*source,normalizedName(source->name));
                if(track&&(track->channelFlags&1u)) {
                    // # The last key is the recovered posture. Keep the base clip's joint orientation and add only the directional recoil.
                    const auto rotationAt=[&](float time) {
                        auto key=sampleNativeSequenceKey(*track,time);
                        if(mirrored&&source->boneId!=6) {key.qz=-key.qz;key.qw=-key.qw;}
                        return poseLocalKey(identity(),key,1,true);
                    };
                    const auto rest=rotationAt(end);
                    const auto hit=rotationAt(seconds);
                    const auto delta=multiply(inverse(rest),hit);
                    posed=multiply(posed,blendNativeRotation(identity(),delta,weight));
                    changes[index]=multiply(posed,inverse(base));
                }
                for(size_t component=0;component<posed.size();++component)
                    result[index][component]=float(posed[component]);
            }
            visited[index]=2;
        };
        for(size_t i=0;i<bones.size();++i)compose(compose,i);
        if(skinGeometry&&!SkinSampledBoneFrames(model,result,points,error))return false;
        frames=std::move(result);
        return true;
    } catch(const std::exception& e) {error=e.what();return false;}
}

bool ApplyNativePedLook(const CModelFile& model,const CPedLookPose& look,
    std::vector<std::array<float,16>>& frames,std::vector<CModelPoint>& points,
    std::string& error,bool skinGeometry) {
    if(!look.state||(!look.looking&&(!look.state->initialized||look.state->restored)))return true;
    const float angles[]={look.modelForwardAngle,look.state->headYaw,look.state->headPitch,
        look.state->torsoYaw,look.state->torsoPitch};
    const auto finite=[](float value){return std::isfinite(value);};
    if(!std::all_of(std::begin(angles),std::end(angles),finite)||
        !std::all_of(look.modelWorld.begin(),look.modelWorld.end(),finite)||
        !std::all_of(look.actorPosition.begin(),look.actorPosition.end(),finite)||
        !std::all_of(look.targetPosition.begin(),look.targetPosition.end(),finite)||
        frames.size()!=model.armatureBones().size()||
        std::any_of(frames.begin(),frames.end(),[&](const auto& frame) {
            return !std::all_of(frame.begin(),frame.end(),finite);
        })) {
        error="Native looking requires a finite complete sampled skeleton and target.";return false;
    }
    const auto originalFrames=frames;
    const std::vector<CModelPoint> noGeometry;
    std::vector<CModelPoint> bones;
    CAnimFile unusedAnimation;
    return SampleModelAnimationImpl(model,unusedAnimation,0,true,
        skinGeometry?model.previewPoints():noGeometry,points,bones,error,
        nullptr,0,0,nullptr,0,0,&frames,false,false,false,nullptr,0,nullptr,nullptr,
        true,&originalFrames,&look);
}

bool SampleAnimationAssociations(const CModelFile& model,
    const std::vector<CAnimationPoseLayer>& associations,bool lockRootMotion,
    const std::vector<CModelPoint>& sourcePoints,std::vector<CModelPoint>& points,
    std::vector<CModelPoint>& bones,std::string& error,std::vector<std::array<float,16>>* frames) {
    if(frames)frames->clear();
    if(associations.empty()||associations.size()>11) {
        error="Native animation sampling requires between one and eleven associations.";return false;
    }
    for(const auto& association:associations)
        if(!association.animation||(!association.tracks&&!association.animation->hasDecodedMotion())||
            (association.tracks&&association.tracks->empty())||
            !std::isfinite(association.seconds)||!std::isfinite(association.weight)||
            association.weight<0||association.weight>1) {
            error="Native animation associations require decoded clips, finite times and weights between zero and one.";
            return false;
        }
    const auto& first=associations.front();
    return SampleModelAnimationImpl(model,*first.animation,first.seconds,lockRootMotion,
        sourcePoints,points,bones,error,nullptr,0,0,nullptr,0,0,frames,false,false,false,&associations);
}

bool SampleConvertedPedPose(const CModelFile& model,const CAnimFile& animation,
    const std::vector<CAnimTrack>& tracks,float seconds,std::vector<std::array<float,16>>& frames,
    CAnimationTransition* transition,std::vector<CModelPoint>& points,
    std::string& error,bool skinGeometry,const CAnimFile* secondary,
    float secondarySeconds,float secondaryWeight) {
    const std::vector<CModelPoint> noGeometry;
    std::vector<CModelPoint> bones;
    return SampleModelAnimationImpl(model,animation,seconds,true,
        skinGeometry?model.previewPoints():noGeometry,points,bones,error,secondary,secondarySeconds,secondaryWeight,nullptr,0,0,
        &frames,false,false,false,nullptr,0,nullptr,transition,false,nullptr,nullptr,nullptr,
        1,true,eNativeRootPose::Script,false,SIZE_MAX,nullptr,&tracks);
}

bool SampleNativeWeaponAssociations(const CModelFile& model,
    const std::vector<CAnimationPoseLayer>& associations,const CPedAimPose& aim,
    const std::vector<CModelPoint>& sourcePoints,std::vector<CModelPoint>& points,
    std::vector<CModelPoint>& bones,std::string& error,std::vector<std::array<float,16>>* frames,
    const std::vector<uint16_t>* nativeRootFlags) {
    if(frames)frames->clear();
    if(associations.empty()||associations.size()>11||!std::isfinite(aim.yaw)||!std::isfinite(aim.pitch)||
        !std::isfinite(aim.seconds)||aim.seconds<0||!std::isfinite(aim.modelForwardAngle)||
        !std::isfinite(aim.weight)||aim.weight<0||aim.weight>1||
        (nativeRootFlags&&nativeRootFlags->size()!=associations.size())) {
        error="Native weapon animation requires finite aim parameters and decoded associations.";return false;
    }
    for(const auto& association:associations)
        if(!association.animation||(!association.tracks&&!association.animation->hasDecodedMotion())||
            (association.tracks&&association.tracks->empty())||
            !std::isfinite(association.seconds)||!std::isfinite(association.weight)||
            association.weight<0||association.weight>1) {
            error="Native weapon animation has an invalid association.";return false;
        }
    const auto& first=associations.front();
    return SampleModelAnimationImpl(model,*first.animation,first.seconds,true,sourcePoints,
        points,bones,error,nullptr,0,0,nullptr,0,0,frames,false,false,false,&associations,0,&aim,
        nullptr,false,nullptr,nullptr,nativeRootFlags);
}

bool SampleModelAnimationPartial(const CModelFile& model,
    const CAnimFile& baseAnimation,float baseSeconds,
    const CAnimFile& partialAnimation,float partialSeconds,bool lockRootMotion,
    const std::vector<CModelPoint>& sourcePoints,std::vector<CModelPoint>& points,
    std::vector<CModelPoint>& bones,std::string& error,std::vector<std::array<float,16>>* frames) {
    if(!std::isfinite(partialSeconds)) {error="Partial animation time must be finite.";return false;}
    return SampleModelAnimationImpl(model,baseAnimation,baseSeconds,lockRootMotion,
        sourcePoints,points,bones,error,nullptr,0,0,&partialAnimation,partialSeconds,1,frames,false,false,true);
}

bool SampleModelAnimationBlended(const CModelFile& model,
    const CAnimFile& firstAnimation,float firstSeconds,
    const CAnimFile& secondAnimation,float secondSeconds,float secondWeight,
    bool lockRootMotion,const std::vector<CModelPoint>& sourcePoints,
    std::vector<CModelPoint>& animatedPoints,std::vector<CModelPoint>& animatedBones,
    std::string& errorMessage) {
    if (!std::isfinite(secondWeight) || secondWeight < 0 || secondWeight > 1) {
        errorMessage="Animation blend weight must be between 0 and 1.";
        return false;
    }
    return SampleModelAnimationImpl(model,firstAnimation,firstSeconds,lockRootMotion,
        sourcePoints,animatedPoints,animatedBones,errorMessage,&secondAnimation,secondSeconds,secondWeight,nullptr,0,0);
}

bool SampleModelAnimationLayeredAim(const CModelFile& model,
    const CAnimFile& firstAnimation,float firstSeconds,
    const CAnimFile& secondAnimation,float secondSeconds,float secondWeight,
    const CAnimFile* upperAnimation,float upperSeconds,float upperWeight,
    bool lockRootMotion,const std::vector<CModelPoint>& sourcePoints,
    std::vector<CModelPoint>& animatedPoints,std::vector<CModelPoint>& animatedBones,
    std::string& errorMessage,std::vector<std::array<float,16>>* animatedFrames,
    CAnimationTransition* transition,bool preserveRootVertical,const CPedAimPose* aim) {
    if(!std::isfinite(secondWeight)||secondWeight<0||secondWeight>1||
       !std::isfinite(upperWeight)||upperWeight<0||upperWeight>1) {
        errorMessage="Animation layer weights must be between 0 and 1.";
        return false;
    }
    return SampleModelAnimationImpl(model,firstAnimation,firstSeconds,lockRootMotion,
        sourcePoints,animatedPoints,animatedBones,errorMessage,&secondAnimation,secondSeconds,secondWeight,
        upperAnimation,upperSeconds,upperWeight,animatedFrames,false,false,false,nullptr,0,aim,
        transition,false,nullptr,nullptr,nullptr,preserveRootVertical);
}

bool SampleModelAnimationLayered(const CModelFile& model,
    const CAnimFile& firstAnimation,float firstSeconds,
    const CAnimFile& secondAnimation,float secondSeconds,float secondWeight,
    const CAnimFile* upperAnimation,float upperSeconds,float upperWeight,
    bool lockRootMotion,const std::vector<CModelPoint>& sourcePoints,
    std::vector<CModelPoint>& animatedPoints,std::vector<CModelPoint>& animatedBones,
    std::string& errorMessage,std::vector<std::array<float,16>>* animatedFrames,
    CAnimationTransition* transition,bool preserveRootVertical) {
    return SampleModelAnimationLayeredAim(model,firstAnimation,firstSeconds,secondAnimation,
        secondSeconds,secondWeight,upperAnimation,upperSeconds,upperWeight,lockRootMotion,sourcePoints,
        animatedPoints,animatedBones,errorMessage,animatedFrames,transition,preserveRootVertical,nullptr);
}

bool SampleRetargetedCrouchTransitionAim(const CModelFile& model,
    const CAnimFile& standing,const CAnimFile& crouch,float seconds,
    float weight,const std::vector<CModelPoint>& sourcePoints,
    std::vector<CModelPoint>& animatedPoints,std::string& error,
    std::vector<std::array<float,16>>* frames,const CAnimFile* upperAnimation,
    float upperSeconds,float upperWeight,const CPedAimPose* aim) {
    if(!std::isfinite(weight)||weight<0||weight>1) {
        error="Retargeted crouch blend is outside 0..1.";return false;
    }
    std::vector<CModelPoint> bones;
    return SampleModelAnimationImpl(model,standing,0,true,sourcePoints,
        animatedPoints,bones,error,&crouch,seconds,weight,upperAnimation,upperSeconds,upperWeight,frames,
        false,false,false,nullptr,0,aim,nullptr,false,nullptr,nullptr,nullptr,2u);
}

bool SampleRetargetedCrouchTransition(const CModelFile& model,
    const CAnimFile& standing,const CAnimFile& crouch,float seconds,
    float weight,const std::vector<CModelPoint>& sourcePoints,
    std::vector<CModelPoint>& animatedPoints,std::string& error,
    std::vector<std::array<float,16>>* frames) {
    return SampleRetargetedCrouchTransitionAim(model,standing,crouch,seconds,weight,
        sourcePoints,animatedPoints,error,frames,nullptr,0,0,nullptr);
}

bool GroundRetargetedLegs(const CModelFile& model,
    std::vector<CModelPoint>& points,
    std::vector<std::array<float,16>>* frames,std::string& error,bool allowKneeContact) {
    const auto& bind=model.previewPoints();
    const auto& skin=model.previewSkinWeights();
    if(points.size()!=bind.size()||skin.size()!=bind.size()) {
        error="Retargeted leg support requires the complete skinned model.";return false;
    }
    std::vector<uint32_t> supportBones;
    for(const auto& bone:model.armatureBones()) {
        const auto name=normalizedName(bone.name);
        const bool leg=allowKneeContact&&(bone.boneId==41u||bone.boneId==42u||
            bone.boneId==51u||bone.boneId==52u||name.find("thigh")!=std::string::npos||
            name.find("calf")!=std::string::npos);
        if(!leg&&bone.boneId!=43u&&bone.boneId!=53u&&bone.boneId!=54u&&bone.boneId!=55u&&
            bone.boneId!=2000u&&bone.boneId!=2001u&&name.find("foot")==std::string::npos&&
            name.find("toe")==std::string::npos)continue;
        const uint32_t palette=model.skinWeightsUseBoneIndices()?bone.index:bone.nodeId;
        if(palette!=UINT32_MAX)supportBones.push_back(palette);
    }
    double bindSupport=std::numeric_limits<double>::infinity();
    double poseSupport=std::numeric_limits<double>::infinity();
    for(size_t vertex=0;vertex<skin.size();++vertex) {
        const auto& weights=skin[vertex];
        if(!weights.valid)continue;
        double total=0,supportWeight=0;
        for(unsigned index=0;index<std::min(CModelSkinWeights::MaxInfluences,weights.influenceCount);++index) {
            const auto& influence=weights.influences[index];
            if(influence.weight<=0)continue;
            total+=influence.weight;
            if(std::find(supportBones.begin(),supportBones.end(),influence.boneIndex)!=supportBones.end())
                supportWeight+=influence.weight;
        }
        if(total<=0||supportWeight*2<total)continue;
        bindSupport=std::min(bindSupport,double(bind[vertex].z));
        poseSupport=std::min(poseSupport,double(points[vertex].z));
    }
    if(!std::isfinite(bindSupport)||!std::isfinite(poseSupport)) {
        error="Retargeted leg support could not resolve native support skin influences.";return false;
    }
    const float rootCorrection=float(bindSupport-poseSupport);
    for(auto& point:points)point.z+=rootCorrection;
    if(frames)for(auto& frame:*frames)frame[14]+=rootCorrection;
    return true;
}

bool SampleModelAnimationLayered(const CModelFile& model,
    const CAnimFile& firstAnimation, float firstSeconds,
    const CAnimFile& secondAnimation, float secondSeconds, float secondWeight,
    const CAnimFile* upperAnimation, float upperSeconds, float upperWeight,
    bool lockRootMotion, const std::vector<CModelPoint>& sourcePoints,
    std::vector<CModelPoint>& animatedPoints, std::vector<CModelPoint>& animatedBones,
    std::string& errorMessage) {
    return SampleModelAnimationLayered(model, firstAnimation, firstSeconds,
        secondAnimation, secondSeconds, secondWeight, upperAnimation, upperSeconds, upperWeight,
        lockRootMotion, sourcePoints, animatedPoints, animatedBones, errorMessage, nullptr);
}

bool SampleMirroredModelAnimation(const CModelFile& model,const CAnimFile& animation,
    float seconds,bool lockRootMotion,const std::vector<CModelPoint>& sourcePoints,
    std::vector<CModelPoint>& points,std::vector<CModelPoint>& bones,std::string& error,
    std::vector<std::array<float,16>>* frames,CAnimationTransition* transition) {
    return SampleModelAnimationImpl(model,animation,seconds,lockRootMotion,sourcePoints,points,bones,error,
        nullptr,0,0,nullptr,0,0,frames,true,false,false,nullptr,0,nullptr,transition);
}

static uint32_t NativeFrameNameHash(const std::string& name) {
    uint32_t hash = 0xFFFFFFFFu;
    for (unsigned char character : name) {
        if (character >= 'a' && character <= 'z') character -= 'a' - 'A';
        hash ^= character;
        for (unsigned bit = 0; bit < 8; ++bit)
            hash = (hash >> 1) ^ ((hash & 1u) ? 0xEDB88320u : 0u);
    }
    return hash;
}

static bool NativeCutsceneHasRigidGeometry(const CModelFile& model) {
    const auto& bytes = model.rawBytes();
    constexpr uint32_t clump = 0x20;
    if (bytes.size() < clump + 0x1C) return false;
    const uint32_t tag = nativeU32(bytes, clump);
    if (tag != 0x0000AA02u && tag != 0x00000002u) return false;
    const uint32_t head = clump + 8;
    const uint32_t link = nativeU32(bytes, head);
    if (link == head || link < 0x1C || uint64_t(link) + 8 > bytes.size()) return false;
    const uint32_t atomic = link - 0x1C;
    if (nativeU32(bytes, size_t(atomic) + 0x18) != clump) return false;
    const uint32_t geometry = nativeU32(bytes, size_t(atomic) + 0x14);
    if (!geometry || uint64_t(geometry) + 0x1C > bytes.size()) return false;
    // # The original clump skin predicate reads its first atomic's geometry+0x18. Missing decoded influences alone do not make a skinned asset rigid.
    return nativeU32(bytes, size_t(geometry) + 0x18) == 0;
}

static bool SampleNativeCutsceneFrames(const CModelFile& model,
    const CAnimFile& animation, float seconds,
    const std::vector<CModelPoint>& sourcePoints,
    std::vector<CModelPoint>& animatedPoints, std::vector<CModelPoint>& animatedBones,
    std::string& error, std::vector<CCutsceneFramePose>* framePoses, bool staticBindPose, bool replaceRigidClumpRoot) {
    if(framePoses)framePoses->clear();
    try {
        const auto& bytes = model.rawBytes();
        const auto& owners = model.previewNativeFrameOffsets();
        if (!std::isfinite(seconds) || owners.size() != sourcePoints.size() || owners.empty())
            throw std::runtime_error("The native cutscene model has no complete vertex frame bindings.");
        struct Frame {
            Matrix bind = identity();
            Matrix posed = identity();
            Matrix vertex = identity();
            CModelBone bone;
            uint8_t state = 0;
        };
        std::map<uint32_t, Frame> frames;
        const AnimationTracks tracks(&animation);
        const bool nativeRigidAnimation = !animation.isIfp() && !staticBindPose;
        std::map<uint32_t, const CAnimTrack*> nativeBindings;
        std::vector<uint32_t> nativeFrameOrder;
        bool hasPoseTrack = false;
        const auto readName = [&](uint32_t pointer) {
            std::string name;
            if (!pointer || pointer >= bytes.size()) return name;
            for (size_t offset = pointer; offset < bytes.size() && name.size() < 96; ++offset) {
                const uint8_t character = bytes[offset];
                if (!character) return name;
                if (character < 32 || character >= 127) return std::string{};
                name.push_back(char(character));
            }
            return std::string{};
        };
        const auto validateFrame = [&](uint32_t offset) {
            if (!offset || uint64_t(offset) + 0xAC > bytes.size())
                throw std::runtime_error("The native cutscene frame pointer is outside the model.");
            const uint32_t tag = nativeU32(bytes, offset);
            const bool node = tag == 0x0180AA00u || tag == 0x0003AA00u || tag == 0x0C000000u ||
                (tag & 0xFF0000FFu) == 0x01000000u || tag == 0x0380AA00u ||
                tag == 0x0003AA80u || tag == 0x0380AA80u ||
                (tag & 0xFF0000FFu) == 0x03000000u || tag == 0x0003AA01u ||
                tag == 0x0003AA02u || tag == 0x0380AA01u || tag == 0x0380AA02u;
            if (!node) throw std::runtime_error("The native cutscene frame has an invalid node tag.");
        };
        if (nativeRigidAnimation) {
            const uint32_t root = nativeU32(bytes, 0x24);
            validateFrame(root);
            std::map<uint32_t, uint32_t> framesByHash;
            std::function<void(uint32_t, uint32_t)> collect = [&](uint32_t offset, uint32_t parent) {
                validateFrame(offset);
                if (nativeFrameOrder.size() >= 512 ||
                    std::find(nativeFrameOrder.begin(), nativeFrameOrder.end(), offset) != nativeFrameOrder.end())
                    throw std::runtime_error("The native cutscene child hierarchy contains a cycle.");
                if (nativeU32(bytes, size_t(offset) + 4) != parent)
                    throw std::runtime_error("The native cutscene child and parent frame links disagree.");
                nativeFrameOrder.push_back(offset);
                if (parent) {
                    const uint32_t pointer = nativeU32(bytes, size_t(offset) + 0xA8);
                    if (pointer >= bytes.size())
                        throw std::runtime_error("The native cutscene frame name is outside the model.");
                    framesByHash[NativeFrameNameHash(readName(pointer))] = offset;
                }
                for (uint32_t child = nativeU32(bytes, size_t(offset) + 0x90); child;) {
                    collect(child, offset);
                    child = nativeU32(bytes, size_t(child) + 0x94);
                }
            };
            collect(root, 0);
            for (uint32_t owner : owners)
                if (std::find(nativeFrameOrder.begin(), nativeFrameOrder.end(), owner) == nativeFrameOrder.end())
                    throw std::runtime_error("The native cutscene vertex frame is outside its clump hierarchy.");
            for (const auto& track : animation.tracks()) {
                const uint32_t directIdFlag = animation.nativeSequenceIdFlag()
                    ? animation.nativeSequenceIdFlag() : 8u;
                if ((track.channelFlags & directIdFlag) || track.keys.empty()) continue;
                const auto target = framesByHash.find(track.tag);
                if (target != framesByHash.end()) nativeBindings[target->second] = &track;
            }
        }
        std::function<void(uint32_t)> compose = [&](uint32_t offset) {
            auto& frame = frames[offset];
            if (frame.state == 2) return;
            if (frame.state == 1)
                throw std::runtime_error("The native cutscene frame hierarchy contains a cycle.");
            validateFrame(offset);
            if (frames.size() > 512)
                throw std::runtime_error("The native cutscene frame hierarchy exceeds its supported size.");
            frame.state = 1;
            CModelBone bone;
            bone.boneId = nativeRigidAnimation ? 0xFFFFFFFFu : nativeU32(bytes, size_t(offset) + 0x9C);
            bone.name = readName(nativeU32(bytes, size_t(offset) + 0xA8));
            if (bone.name.empty() && !nativeRigidAnimation)
                bone.name = readName(nativeU32(bytes, size_t(offset) + 0xA4));
            frame.bone = bone;
            const auto nativeTrack = nativeBindings.find(offset);
            const auto* track = nativeRigidAnimation ?
                (nativeTrack == nativeBindings.end() ? nullptr : nativeTrack->second) :
                tracks.find(bone, normalizedName(bone.name));
            hasPoseTrack = hasPoseTrack || activePoseTrack(track, 1, false);
            const Matrix local = nativeMatrix(bytes, size_t(offset) + 0x10);
            const uint32_t parent = nativeU32(bytes, size_t(offset) + 4);
            Matrix posed = track ? poseLocal(local, *track, seconds, false) : local;
            if (replaceRigidClumpRoot && animation.isIfp() && parent && track &&
                (track->channelFlags & 2u)) {

                for (size_t axis = 0; axis < 3; ++axis)
                    posed[12 + axis] += local[12 + axis];
            }
            if (nativeRigidAnimation && parent) {
                posed = track ? poseLocalKey(identity(), sample(*track, seconds),
                    track->channelFlags & 3u, false) : identity();
                for (size_t axis = 0; axis < 3; ++axis) posed[12 + axis] += local[12 + axis];
            }
            if (parent) {
                compose(parent);
                frame.bind = multiply(frames.at(parent).bind, local);
                frame.posed = multiply(frames.at(parent).posed, posed);
            } else {
                frame.bind = local;
                frame.posed = replaceRigidClumpRoot && animation.isIfp() && !staticBindPose && !track ?
                    identity() : posed;
            }
            frame.vertex = model.previewPointsUseNativeFrames() ?
                multiply(frame.posed, inverse(frame.bind)) : frame.posed;
            frame.state = 2;
        };
        for (uint32_t offset : nativeFrameOrder) compose(offset);
        for (uint32_t owner : owners) compose(owner);
        if (!hasPoseTrack && !staticBindPose && !nativeRigidAnimation)
            throw std::runtime_error("The native cutscene animation has no authored tracks matching its frames.");
        animatedPoints = sourcePoints;
        for (size_t index = 0; index < animatedPoints.size(); ++index) {
            auto point = transform(frames.at(owners[index]).vertex, sourcePoints[index]);
            if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z))
                throw std::runtime_error("The native cutscene animation produced a non-finite vertex.");
            if (point.hasNormal) {
                const float length = std::hypot(point.nx, point.ny, point.nz);
                point.hasNormal = std::isfinite(length) && length > 0.000001f;
                if (point.hasNormal) { point.nx /= length; point.ny /= length; point.nz /= length; }
            }
            animatedPoints[index] = point;
        }
        animatedBones.clear();
        for (const auto& item : frames) {
            animatedBones.push_back({float(item.second.posed[12]),
                float(item.second.posed[13]), float(item.second.posed[14])});
            if(framePoses) {
                CCutsceneFramePose pose;
                pose.offset=item.first;pose.boneId=item.second.bone.boneId;pose.name=item.second.bone.name;
                for(size_t cell=0;cell<16;++cell)pose.matrix[cell]=float(item.second.posed[cell]);
                framePoses->push_back(std::move(pose));
            }
        }
        error.clear();
        return true;
    } catch (const std::exception& exception) {
        animatedPoints.clear();
        animatedBones.clear();
        if(framePoses)framePoses->clear();
        error = exception.what();
        return false;
    }
}

bool SampleCutsceneModelAnimation(const CModelFile& model,const CAnimFile& animation,
    float seconds,const std::vector<CModelPoint>& sourcePoints,
    std::vector<CModelPoint>& animatedPoints,std::vector<CModelPoint>& animatedBones,std::string& errorMessage,
    std::vector<CCutsceneFramePose>* frames,bool staticBindPose,bool replaceRigidClumpRoot) {
    if(frames)frames->clear();
    const auto& skin = model.previewSkinWeights();
    const bool skinned = std::any_of(skin.begin(), skin.end(), [](const auto& vertex) {
        return vertex.valid && vertex.influenceCount > 0;
    });
    const bool nativeRigidCutscene = !animation.isIfp() &&
        model.modelKind() == eModelKind::CutsceneModel &&
        NativeCutsceneHasRigidGeometry(model);
    if ((animation.isIfp() || staticBindPose || nativeRigidCutscene) && !skinned)
        return SampleNativeCutsceneFrames(model, animation, seconds, sourcePoints,
            animatedPoints, animatedBones, errorMessage,frames,staticBindPose,replaceRigidClumpRoot);
    std::vector<std::array<float,16>> matrices;
    if(!SampleModelAnimationImpl(model,animation,seconds,false,sourcePoints,
        animatedPoints,animatedBones,errorMessage,nullptr,0,0,nullptr,0,0,frames?&matrices:nullptr,false,true,
        false,nullptr,0,nullptr,nullptr,staticBindPose))return false;
    if(frames)for(size_t index=0;index<matrices.size();++index) {
        const auto& bone=model.armatureBones().at(index);
        CCutsceneFramePose pose;
        pose.offset=bone.offset;pose.boneId=bone.boneId;pose.name=bone.name;pose.matrix=matrices[index];
        frames->push_back(std::move(pose));
    }
    return true;
}

bool SampleModelAnimationRelativeRoot(const CModelFile& model,
    const CAnimFile& firstAnimation,float firstSeconds,
    const CAnimFile& secondAnimation,float secondSeconds,float secondWeight,
    const std::vector<CModelPoint>& sourcePoints,
    std::vector<CModelPoint>& animatedPoints,std::vector<CModelPoint>& animatedBones,
    std::vector<std::array<float,16>>& animatedFrames,std::string& errorMessage,bool retainFirstRootOffset,
    CAnimationTransition* transition,const CPedAimPose* aim) {
    if(!std::isfinite(secondWeight)||secondWeight<0||secondWeight>1) {
        errorMessage="Crouch association blend is outside 0..1.";return false;
    }
    return SampleModelAnimationImpl(model,firstAnimation,firstSeconds,false,sourcePoints,
        animatedPoints,animatedBones,errorMessage,&secondAnimation,secondSeconds,secondWeight,
        nullptr,0,0,&animatedFrames,false,false,false,nullptr,retainFirstRootOffset?2u:1u,aim,transition);
}

void NativeCrouchSteps(const std::vector<CAnimTrack>& stance,float stanceTime,
    const std::vector<CAnimTrack>& walk,float phase,float duration,
    std::vector<CAnimTrack>& steps) {
    const auto basis=identity();
    const float opposite=std::fmod(phase+.5f,1.0f)*duration;
    for(const auto& leg:walk) {
        const auto id=leg.boneId;
        if(!((id>=41u&&id<=43u)||(id>=51u&&id<=55u))||leg.keys.empty()||!(leg.channelFlags&1u))continue;
        const auto crouch=std::find_if(stance.begin(),stance.end(),[id](const auto& track) {
            return track.boneId==id&&!track.keys.empty()&&(track.channelFlags&1u);
        });
        if(crouch==stance.end())continue;
        const auto stride=poseLocalKey(basis,sample(leg,phase*duration),1,true);
        const auto other=poseLocalKey(basis,sample(leg,opposite),1,true);
        const auto neutral=blendNativeRotation(stride,other,.5f);
        const auto held=poseLocalKey(basis,sample(*crouch,stanceTime),1,true);
        const auto rotation=rotationQuaternion(multiply(stride,multiply(inverse(neutral),held)));
        CAnimKey key;
        key.qx=float(rotation[0]);key.qy=float(rotation[1]);
        key.qz=float(rotation[2]);key.qw=float(rotation[3]);
        auto& step=steps.emplace_back();
        step.boneId=id;step.hasNativeBoneTag=true;step.channelFlags=1;
        step.keys.push_back(key);
    }
}

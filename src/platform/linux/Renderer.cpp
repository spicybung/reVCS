// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "src/extras/DebugGraphics.h"
#include "PortableCameraView.h"
#include "src/vehicles/VehiclePaint.h"
#include "src/peds/DismembermentRender.h"
#include "src/peds/WalkPartnerPose.h"
#include "src/renderer/SceneInterior.h"
#include "src/peds/RagdollRender.h"
#include "src/weapons/DeathGround.h"
#ifdef __ANDROID__
#include "src/platform/android/AndroidGL.h"
#else
#define GL_GLEXT_PROTOTYPES
#include <GL/gl.h>
#include <GL/glext.h>
#endif

#include "Renderer.h"
#include "src/extras/DebugRender.h"
#include "src/renderer/DrawFlags.h"
#include "src/renderer/HUDFadeImgui.h"
#include "src/debug/DebugRoadProbes.h"
#include "src/core/BikeControls.h"
#include "src/core/RetailQuirks.h"
#include "src/renderer/ActorShadow.h"
#include "src/core/CheatVisuals.h"
#include "src/peds/HeadCheats.h"
#include "src/core/Surfaces.h"
#include "src/peds/PedShadow.h"
#include "src/renderer/ShadowProjection.h"
#include "src/renderer/ActorShadowState.h"
#include "src/renderer/ActorClip.h"
#include "src/renderer/ActorTextureNames.h"
#include "src/renderer/ActorNormalMap.h"
#include "src/renderer/UltraMaterial.h"
#include "src/renderer/UltraProbe.h"
#include "src/renderer/UltraCloudShadow.h"
#include "src/renderer/SurfaceNormalGL.h"
#include "src/renderer/NativeMarkerRender.h"
#include "src/core/WorldFrame.h"
#include "src/renderer/WorldAlphaGL.h"
#include "src/renderer/WorldSubmission.h"
#include "src/renderer/AeroNeon.h"
#include "src/renderer/SceneMaterials.h"
#include "src/renderer/FrameBlur.h"
#include "src/renderer/RenderGeometryAOAsync.h"
#include "src/renderer/RenderGeometryAOSelection.h"
#include "src/renderer/GeometryAOBudget.h"
#include "src/renderer/AeroActorShadowGL.h"
#include "src/renderer/AeroActorLight.h"
#include "src/renderer/AeroCascades.h"
#include "src/renderer/AeroClusterBufferGL.h"
#include "src/renderer/UltraTemporalGL.h"
#include "src/renderer/AeroShadowBudget.h"
#include "src/renderer/AeroSunRaysGL.h"
#include "src/renderer/AeroSceneColorGL.h"
#include "src/renderer/UnderwaterGL.h"
#ifdef __ANDROID__
#include "src/renderer/AeroDepthCaptureGLES.h"
#endif
#include <SDL.h>
#include <cstring>
#include <cstdio>
#include <filesystem>
#ifdef __ANDROID__
#else
#include "src/renderer/PS2PostfxGL.h"
#include "src/renderer/PS2EnvironmentGL.h"
#include "src/renderer/AeroSsaoGL.h"
#include "src/renderer/AeroClusteredGL.h"
#include "src/renderer/FxaaGL.h"
#include "src/renderer/TextureQualityGL.h"
#endif
#include "src/renderer/BoxLines.h"
#include "GameSession.h"
#include "src/control/ServiceCrew.h"
#include "ScriptShadowProjection.h"
#include "src/core/Sky.h"
#include "src/debug/LiveRenderInspector.h"
#include "src/frontend/TimeMenu.h"
#include "src/renderer/C2dLights.h"
#include "src/renderer/BlimpGL.h"
#include "src/renderer/ImprovedLighting.h"
#include "src/renderer/WeaponFinishGL.h"
#include "src/renderer/AeroSceneLights.h"
#include "src/renderer/AeroTrafficLights.h"
#include "src/control/ScriptCoronaFrame.h"
#include "src/renderer/DotMatrixRender.h"
#include "src/control/Empire.h"
#include "src/renderer/WorldSelection.h"
#include "src/core/Water.h"
#include "src/renderer/Underwater.h"
#include "src/renderer/AeroClusteredLights.h"
#include "src/renderer/AeroNightLight.h"
#include "src/renderer/WaterReaction.h"
#include "src/renderer/WaterSpectrum.h"
#include "src/renderer/WaterReflection.h"
#include "src/shaders/AeroPortable.h"
#ifndef __ANDROID__
#include "src/shaders/AeroTessellation.h"
#endif
#include "src/renderer/FlowDeformation.h"
#include "src/renderer/AeroMaterial.h"
#include "src/renderer/FlameFractal.h"
#include "src/shaders/Shaders.h"
#include "ShaderSources.h"
#include "src/renderer/ParticleRender.h"
#include "src/renderer/NativeParticleRender.h"
#include "src/renderer/ParticleTextures.h"
#include "src/renderer/SoftParticlesGL.h"
#include "src/renderer/ParticleWind.h"
#include "src/renderer/TransparentRender.h"
#include "src/renderer/SurfacesRender.h"
#include "src/renderer/BoatWaterStencil.h"
#include "src/renderer/LandingPrintsRender.h"
#include "src/renderer/BulletTraceRender.h"
#include "src/renderer/AeroTraceVolume.h"
#include "src/renderer/AeroEmissionRender.h"
#include "src/weapons/MuzzleFlash.h"
#include "src/renderer/RoadSkidRender.h"
#include "src/renderer/RubbishRender.h"
#include "src/renderer/PickupRender.h"
#include "src/renderer/effects/PickupLight.h"
#include "src/weapons/WaterCannonMath.h"
#include "src/core/WorldDetail.h"
#include "src/renderer/PlacementRange.h"
#include "src/modelinfo/RetailModelTextures.h"
#include "src/streaming/WorldTexture.h"
#include "src/vehicles/VehicleOccupants.h"
#include "src/vehicles/VehicleWheels.h"
#include "src/renderer/AeroSurfaceSources.h"
#include "src/renderer/VehicleLightsRender.h"
#include "src/renderer/VehicleUnderglowRender.h"
#include "src/control/ScriptVehicleAnimation.h"
#include "src/animation/VehicleCarjackAnimation.h"
#include "src/peds/ScriptedLook.h"
#include "src/core/Attachment.h"
#include "src/core/CameraProjection.h"
#include "src/core/CameraFOV.h"
#include "src/frontend/RetailScreen.h"
#include "src/renderer/DrawHud.h"
#include "src/core/WorldNames.h"
#include "src/renderer/Radar.h"
#include "src/renderer/MissionMarkerPriority.h"
#include "src/renderer/MissionWorldMarkers.h"
#include "src/renderer/NativeMarkerMesh.h"
#include "src/control/IntroWorldStreaming.h"
#include "src/renderer/HUDGeometry.h"
#include "src/weapons/Weapon.h"
#include "src/weapons/WeaponAttachment.h"
#include "src/textures/NativeTexture.h"
#include "src/renderer/TextureUpload.h"
#include "src/renderer/PS2TextureUpload.h"
#include "src/renderer/PS2Lighting.h"
#include "src/renderer/PS2LocalLights.h"
#include "src/renderer/PS2Environment.h"
#include "src/renderer/PSPLighting.h"
#include "src/renderer/PSPLocalLights.h"
#include "src/vehicles/PSPVehicleLights.h"
#include "src/renderer/PSPTextureLOD.h"
#include "src/world/PSPModelLOD.h"
#include "src/world/PS2ModelLOD.h"
#include "src/renderer/TextureUploadKey.h"
#include "src/renderer/PSPEnvironment.h"
#include "src/modelinfo/ModelMaterials.h"
#include "src/core/DynamicPlacement.h"
#include "src/control/ScriptObject.h"
#include "src/modelinfo/NativeObjectAtomic.h"
#include "src/world/ObjectVisibility.h"
#include "src/peds/ServicePopulation.h"
#include "src/vehicles/VehicleEntry.h"
#include "src/vehicles/DriverPose.h"
#include "src/animation/VehicleEntryPose.h"
#include "src/vehicles/HelicopterExit.h"
#include "src/renderer/effects/PickupVisual.h"
#include "src/renderer/VehicleEnvironmentGL.h"
#include "src/renderer/VehicleEnvironmentScene.h"
#include "src/renderer/BoatReflection.h"
#include "src/renderer/VehicleEnvironmentUI.h"
#include "src/renderer/ImguiViewport.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <set>
#include <numeric>
#include <sstream>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace {
constexpr float Pi = 3.14159265358979323846f;

bool ShowMapModel(const CArchiveBrowser& area, const CWorldPlacement& placement, const CWorldMesh* mesh) {
    if (!DebugRender.enabled || (DebugRender.roads && DebugRender.objects &&
        DebugRender.buildings && DebugRender.bigBuildings)) return true;
    if (placement.passName == "ROADS") return DebugRender.roads;
    if (placement.nativePoolHeader == 0x2c || (mesh && mesh->nativeVegetation)) return DebugRender.objects;

    // # Some map files put the roads in the same list as buildings.
    std::string name = mesh ? area.resourceDisplayName(mesh->resourceIndex) : std::string{};
    for (char& c : name) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    const auto start = name.find_last_of("/\\");
    const auto model = std::string_view(name).substr(start == std::string::npos ? 0 : start + 1);
    if (model.find("road") != std::string_view::npos && model.find("roadsign") == std::string_view::npos)
        return DebugRender.roads;
    if (model.rfind("prop_", 0) == 0 || model.rfind("dyn_", 0) == 0) return DebugRender.objects;
    if (placement.passName == "LOD" || placement.passName == "SUPERLOD" ||
        placement.nativeMinDrawDistance > 0 || model.rfind("lod", 0) == 0 ||
        model.rfind("slod", 0) == 0 || model.rfind("superlod", 0) == 0)
        return DebugRender.bigBuildings;
    return DebugRender.buildings;
}

void ApplyDebugFaceSettings() {
    if (!DebugRender.enabled) return;
    if (DebugRender.cullingChanged) {
        if (DebugRender.backfaceCulling) {
            glEnable(GL_CULL_FACE);
            glCullFace(GL_BACK);
        } else glDisable(GL_CULL_FACE);
    }
    if (DebugRender.alphaChanged && !DebugRender.alphaTest) glDisable(GL_ALPHA_TEST);
}

void ApplyDebugBrightness() {
    if (!DebugRender.enabled || !DebugRender.brightnessChanged || DebugRender.brightness == 256) return;
    const float level = std::clamp(DebugRender.brightness, 0, 700) / 256.f;
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_LIGHTING);
    glDisable(GL_FOG);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    const int passes = level > 2.f ? 2 : 1;
    const float scale = passes == 2 ? std::sqrt(level) : level;
    const float shade = scale > 1.f ? scale - 1.f : scale;
    glBlendFunc(GL_DST_COLOR, scale > 1.f ? GL_ONE : GL_ZERO);
    glColor4f(shade, shade, shade, 1.f);
    for (int pass = 0; pass < passes; ++pass) {
        glBegin(GL_TRIANGLE_STRIP);
        glVertex2f(-1.f, -1.f);
        glVertex2f(1.f, -1.f);
        glVertex2f(-1.f, 1.f);
        glVertex2f(1.f, 1.f);
        glEnd();
    }
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glPopAttrib();
}

int gPortableShaderProfile=-1;
unsigned gPortablePspBrightness=288;
int gPortableEmissionPointCount=0;
std::array<float,24> gPortableEmissionPointPosition{},gPortableEmissionPointColor{},gPortableEmissionPointDirection{};
std::array<float,8> gPortableEmissionPointCutoff{},gPortableEmissionPointEyeRange{};
std::array<float,24> gPortableEmissionPointWorldPosition{};
std::array<float,8> gPortableEmissionPointRange{};
std::array<bool,8> gPortableEmissionPointMuzzle{};
CGraphicsQualitySettings gPortableGraphicsQuality;
#ifndef __ANDROID__
CTextureQualityGl gPortableTextureQuality;
#endif
bool gPortableSkyIsVcs=false;
std::array<float,3> gPortablePspEnvironmentS{1,0,0};
std::array<float,3> gPortablePspEnvironmentT{0,0,-1};
std::array<float,3> gPortablePs2EnvironmentS{1,0,0};
std::array<float,3> gPortablePs2EnvironmentT{0,-1,0};
GLuint gPortableShadowTexture=0;
CAeroCascades gPortableCascades;
bool gPortableShadowReady=false;
CAeroCelestial gPortableFrameCelestial;
CAeroNightLight gPortableNightLight;
bool gPortableActorInterior=false;
int gPortableShadowSize=0;
std::array<float,16> gPortableEyeToShadow={
 1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1
};

CPortableCameraView prepareCameraView(CLinuxSession& session, CSky& sky,
    uint32_t& skyMilliseconds, int width, int height, eAspectRatio aspectRatio) {
    auto& env = session.environment;
    sky.setPspLighting(StoriesPspShaderProfile(gPortableShaderProfile));
    sky.setNativeArea(session.active()?unsigned(session.runtime.visibleArea):0u);
    sky.setTime(env.hour);
    sky.setWindDirection(session.windDirectionDegrees);
    if(session.active()) {
        sky.setWeatherProfile(WeatherProfile(session.vcs(),session.archive.isPsp()));
        sky.setNativeWeatherState(unsigned(std::max<int16_t>(0,env.weatherState.previous)),
            unsigned(std::max<int16_t>(0,env.weatherState.current)),env.weatherState.interpolation,env.weatherState.rain);
    }
    sky.setExtraColours(env.extraColor,env.extraColorFade);
    sky.update(env.gameMilliseconds>=skyMilliseconds?
        float(env.gameMilliseconds-skyMilliseconds)/1000:0.0f,
        session.active()?env.nativeScriptTimeStep:-1.0f,env.nativeFrameCounter);
    skyMilliseconds = env.gameMilliseconds;
    sky.setMoonSize(session.active()?session.runtime.moonSize:VcsMoon::defaultSize);
    if(session.active())session.runtime.moonAimDirection=sky.moonAimDirection();

    const float farClip = std::max(sky.liveOverrides().enabled?100.f:200.f,sky.state().worldFarClip);
    const auto view = VcsPortableCameraView(session,width,height,aspectRatio,farClip);
    if (view.fieldOfView > 0) {
        session.camera.aspectRatio = float(view.rectangle.aspect());
        env.sphereOnScreen = [view](const std::array<float,3>& point,float radius) {
            return view.sphereVisible(point,radius);
        };
        env.screenCoordinates = [view](const std::array<float,3>& point,std::array<float,2>& screen) {
            return view.screenPosition(point,screen);
        };
    }
    return view;
}

float nativeModelLodMultiplier(CLinuxSession& session,
    float nativeFieldOfView, float cameraHeight, bool cutscenePlaying) {
    const auto populate = [&](auto& state) {
        state.nativeFieldOfView = nativeFieldOfView;
        state.cameraHeight = cameraHeight;
        state.cutscenePlaying = cutscenePlaying;
        state.playerAttached = session.environment.playerAttachedVehicle >= 0 ||
            session.environment.activeVcsCharacterAttachment(0);
        const int vehicle = session.runtime.occupiedVehicle;
        if (vehicle >= 0 && size_t(vehicle) < session.runtime.vehicles.size())
            state.occupiedVehicleHandlingFlags = session.runtime.vehicles[size_t(vehicle)].nativeDefinition.handlingFlags;
    };
    if (session.archive.isPsp()) {
        CVcsPspModelLodState state;
        populate(state);
        if (session.camera.manualAimActive) state.cameraMode = session.camera.manualAimMode;
        return VcsPspModelLodMultiplier(state);
    }
    CVcsPs2ModelLodState state;
    populate(state);
    return VcsPs2ModelLodMultiplier(state);
}

void multiplyMatrices(const float* a,const float* b,float* out){
 for(int col=0;col<4;col++)for(int row=0;row<4;row++){
  float result=0;
  for(int k=0;k<4;k++)result+=a[k*4+row]*b[col*4+k];
  out[col*4+row]=result;
 }
}

bool inverseMatrix(const float* matrix,float* result){
 double rows[4][8]={};
 for(int row=0;row<4;row++)for(int col=0;col<4;col++){
  rows[row][col]=matrix[col*4+row];rows[row][col+4]=row==col?1.0:0.0;
 }
 for(int col=0;col<4;col++){
  int pivot=col;
  for(int row=col+1;row<4;row++)if(std::abs(rows[row][col])>std::abs(rows[pivot][col]))pivot=row;
  if(std::abs(rows[pivot][col])<1e-15)return false;
  for(int k=0;k<8;k++)std::swap(rows[col][k],rows[pivot][k]);
  const double divisor=rows[col][col];
  for(double& value:rows[col])value/=divisor;
  for(int row=0;row<4;row++)if(row!=col){
   const double f=rows[row][col];
   for(int k=0;k<8;k++)rows[row][k]-=f*rows[col][k];
  }
 }
 for(int row=0;row<4;row++)for(int col=0;col<4;col++)result[col*4+row]=float(rows[row][col+4]);
 return true;
}


std::unordered_map<const void*,std::pair<size_t,float>> gPortableEmissionCache;

float PortableEmission(const CDirectTextureResource* source) {
    if(!source||source->rgba.empty())return 0.0f;
    auto cached=gPortableEmissionCache.find(source->rgba.data());
    if(cached!=gPortableEmissionCache.end()&&cached->second.first==source->rgba.size())
        return cached->second.second;
    const float strength=AeroMaterialEmission(source->name,source->rgba);
    gPortableEmissionCache[source->rgba.data()]={source->rgba.size(),strength};
    return strength;
}


GLuint uploadTexture(int width, int height, const uint8_t* pixels, size_t bytes,
    const std::vector<RgbaMipLevel>& mipLevels = {}) {
    if (width <= 0 || height <= 0 || !pixels ||
        uint64_t(width) * uint64_t(height) * 4u != bytes) return 0;
    GLint maximum = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maximum);
    if (width > maximum || height > maximum) return 0;
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    GLint alignment = 4;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    UploadRgbaTexture(width, height, pixels, mipLevels);
    glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
    #ifndef __ANDROID__
    GLint uploadedWidth = 0, uploadedHeight = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &uploadedWidth);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &uploadedHeight);
    if (uploadedWidth != width || uploadedHeight != height) {
        glDeleteTextures(1, &texture);
        return 0;
    }
    #else
    if(glGetError()!=GL_NO_ERROR){glDeleteTextures(1,&texture);return 0;}
    #endif
    return texture;
}

template<class Image>
GLuint uploadTexture(const Image& image) {
    const GLuint texture=uploadTexture(image.width,image.height,image.rgba.data(),
        image.rgba.size(),image.mipLevels);
    if(texture)ApplyPspTextureAddressing(image);
    return texture;
}

template<class Image>
GLuint uploadSurfaceTexture(const Image& image) {
    if(gPortableShaderProfile!=2)
        return uploadTexture(image);
    if(image.width<=0||image.height<=0||image.rgba.size()!=size_t(image.width)*size_t(image.height)*4u)return 0;
    GLint maximum=0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maximum);
    if(image.width>maximum||image.height>maximum)return 0;
    GLuint texture=0;
    glGenTextures(1,&texture);
    if(!texture)return 0;
    glBindTexture(GL_TEXTURE_2D,texture);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
    GLint alignment=4;
    glGetIntegerv(GL_UNPACK_ALIGNMENT,&alignment);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    UploadStoriesTexture(image,true);
    glPixelStorei(GL_UNPACK_ALIGNMENT,alignment);
    return texture;
}

bool compileProgram(const char* vertex, const char* fragment, GLuint& program, std::string& error) {
    GLuint stages[2]{};
    const char* sources[] = {vertex, fragment};
    #ifdef __ANDROID__
    const std::string translated[]={AndroidShader(sources[0],true),AndroidShader(sources[1],false)};
    sources[0]=translated[0].c_str();sources[1]=translated[1].c_str();
    #endif
    const GLenum types[] = {GL_VERTEX_SHADER, GL_FRAGMENT_SHADER};
    for (size_t index = 0; index < 2; ++index) {
        stages[index] = glCreateShader(types[index]);
        if (!stages[index] || !sources[index]) {
            error = "Could not prepare the game graphics.";
            for (auto shader : stages) if (shader) glDeleteShader(shader);
            return false;
        }
        glShaderSource(stages[index], 1, &sources[index], nullptr);
        glCompileShader(stages[index]);
        GLint okay = GL_FALSE;
        glGetShaderiv(stages[index], GL_COMPILE_STATUS, &okay);
        if (okay != GL_TRUE) {
            char log[4096]{};
            glGetShaderInfoLog(stages[index], sizeof(log) - 1, nullptr, log);
            error = std::string("Could not prepare the game graphics: ") + log;
            for (auto shader : stages) if (shader) glDeleteShader(shader);
            return false;
        }
    }
    program = glCreateProgram();
    for (auto shader : stages) glAttachShader(program, shader);
    glLinkProgram(program);
    for (auto shader : stages) glDeleteShader(shader);
    GLint okay = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &okay);
    if (okay != GL_TRUE) {
        char log[4096]{};
        glGetProgramInfoLog(program, sizeof(log) - 1, nullptr, log);
        error = std::string("Could not connect the game graphics components: ") + log;
        glDeleteProgram(program);
        program = 0;
        return false;
    }
    return true;
}

#ifndef __ANDROID__
using PatchParameteri = void (APIENTRY *)(GLenum, GLint);

bool compilePortableTessellation(GLuint& program, PatchParameteri& patchParameter) {
    const char* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    int major = 0;
    int minor = 0;
    if (!version || std::sscanf(version, "%d.%d", &major, &minor) != 2 || major < 4)
        return false;
    patchParameter = reinterpret_cast<PatchParameteri>(SDL_GL_GetProcAddress("glPatchParameteri"));
    if (!patchParameter) return false;

    std::string evaluation = VcsAeroTessellation::evaluation;
    const auto replaceOnce = [](std::string& source, const char* from, const char* to) {
        const auto offset = source.find(from);
        if (offset == std::string::npos) return false;
        source.replace(offset, std::strlen(from), to);
        return true;
    };
    if (!replaceOnce(evaluation, "out vec4 vColor, vShadow, vTangent, vActorShadow;",
        "uniform mat4 uEyeToShadow, uActorShadowMatrix;\nout vec4 vColor, vShadow, vTangent, vActorShadow;") ||
        !replaceOnce(evaluation, "vShadow = gl_TextureMatrix[2]*eye;", "vShadow = uEyeToShadow*eye;") ||
        !replaceOnce(evaluation, "vActorShadow = gl_TextureMatrix[4]*(gl_ModelViewMatrixInverse*eye);",
            "vActorShadow = uActorShadowMatrix*(gl_ModelViewMatrixInverse*eye);") ||
        !replaceOnce(evaluation, "uniform sampler2D uNormalMap;",
            "") ||
        !replaceOnce(evaluation, "textureLod(uNormalMap, displacementUv, 0.0).a",
            "dot(textureLod(tex0, displacementUv, 0.0).rgb, vec3(.2126,.7152,.0722))")) return false;
    std::string fragment = PortableAeroFragment;
    if (!replaceOnce(fragment, "#version 120", "#version 400 compatibility")) return false;
    for (size_t offset = 0; (offset = fragment.find("varying ", offset)) != std::string::npos; offset += 3)
        fragment.replace(offset, 8, "in ");
    const char* sources[] = {VcsAeroTessellation::vertex, VcsAeroTessellation::control,
        evaluation.c_str(), fragment.c_str()};
    const GLenum types[] = {GL_VERTEX_SHADER, GL_TESS_CONTROL_SHADER, GL_TESS_EVALUATION_SHADER, GL_FRAGMENT_SHADER};
    GLuint stages[4]{};
    bool valid = true;
    for (size_t index = 0; index < 4 && valid; ++index) {
        stages[index] = glCreateShader(types[index]);
        if (!stages[index]) { valid = false; break; }
        glShaderSource(stages[index], 1, &sources[index], nullptr);
        glCompileShader(stages[index]);
        GLint compiled = GL_FALSE;
        glGetShaderiv(stages[index], GL_COMPILE_STATUS, &compiled);
        valid = compiled == GL_TRUE;
    }
    if (valid) {
        program = glCreateProgram();
        if (!program) valid = false;
    }
    if (valid) {
        for (GLuint stage : stages) glAttachShader(program, stage);
        glLinkProgram(program);
        GLint linked = GL_FALSE;
        glGetProgramiv(program, GL_LINK_STATUS, &linked);
        valid = linked == GL_TRUE;
    }
    for (GLuint stage : stages) if (stage) glDeleteShader(stage);
    if (!valid && program) { glDeleteProgram(program); program = 0; }
    return valid;
}
#endif

void capturePortableUltraProbeFace(CVehicleEnvironmentState& state,unsigned face) {
    if(face>=6||state.faceSize<1||state.faceSize>256)return;
    std::vector<uint8_t> rgba;
    const auto bindBuffer=glBindBuffer;
    GLint alignment=0,rowLength=0,skipRows=0,skipPixels=0,buffer=0;
    glGetIntegerv(GL_PACK_ALIGNMENT,&alignment);glGetIntegerv(0x0D02,&rowLength);
    glGetIntegerv(0x0D03,&skipRows);glGetIntegerv(0x0D04,&skipPixels);
    if(bindBuffer){glGetIntegerv(0x88ED,&buffer);bindBuffer(0x88EB,0);}
    glPixelStorei(GL_PACK_ALIGNMENT,1);glPixelStorei(0x0D02,0);
    glPixelStorei(0x0D03,0);glPixelStorei(0x0D04,0);
    rgba.resize(size_t(state.faceSize)*size_t(state.faceSize)*4);
    glReadPixels(int(face%3)*state.faceSize,int(face/3)*state.faceSize,
        state.faceSize,state.faceSize,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
    glPixelStorei(GL_PACK_ALIGNMENT,alignment);glPixelStorei(0x0D02,rowLength);
    glPixelStorei(0x0D03,skipRows);glPixelStorei(0x0D04,skipPixels);
    if(bindBuffer)bindBuffer(0x88EB,GLuint(buffer));
    ProjectUltraProbeFace(state,face,rgba.data(),rgba.size(),unsigned(state.faceSize));
}

GLuint gUltraCloudTexture=0;
uint64_t gUltraCloudUploaded=0;
void updateUltraCloudShadow() {
    auto& clouds=VcsUltraCloudShadow;
    clouds.update(UltraFrame);
    if(!clouds.enabled||!clouds.initialized||gUltraCloudUploaded==clouds.generation)return;
    const auto uploadBindBuffer=glBindBuffer;
    GLint unpackBuffer=0;
    if(uploadBindBuffer){glGetIntegerv(0x88EF,&unpackBuffer);uploadBindBuffer(0x88EC,0);}
    GLint active=GL_TEXTURE0,binding=0;glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
    glActiveTexture(GL_TEXTURE0+13);glGetIntegerv(GL_TEXTURE_BINDING_2D,&binding);
    const bool create=!gUltraCloudTexture;
    if(create)glGenTextures(1,&gUltraCloudTexture);
    glBindTexture(GL_TEXTURE_2D,gUltraCloudTexture);
    GLint alignment=0,rowLength=0,skipRows=0,skipPixels=0;
    glGetIntegerv(GL_UNPACK_ALIGNMENT,&alignment);glGetIntegerv(GL_UNPACK_ROW_LENGTH,&rowLength);
    glGetIntegerv(GL_UNPACK_SKIP_ROWS,&skipRows);glGetIntegerv(GL_UNPACK_SKIP_PIXELS,&skipPixels);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS,0);glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
    if(create) {
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,CUltraCloudShadowState::Resolution,
            CUltraCloudShadowState::Resolution,0,GL_RGBA,GL_UNSIGNED_BYTE,clouds.rgba.data());
    } else glTexSubImage2D(GL_TEXTURE_2D,0,0,0,CUltraCloudShadowState::Resolution,
        CUltraCloudShadowState::Resolution,GL_RGBA,GL_UNSIGNED_BYTE,clouds.rgba.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT,alignment);glPixelStorei(GL_UNPACK_ROW_LENGTH,rowLength);
    glPixelStorei(GL_UNPACK_SKIP_ROWS,skipRows);glPixelStorei(GL_UNPACK_SKIP_PIXELS,skipPixels);
    glBindTexture(GL_TEXTURE_2D,GLuint(binding));glActiveTexture(GLenum(active));
    if(uploadBindBuffer)uploadBindBuffer(0x88EC,GLuint(unpackBuffer));
    gUltraCloudUploaded=clouds.generation;
}

GLuint gUltraDiffuseTexture=0;
uint64_t gUltraDiffuseUploaded=0;
void uploadUltraDiffuseVolume() {
    updateUltraCloudShadow();
    if(!UltraProbeVolume.initialized||gUltraDiffuseUploaded==UltraProbeVolume.generation)return;
    const auto uploadBindBuffer=glBindBuffer;
    GLint unpackBuffer=0;
    if(uploadBindBuffer){glGetIntegerv(0x88EF,&unpackBuffer);uploadBindBuffer(0x88EC,0);}
    GLint active=GL_TEXTURE0,binding=0;glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
    glActiveTexture(GL_TEXTURE0+12);glGetIntegerv(GL_TEXTURE_BINDING_2D,&binding);
    const bool create=!gUltraDiffuseTexture;
    if(create)glGenTextures(1,&gUltraDiffuseTexture);
    glBindTexture(GL_TEXTURE_2D,gUltraDiffuseTexture);
    GLint unpackAlignment=0,unpackRowLength=0,unpackRows=0,unpackPixels=0;
    glGetIntegerv(GL_UNPACK_ALIGNMENT,&unpackAlignment);glGetIntegerv(GL_UNPACK_ROW_LENGTH,&unpackRowLength);
    glGetIntegerv(GL_UNPACK_SKIP_ROWS,&unpackRows);glGetIntegerv(GL_UNPACK_SKIP_PIXELS,&unpackPixels);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS,0);glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
    if(create) {
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D,0,0x8814,CUltraProbeVolume::TextureWidth,
            CUltraProbeVolume::TextureHeight,0,GL_RGBA,GL_FLOAT,UltraProbeVolume.texels.data());
    } else glTexSubImage2D(GL_TEXTURE_2D,0,0,0,CUltraProbeVolume::TextureWidth,
        CUltraProbeVolume::TextureHeight,GL_RGBA,GL_FLOAT,UltraProbeVolume.texels.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT,unpackAlignment);glPixelStorei(GL_UNPACK_ROW_LENGTH,unpackRowLength);
    glPixelStorei(GL_UNPACK_SKIP_ROWS,unpackRows);glPixelStorei(GL_UNPACK_SKIP_PIXELS,unpackPixels);
    glBindTexture(GL_TEXTURE_2D,GLuint(binding));glActiveTexture(GLenum(active));
    if(uploadBindBuffer)uploadBindBuffer(0x88EC,GLuint(unpackBuffer));
    gUltraDiffuseUploaded=UltraProbeVolume.generation;
}

const CVehicleEnvironmentState* gPortableUltraProbe=nullptr;
void bindPortableUltraMaterialFrame(GLuint program,bool high) {
    glUniform1i(glGetUniformLocation(program,"uUltraMaterialClass"),0);
    glUniform1i(glGetUniformLocation(program,"uUltraProbeAvailable"),0);
    glUniform4f(glGetUniformLocation(program,"uUltraGiParameters"),0,0,0,0);
    glUniform4f(glGetUniformLocation(program,"uUltraCloudOrigin"),0,0,0,0);
    if(!high)return;
    glUniform3f(glGetUniformLocation(program,"uUltraHullLight"),0,0,0);
    const auto weather=UltraWeather.shaderParameters(float(double(SDL_GetTicks64())*.001));
    glUniform4fv(glGetUniformLocation(program,"uUltraWeather"),1,weather.data());
    if(gUltraCloudTexture&&VcsUltraCloudShadow.enabled) {
        GLint previous=GL_TEXTURE0;glGetIntegerv(GL_ACTIVE_TEXTURE,&previous);
        glActiveTexture(GL_TEXTURE0+13);glBindTexture(GL_TEXTURE_2D,gUltraCloudTexture);glActiveTexture(GLenum(previous));
        glUniform1i(glGetUniformLocation(program,"uUltraCloudShadowTexture"),13);
        glUniform4fv(glGetUniformLocation(program,"uUltraCloudOrigin"),1,VcsUltraCloudShadow.origin.data());
        glUniform4fv(glGetUniformLocation(program,"uUltraCloudProjection"),1,VcsUltraCloudShadow.projection.data());
    }
    if(gUltraDiffuseTexture&&UltraProbeVolume.initialized) {
        GLint previous=GL_TEXTURE0;glGetIntegerv(GL_ACTIVE_TEXTURE,&previous);
        glActiveTexture(GL_TEXTURE0+12);glBindTexture(GL_TEXTURE_2D,gUltraDiffuseTexture);glActiveTexture(GLenum(previous));
        glUniform1i(glGetUniformLocation(program,"uUltraGiTexture"),12);
        const auto origin=UltraProbeVolume.shaderOrigin(),parameters=UltraProbeVolume.shaderParameters();
        glUniform4fv(glGetUniformLocation(program,"uUltraGiOrigin"),1,origin.data());
        glUniform4fv(glGetUniformLocation(program,"uUltraGiParameters"),1,parameters.data());
    }
    if(!gPortableUltraProbe)return;
    const auto& probe=*gPortableUltraProbe;
    float inverse[16]{};
    if(inverseMatrix(probe.cameraView.data(),inverse))glUniformMatrix4fv(glGetUniformLocation(program,"uUltraEyeToWorld"),1,GL_FALSE,inverse);
    if(!probe.ready||probe.irradianceFaces!=63||!probe.texture)return;
    GLint previous=GL_TEXTURE0;glGetIntegerv(GL_ACTIVE_TEXTURE,&previous);
    glActiveTexture(GL_TEXTURE0+8);glBindTexture(GL_TEXTURE_2D,probe.texture);glActiveTexture(GLenum(previous));
    glUniform1i(glGetUniformLocation(program,"uUltraProbeTexture"),8);
    glUniform1i(glGetUniformLocation(program,"uUltraProbeAvailable"),1);
    glUniform3fv(glGetUniformLocation(program,"uUltraProbeOrigin"),1,probe.position.data());
    glUniform3fv(glGetUniformLocation(program,"uUltraProbeMin"),1,probe.probeMinimum.data());
    glUniform3fv(glGetUniformLocation(program,"uUltraProbeMax"),1,probe.probeMaximum.data());
    glUniform3fv(glGetUniformLocation(program,"uUltraProbeIrradiance[0]"),4,probe.diffuseIrradiance[0].data());
}

void setProgram(GLuint program, const CSkyState& sky, bool vehicle = false, const std::array<float,3>* eyeLight = nullptr,
    const std::array<float,3>* eyeUp = nullptr,float rain = 0,
    eShaderKind materialKind = eShaderKind::Generic, bool worldMaterial = false) {
    glUseProgram(program);
    glUniform1i(glGetUniformLocation(program, "tex0"), 0);
    glUniform1i(glGetUniformLocation(program, "uRenderMode"), 0);
    glUniform1i(glGetUniformLocation(program, "uPrelightMode"), 0);
    const auto fog=gPortableShaderProfile==3?
        PspFogColor({sky.zenith.r,sky.zenith.g,sky.zenith.b},
            {sky.horizon.r,sky.horizon.g,sky.horizon.b}):
        (gPortableShaderProfile==2)?
        Ps2FogColor({sky.zenith.r,sky.zenith.g,sky.zenith.b},
            {sky.horizon.r,sky.horizon.g,sky.horizon.b}):
        std::array<float,3>{sky.fog.r,sky.fog.g,sky.fog.b};
    glUniform3fv(glGetUniformLocation(program, "uFogColor"),1,fog.data());
    glUniform3f(glGetUniformLocation(program,"uConsoleAmbient"),sky.ambient.r,sky.ambient.g,sky.ambient.b);
    const auto pspLighting=PspLightingColors(
        {sky.ambientBlur.r,sky.ambientBlur.g,sky.ambientBlur.b},
        {sky.objectAmbientBlur.r,sky.objectAmbientBlur.g,sky.objectAmbientBlur.b},gPortablePspBrightness);
    const auto consoleEmissive=gPortableShaderProfile==3?pspLighting.worldEmissive:
        std::array<float,3>{sky.objectAmbient.r,sky.objectAmbient.g,sky.objectAmbient.b};
    glUniform3fv(glGetUniformLocation(program,"uConsoleEmissive"),1,consoleEmissive.data());
    glUniform1f(glGetUniformLocation(program,"uPs2ColorScale"),1.0f);
    if(gPortableShaderProfile==3) {
        GLint viewport[4];
        glGetIntegerv(GL_VIEWPORT,viewport);
        const auto rasterScale=PspTextureRasterScale(viewport[2],viewport[3]);
        glUniform2f(glGetUniformLocation(program,"uPspRasterScale"),rasterScale[0],rasterScale[1]);
    }
    glUniform1f(glGetUniformLocation(program,"uPspTextureScale"),2.0f);
    glUniform1f(glGetUniformLocation(program,"uPspTextureLodBias"),0.0f);
    glUniform1i(glGetUniformLocation(program,"uPspTextureLodMode"),0);
    glUniform1f(glGetUniformLocation(program,"uPspTextureLodSlope"),1.0f);
    glUniform1f(glGetUniformLocation(program,"uPspDepthOffset"),0.0f);
    glUniform1i(glGetUniformLocation(program,"uPspPrelitModel"),0);
    glUniform2f(glGetUniformLocation(program,"uPspEnvironmentSize"),0,0);
    glUniform3fv(glGetUniformLocation(program,"uPspEnvironmentS"),1,gPortablePspEnvironmentS.data());
    glUniform3fv(glGetUniformLocation(program,"uPspEnvironmentT"),1,gPortablePspEnvironmentT.data());
    glUniform3f(glGetUniformLocation(program,"uPspExtraLightColor0"),0,0,0);
    glUniform3f(glGetUniformLocation(program,"uPspExtraLightColor1"),0,0,0);
    if(eyeLight)glUniform3f(glGetUniformLocation(program,"uLightEye"),(*eyeLight)[0],(*eyeLight)[1],(*eyeLight)[2]);
    const auto objectAmbient=gPortableShaderProfile==3?pspLighting.objectAmbient:
        std::array<float,3>{sky.objectAmbient.r,sky.objectAmbient.g,sky.objectAmbient.b};
    const bool aero = gPortableShaderProfile == AeroShaderProfile;
    const bool moon = aero && gPortableNightLight.active;
    glUniform3fv(glGetUniformLocation(program,"uAmbientColor"),1,moon?gPortableNightLight.ambient.data():objectAmbient.data());
    glUniform1i(glGetUniformLocation(program,"uAeroMoonShadow"),moon?1:0);
    glUniform1f(glGetUniformLocation(program,"uAeroMoonShadowStrength"),moon?gPortableNightLight.shadowStrength:0.0f);
    const auto& aeroCelestial=gPortableFrameCelestial;
    if((gPortableShaderProfile==AeroShaderProfile)) {
        if(moon)
            glUniform3fv(glGetUniformLocation(program,"uDirectionalColor"),1,gPortableNightLight.direct.data());
        else
            glUniform3f(glGetUniformLocation(program,"uDirectionalColor"),
                sky.directional.r*aeroCelestial.sun,sky.directional.g*aeroCelestial.sun,
                sky.directional.b*aeroCelestial.sun);
    } else glUniform3f(glGetUniformLocation(program, "uDirectionalColor"),
        sky.directional.r, sky.directional.g, sky.directional.b);
    if(gPortableShaderProfile==2) {
        const auto selected=Ps2SelectLighting(
            {sky.ambient.r,sky.ambient.g,sky.ambient.b},
            {sky.ambientBlur.r,sky.ambientBlur.g,sky.ambientBlur.b},
            {sky.objectAmbient.r,sky.objectAmbient.g,sky.objectAmbient.b},
            {sky.objectAmbientBlur.r,sky.objectAmbientBlur.g,sky.objectAmbientBlur.b},
            {sky.directional.r,sky.directional.g,sky.directional.b});
        const auto lighting=Ps2LightingColors(ePs2LightingGame::ViceCityStories,
            {sky.ambient.r,sky.ambient.g,sky.ambient.b},selected.worldAmbient,
            selected.objectAmbient,selected.directional);
        glUniform4fv(glGetUniformLocation(program,"uPs2WorldMultiplier"),1,lighting.world.multiplier.data());
        glUniform4fv(glGetUniformLocation(program,"uPs2WorldAdditive"),1,lighting.world.additive.data());
        glUniform4fv(glGetUniformLocation(program,"uPs2ColorCeiling"),1,lighting.world.ceiling.data());
        glUniform3fv(glGetUniformLocation(program,"uPs2ActorAmbient"),1,lighting.actorAmbient.data());
        glUniform3fv(glGetUniformLocation(program,"uPs2DirectionalColor"),1,lighting.actorDirectional.data());
        for(const char* name:{"uPs2ExtraLightColor0","uPs2ExtraLightColor1","uPs2ExtraLightColor2"})
            glUniform3f(glGetUniformLocation(program,name),0,0,0);
        const auto fogParameters=Ps2FogParameters(sky.worldFogStart,sky.worldFarClip);
        glUniform3f(glGetUniformLocation(program,"uPs2Fog"),fogParameters.slope,
            fogParameters.intercept,fogParameters.enabled?1.0f:0.0f);
        glUniform3fv(glGetUniformLocation(program,"uPs2EnvironmentS"),1,gPortablePs2EnvironmentS.data());
        glUniform3fv(glGetUniformLocation(program,"uPs2EnvironmentT"),1,gPortablePs2EnvironmentT.data());
        glUniform1i(glGetUniformLocation(program,"uPs2TextureFunction"),0);
        glUniform1i(glGetUniformLocation(program,"uPs2TextureAlpha"),1);
        glUniform1i(glGetUniformLocation(program,"uPs2NativeTextureAlpha"),1);
        glUniform1i(glGetUniformLocation(program,"uPs2PrelitModel"),0);
        glUniform1f(glGetUniformLocation(program,"uPs2EnvironmentCoefficient"),0);
    }
    UltraClusterBuffer.bind(program,gPortableShaderProfile==AeroShaderProfile);
    glUniform1i(glGetUniformLocation(program, "uLightingModel"), 2);
    glUniform1i(glGetUniformLocation(program,"uActorShadowEnabled"),0);
    glUniform4f(glGetUniformLocation(program,"uActorLocalShadowLight"),0,0,0,0);
    glUniform1i(glGetUniformLocation(program,"uHasNormalMap"),0);
    glUniform1i(glGetUniformLocation(program,"uAeroObjectNormal"),0);
    glUniform1f(glGetUniformLocation(program,"uAeroObjectPom"),0);
    glUniform1i(glGetUniformLocation(program,"uNormalMap"),4);
    glUniform1i(glGetUniformLocation(program,"uAeroCharacterMaterial"),0);
    bindPortableUltraMaterialFrame(program,gPortableShaderProfile==AeroShaderProfile);
    glUniform1i(glGetUniformLocation(program,"uAeroHasMicroNormal"),0);
    glUniform1i(glGetUniformLocation(program,"uAeroMicroNormal"),5);
    glUniform1i(glGetUniformLocation(program,"uGeometryAoEnabled"),0);
    glUniform1i(glGetUniformLocation(program,"uUltraHigh"),gPortableShaderProfile==AeroShaderProfile?1:0);
    glUniform1i(glGetUniformLocation(program,"uAeroMaterialKind"),int(materialKind));
    glUniform1i(glGetUniformLocation(program,"uAeroWorld"),worldMaterial?1:0);
    glUniform1i(glGetUniformLocation(program, "uAeroGroundResponse"), aero ? 1 : 0);
    glUniform1i(glGetUniformLocation(program,"uAeroGroundTexture"),0);
    if(eyeUp)glUniform3fv(glGetUniformLocation(program,"uUpEye"),1,eyeUp->data());
    else glUniform3f(glGetUniformLocation(program,"uUpEye"),0,0,1);
    glUniform1f(glGetUniformLocation(program,"uAeroWet"),std::clamp(rain,0.0f,1.0f));
    glUniform1f(glGetUniformLocation(program, "uHeightScale"), aero ? .022f : 0.f);
    glUniform1f(glGetUniformLocation(program,"uNightStrength"),
        (gPortableShaderProfile==AeroShaderProfile)?aeroCelestial.night:0.0f);
    glUniform1f(glGetUniformLocation(program,"uEmissiveStrength"),0.0f);
    if((gPortableShaderProfile==AeroShaderProfile)){
        const int emissionCount=gPortableEmissionPointCount;
        glUniform1i(glGetUniformLocation(program,"uEmissionPointCount"),emissionCount);
        if(emissionCount) {
            glUniform3fv(glGetUniformLocation(program,"uEmissionPointPosition[0]"),emissionCount,
                gPortableEmissionPointPosition.data());
            glUniform3fv(glGetUniformLocation(program,"uEmissionPointColor[0]"),emissionCount,
                gPortableEmissionPointColor.data());
            glUniform1fv(glGetUniformLocation(program,"uEmissionPointRange[0]"),emissionCount,
                gPortableEmissionPointEyeRange.data());
            glUniform3fv(glGetUniformLocation(program,"uEmissionPointDirection[0]"),emissionCount,
                gPortableEmissionPointDirection.data());
            glUniform1fv(glGetUniformLocation(program,"uEmissionPointCutoff[0]"),emissionCount,
                gPortableEmissionPointCutoff.data());
        }
        glUniformMatrix4fv(glGetUniformLocation(program,"uEyeToShadow"),1,GL_FALSE,
            gPortableEyeToShadow.data());
        glUniform1i(glGetUniformLocation(program,"uShadowEnabled"),gPortableShadowReady?1:0);
        glUniform1f(glGetUniformLocation(program,"uShadowTexel"),
            1.0f/float(std::max(1,gPortableShadowSize)));
        glUniform1i(glGetUniformLocation(program,"uShadowMap"),2);
        glUniform1i(glGetUniformLocation(program,"uShadowCascadeCount"),gPortableCascades.valid?3:0);
        if(gPortableCascades.valid) {
            glUniformMatrix4fv(glGetUniformLocation(program,"uShadowCascadeMatrix[0]"),3,GL_FALSE,
                gPortableCascades.eyeToLight[0].data());
            glUniform3fv(glGetUniformLocation(program,"uShadowCascadeSplits"),1,gPortableCascades.splits.data());
        }
        if(gPortableShadowReady){
            glActiveTexture(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_2D,gPortableShadowTexture);
            glActiveTexture(GL_TEXTURE0);
        }
    }
    if(moon)glUniform3fv(glGetUniformLocation(program,"uSunDirection"),1,gPortableNightLight.direction.data());
    else glUniform3f(glGetUniformLocation(program,"uSunDirection"),sky.sunDirectionX,sky.sunDirectionY,sky.sunDirectionZ);
    glUniform1i(glGetUniformLocation(program, "tex1"), 1);
    glUniform1i(glGetUniformLocation(program,"uDualTextureMode"),0);
    glUniform1i(glGetUniformLocation(program,"uDualTextureUvSet"),0);
    glUniform1f(glGetUniformLocation(program,"uDualTextureStrength"),0.0f);
    glUniform3f(glGetUniformLocation(program,"uDualTextureScale"),1.0f,1.0f,0.0f);
    glUniform1f(glGetUniformLocation(program, "uNativeMaterialEffect"), 0);
    glUniform1i(glGetUniformLocation(program,"uPs2BudokaiReflection"),0);
    glUniform1i(glGetUniformLocation(program, "uNeoVehicle"), vehicle ? 1 : 0);
    if (gPortableShaderProfile == 4) {
        glUniform1i(glGetUniformLocation(program, "uReflectionFlags"), DebugGraphics.ReflectionFlags());
        glUniform1i(glGetUniformLocation(program, "uLightingMode"), vehicle ? DebugGraphics.vehicle : DebugGraphics.world);
        glUniform1f(glGetUniformLocation(program, "uRimStrength"), 0.f);
    }
    glUniform1i(glGetUniformLocation(program,"uSkyGfxGame"),gPortableSkyIsVcs?1:0);
    glUniform1f(glGetUniformLocation(program, "uReflection"), 0);
    glUniform4f(glGetUniformLocation(program, "u_lightMap"), 0, 0, 0, 1);
    if (eyeLight) glUniform3f(glGetUniformLocation(program, "uNeoLightDirection"), (*eyeLight)[0], (*eyeLight)[1], (*eyeLight)[2]);
    const GLint ctwSun=glGetUniformLocation(program,"sunEye");
    if(ctwSun>=0&&eyeLight&&eyeUp) {
        glUniform3f(ctwSun,-(*eyeLight)[0],-(*eyeLight)[1],-(*eyeLight)[2]);
        glUniform3fv(glGetUniformLocation(program,"upEye"),1,eyeUp->data());
        glUniform3f(glGetUniformLocation(program,"ambientColour"),sky.ambient.r,sky.ambient.g,sky.ambient.b);
        glUniform3f(glGetUniformLocation(program,"sunColour"),sky.directional.r,sky.directional.g,sky.directional.b);
        glUniform3f(glGetUniformLocation(program,"specularColour"),sky.directional.r,sky.directional.g,sky.directional.b);
        glUniform3f(glGetUniformLocation(program,"fogColour"),sky.fog.r,sky.fog.g,sky.fog.b);
        glUniform1i(glGetUniformLocation(program,"diffuseTexture"),0);
        glUniform1i(glGetUniformLocation(program,"nativeFog"),1);
        glUniform1f(glGetUniformLocation(program,"alphaCutoff"),.08f);
        glUniform1f(glGetUniformLocation(program,"fogStart"),sky.worldFogStart);
        glUniform1f(glGetUniformLocation(program,"fogEnd"),sky.worldFarClip);
        glUniform1f(glGetUniformLocation(program,"fogAmount"),1);
        glUniform1f(glGetUniformLocation(program,"wetness"),rain);
        glUniform1f(glGetUniformLocation(program,"specularStrength"),.35f);
        glUniform1f(glGetUniformLocation(program,"roughness"),.55f);
    }
    // # Actors and map geometry share the same world-space fog distance.
    glUniform1f(glGetUniformLocation(program, "uFogStart"), sky.worldFogStart);
    const auto pspFog=PspFogParameters(sky.worldFarClip,sky.worldFogStart);
    glUniform1f(glGetUniformLocation(program, "uFarClip"),
        gPortableShaderProfile==3?pspFog.farClip:sky.worldFarClip);
    glUniform1f(glGetUniformLocation(program,"uPspFogSlope"),pspFog.slope);
}

void drawBoundingBox(CVector low,CVector high) {
    glColor4f(1,.77f,.26f,1);
    glBegin(GL_LINES);
    VcsBoxLines(low,high,[](const auto& point){glVertex3f(point.x,point.y,point.z);});
    glEnd();
}

void setPspTextureSize(GLuint program, int width, int height, size_t mipCount) {
    glUniform2f(glGetUniformLocation(program,"uPspTextureSize"),float(width),float(height));
    glUniform1f(glGetUniformLocation(program,"uPspMaxMipLevel"),float(mipCount));
}

void bindTexture(GLuint program, GLuint texture, GLuint white = 0, const RgbaImage* image = nullptr) {
    glBindTexture(GL_TEXTURE_2D, texture ? texture : white);
#ifndef __ANDROID__
    if(texture)gPortableTextureQuality.applyBoundMaterial(gPortableGraphicsQuality,
        gPortableShaderProfile != PspShaderProfile, SDL_GL_GetCurrentContext());
#endif
    if (texture) glEnable(GL_TEXTURE_2D); else glDisable(GL_TEXTURE_2D);
    glUniform1i(glGetUniformLocation(program, "uUseTexture"), texture != 0);
    if (gPortableShaderProfile == 3) {
        int width = 0, height = 0, mipCount = 0;
        if (image) {
            width = image->width;
            height = image->height;
            mipCount = int(AuthoredMipCount(width,height,image->mipLevels));
        }
#ifndef __ANDROID__
        else if (texture) {
            glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&width);
            glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&height);
            glGetTexParameteriv(GL_TEXTURE_2D,TextureMaxLevel,&mipCount);
        }
#endif
        setPspTextureSize(program,width,height,mipCount);
    }
}

struct Vertex {
    float u, v, r, g, b, a, x, y, z;
    float nx = 0, ny = 0, nz = 1;
};

class Batch {
public:
    explicit Batch(GLenum primitive = GL_TRIANGLES) : primitive_(primitive) { vertices.reserve(12288); }
    ~Batch() { flush(); }
    void add(const Vertex& vertex) {
        vertices.push_back(vertex);
        if (vertices.size() % 3 == 0) {
            auto& a = vertices[vertices.size()-3]; auto& b = vertices[vertices.size()-2]; auto& c = vertices.back();
            const std::array<bool,3> missing{needsNormal(a),needsNormal(b),needsNormal(c)};
            if (missing[0] || missing[1] || missing[2]) {
                const float ax=b.x-a.x, ay=b.y-a.y, az=b.z-a.z, bx=c.x-a.x, by=c.y-a.y, bz=c.z-a.z;
                float nx=ay*bz-az*by, ny=az*bx-ax*bz, nz=ax*by-ay*bx;
                const float length=std::hypot(nx,ny,nz);
                if (length > 1e-12f) { nx/=length;ny/=length;nz/=length; } else { nx=0;ny=0;nz=1; }
                const std::array<Vertex*,3> points{&a,&b,&c};
                for (size_t index=0;index<points.size();++index) {
                    if (!missing[index]) continue;
                    points[index]->nx=nx;points[index]->ny=ny;points[index]->nz=nz;
                }
            }
        }
        if (vertices.size() == 12288) flush();
    }
    void flush() {
        if (vertices.empty()) return;
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_NORMAL_ARRAY);
        glNormalPointer(GL_FLOAT, sizeof(Vertex), &vertices.front().nx);
        glTexCoordPointer(2, GL_FLOAT, sizeof(Vertex), &vertices.front().u);
        glColorPointer(4, GL_FLOAT, sizeof(Vertex), &vertices.front().r);
        glVertexPointer(3, GL_FLOAT, sizeof(Vertex), &vertices.front().x);
        glDrawArrays(primitive_, 0, GLsizei(vertices.size()));
        vertices.clear();
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glDisableClientState(GL_COLOR_ARRAY);
        glDisableClientState(GL_VERTEX_ARRAY);
        glDisableClientState(GL_NORMAL_ARRAY);
    }
private:
    GLenum primitive_ = GL_TRIANGLES;
    static bool needsNormal(const Vertex& point) {
        const float largest=std::max({std::abs(point.nx),std::abs(point.ny),std::abs(point.nz)});
        if (std::isfinite(point.nx) && std::isfinite(point.ny) && std::isfinite(point.nz) &&
            largest >= 1e-8f && largest <= std::numeric_limits<float>::max()/2.0f) return false;
        const float length=std::hypot(point.nx,point.ny,point.nz);
        return !std::isfinite(length) || length < 1e-8f;
    }
    std::vector<Vertex> vertices;
};

bool translucent(const CDirectTextureResource& texture) {
    const size_t threshold=std::max(size_t(32),texture.rgba.size()/20);
    if (texture.rgba.size()/4 < threshold) return false;
    size_t fractional = 0;
    for (size_t i = 3; i < texture.rgba.size(); i += 4)
        if (texture.rgba[i] > 8 && texture.rgba[i] < 247 && ++fractional >= threshold) return true;
    return false;
}

struct FrameActorTextures {
    struct Handle { GLuint texture; bool owned; };
    std::unordered_map<const RgbaImage*, Handle> textures;
    ~FrameActorTextures() {
        for (const auto& item : textures)
            if (item.second.owned && item.second.texture) glDeleteTextures(1, &item.second.texture);
    }
    void borrow(const RgbaImage& image, GLuint texture) {
        if (texture) textures.emplace(&image,Handle{texture,false});
    }
    GLuint get(const RgbaImage& image) {
        const auto found = textures.find(&image);
        if (found != textures.end()) return found->second.texture;
        const auto texture = uploadSurfaceTexture(image);
        textures.emplace(&image,Handle{texture,true});
        return texture;
    }
};

void lookAt(const CVector& eye, const CVector& target,
    CVector up) {
    auto normal = [](CVector p) {
        const float length = std::hypot(p.x, p.y, p.z);
        return length > 0.00001f ? CVector{p.x/length, p.y/length, p.z/length} :
            CVector{0, 1, 0};
    };
    auto cross = [](const CVector& a, const CVector& b) {
        return CVector{a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x};
    };
    const auto forward = normal({target.x-eye.x, target.y-eye.y, target.z-eye.z});
    auto right = cross(forward, up);
    if (std::hypot(right.x, right.y, right.z) < 0.00001f) right = cross(forward, {0,1,0});
    right = normal(right);
    up = cross(right, forward);
    const float matrix[] = {right.x,up.x,-forward.x,0, right.y,up.y,-forward.y,0,
        right.z,up.z,-forward.z,0, 0,0,0,1};
    glMultMatrixf(matrix);
    glTranslatef(-eye.x, -eye.y, -eye.z);
}

float minimumZ(const CGameModel& asset) {
    float value = std::numeric_limits<float>::infinity();
    for (const auto& point : asset.model.previewPoints()) value = std::min(value, point.z);
    return std::isfinite(value) ? value : 0;
}

void pedestrianTransform(const CGameModel& asset,
    const CVector& position, float yaw, float height=1.80f,float bodyWidth=1.0f) {
    const auto bounds = MeshBounds(asset.model.previewPoints());
    glTranslatef(position.x, position.y, position.z);
    glRotatef(yaw - PedModelForwardAngle(asset.model), 0, 0, 1);
    if (!bounds.valid) return;
    const double span = std::max({bounds.maximum[0]-bounds.minimum[0],
        bounds.maximum[1]-bounds.minimum[1], bounds.maximum[2]-bounds.minimum[2]});
    const float scale = float(std::clamp(double(height)/std::max(0.001, span), 0.001, 10.0));
    glScalef(scale*bodyWidth, scale*bodyWidth, scale);
    glTranslatef(float(-(bounds.maximum[0]+bounds.minimum[0])*0.5),
        float(-(bounds.maximum[1]+bounds.minimum[1])*0.5), float(-bounds.minimum[2]));
}

bool characterClothing(const CLinuxSession& session,
    const CScriptWorld::Character& character, std::array<uint32_t,6>& colors) {
    if (character.clothingColorsSet) {
        colors = character.clothingColors;
        return true;
    }
    const auto clothing = DecodePedClothing(session.archive.unpackedBytes(),
        uint32_t(character.model), session.vcs());
    return TrySelectNativePedClothing(clothing,character.scriptColorSet,
        character.colorSet,colors);
}

struct AreaFrame : CWorldFrameResources {
    std::unordered_map<const CDirectTextureResource*, bool> fractionalAlpha;
};

std::vector<AreaFrame> areaFrames(const CLinuxSession& session,uint32_t level) {
    std::vector<AreaFrame> result(session.areas.size());
    std::vector<bool> needed(session.areas.size());
    // # A scripted object can use a mesh and textures from another island.
    for(const auto& entry:session.compiledWorldAssets)
        if(entry.second.sourceArea<needed.size())needed[entry.second.sourceArea]=true;
    for(size_t area=0;area<session.areas.size();++area) {
        const auto& browser=*session.areas[area];
        const uint32_t owner=browser.authoredSectorLevel();
        if(needed[area]||!owner||!level||owner==level)
            result[area].build(browser.worldMeshes(),browser.directTextures());
    }
    return result;
}
void drawRoadSkids(const CGame& runtime,GLuint texture,const CSkyState& sky) {
    if(runtime.roadSkids.empty()&&runtime.roadSkidTrails.empty())return;
    const std::array<float,3> lighting{sky.objectAmbient.r+.5f*sky.ambient.r,
        sky.objectAmbient.g+.5f*sky.ambient.g,sky.objectAmbient.b+.5f*sky.ambient.b};
    glUseProgram(0);
    const auto selectTexture=[](GLenum unit){glActiveTexture(unit);};
    const auto renderState=VcsBeginTransparentPass(true,selectTexture);
    if(texture) {
        glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,texture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
    }
    glBegin(GL_QUADS);
    for(const auto& skid:runtime.roadSkids)
        VisitRoadSkid(skid,runtime.visibleArea,[](const auto& point,const auto& color,const auto& uv) {
            glColor4fv(color.data());glTexCoord2fv(uv.data());glVertex3f(point.x,point.y,point.z);
        },texture!=0);
    for(const auto& trail:runtime.roadSkidTrails) {
        VisitRoadSkidTrail(trail,runtime.visibleArea,runtime.trafficClockMilliseconds,
            [](const auto& point,const auto& color,const auto& uv) {
                glColor4fv(color.data());glTexCoord2fv(uv.data());glVertex3f(point.x,point.y,point.z);
            },lighting);
    }
    glEnd();
    VcsEndTransparentPass(renderState,selectTexture);
}

void drawParticles(const std::vector<CParticle>& particles,
    const std::map<std::string,GLuint>& textures,bool vcs,bool aeroFire,float seconds,
    const std::array<CWaterCannon,3>* cannons=nullptr,int visibleArea=0,
    const CGame* runtime=nullptr,float nativeFieldOfView=70.0f,bool psp=false,
    const CNativeParticleRenderContext& nativeRenderContext={}) {
    if(particles.empty()&&(!cannons||!WaterCannonActive(*cannons)))return;
    glUseProgram(0);
    double modelView[16]; glGetDoublev(GL_MODELVIEW_MATRIX,modelView);
    float view[16]; for (size_t index=0; index<16; ++index) view[index]=float(modelView[index]);
    float projection[16];glGetFloatv(GL_PROJECTION_MATRIX,projection);
    float rightAxis[3],upAxis[3];
    if (!ParticleBillboardAxes(view,rightAxis,upAxis)) return;
    const CVector right{rightAxis[0],rightAxis[1],rightAxis[2]},up{upAxis[0],upAxis[1],upAxis[2]};
    const auto order=ParticleDrawOrder(particles,view);
    const auto selectTexture=[](GLenum unit){glActiveTexture(unit);};
    const auto renderState=VcsBeginTransparentPass(true,selectTexture);
    const auto textureFor=[&](const char* name,bool nativePixels=false,bool mask=false)->GLuint {
        if(!name)return 0;
        const auto found=textures.find(ParticleTextureKey(name,nativePixels,mask));
        return found==textures.end()?0:found->second;
    };
#ifdef __ANDROID__
    constexpr bool useParticleDepthBias=false;
#else
    constexpr bool useParticleDepthBias=true;
#endif
    if(useParticleDepthBias) {
        glDisable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(0.0f,-2.0f);
    }
    bool surfaceOffset=false;
    static CSoftParticlesGl softParticles;
    const bool highParticles=gPortableShaderProfile==AeroShaderProfile;
    const bool softParticleFrame=highParticles&&softParticles.begin(projection,view,SDL_GL_GetCurrentContext(),SDL_GL_GetProcAddress);
    const bool gpuParticleWind=softParticleFrame&&softParticles.prepareWind(particles,seconds,
        runtime?runtime->windVelocity:CVector{},SDL_GL_GetProcAddress);
    GLuint previousNativeTexture=0;
    for(size_t index:order) {
        glDisable(GL_TEXTURE_2D);
        const auto& particle=particles[index];
        if(softParticleFrame) {softParticles.material(0,false);softParticles.selectParticle(index);}
        if(NativeParticleScreenSpace(particle)) {
            VcsDrawNativeScreenParticle(particle,vcs,textureFor,psp,nativeRenderContext);
            continue;
        }
        const CParticleWindDraw windDraw(particle,seconds,runtime?runtime->windVelocity:CVector{},highParticles&&!gpuParticleWind&&!NativeParticleScreenSpace(particle));
        if(particle.kind==eParticleKind::BloodPool&&particle.bloodSurfaceArea>=0&&
            particle.bloodSurfaceArea!=visibleArea)continue;
        const bool nextSurfaceOffset=ParticleUsesSurfaceDepthOffset(particle);
        if(useParticleDepthBias&&nextSurfaceOffset!=surfaceOffset) {
            if(nextSurfaceOffset)glEnable(GL_POLYGON_OFFSET_FILL);else glDisable(GL_POLYGON_OFFSET_FILL);
            surfaceOffset=nextSurfaceOffset;
        }
        const float life=std::clamp(particle.remaining/std::max(0.001f,particle.lifetime),0.0f,1.0f);
        if(life<=0)continue;
        const float age=1-life;
        const bool flame=particle.kind==eParticleKind::Flame;
        const bool flash=particle.kind==eParticleKind::Flash||
            particle.kind==eParticleKind::MuzzleFlash||particle.kind==eParticleKind::Explosion;
        const bool spark=particle.kind==eParticleKind::Spark;
        const bool lamp=particle.kind==eParticleKind::Headlight||particle.kind==eParticleKind::Taillight||
            particle.kind==eParticleKind::PickupGlow;
        glBlendFunc(GL_SRC_ALPHA,flame||flash||spark||lamp?GL_ONE:GL_ONE_MINUS_SRC_ALPHA);
        if(particle.kind==eParticleKind::Water)glBlendFunc(GL_SRC_ALPHA,GL_ONE);
        float red=0.3f,green=0.3f,blue=0.32f,alpha=life*0.35f;
        if(flame||flash||spark) {red=1;green=0.25f+life*0.55f;blue=0.04f;alpha=life*0.9f;}
        else if(particle.kind==eParticleKind::Headlight) {red=1;green=0.97f;blue=0.8f;alpha=life;}
        else if(particle.kind==eParticleKind::Taillight) {red=1;green=0.02f;blue=0.01f;alpha=life;}
        else if(particle.kind==eParticleKind::Blood||particle.kind==eParticleKind::BloodPool) {
            red=0.4f;green=0.015f;blue=0.02f;alpha=std::min(0.85f,life*4.0f);
        }
        else if(particle.kind==eParticleKind::Gas) {red=0.68f;green=0.73f;blue=0.58f;alpha=life*0.25f;}
        else if(particle.kind==eParticleKind::Steam) {red=green=blue=0.82f;alpha=life*0.22f;}
        else if(particle.kind==eParticleKind::Water) {
            red=particle.swimmingParticle?.90f:.65f;
            green=particle.swimmingParticle?.95f:.82f;blue=1;alpha=life*.55f;
        }
        else if(particle.kind==eParticleKind::Debris) {red=0.12f;green=0.12f;blue=0.13f;alpha=life;}
        else if(particle.kind==eParticleKind::Dollar) {red=green=blue=1;alpha=std::min(1.0f,life*8);}
        if(particle.nativePhysics) {
            red=particle.nativeColor[0]/255.0f;green=particle.nativeColor[1]/255.0f;
            blue=particle.nativeColor[2]/255.0f;alpha=life*particle.nativeColor[3]/255.0f;
        }
        const auto position=runtime?MuzzleFlashPosition(particle,*runtime):particle.position;
        if(spark&&!particle.nativePresentation.enabled) {
            DrawImpactSpark(particle,textureFor,view,projection,nativeFieldOfView,nativeRenderContext,life);
            continue;
        }
        const bool blood=particle.kind==eParticleKind::Blood||particle.kind==eParticleKind::BloodPool;
        const bool dollar=particle.kind==eParticleKind::Dollar;
        const float radius=particle.size*(particle.nativePhysics||particle.swimmingParticle||dollar||blood||lamp?1.0f:flame?0.6f+life*0.5f:1+age*1.8f);
        const float height=dollar?radius*.5f:flame&&!particle.nativePhysics?radius*2.3f:radius;
        GLuint texture=0;
        if(particle.kind==eParticleKind::PickupGlow)
            texture=textureFor(CoronaTextureName(7));
        for(const auto* name:ParticleTextureCandidates(particle.kind,particle.nativeFrame,
            particle.nativePhysics||particle.nativePresentation.enabled||particle.swimmingParticle?particle.nativeType:-1,vcs,psp))
            if(texture || (texture=textureFor(name,particle.nativePresentation.enabled))!=0)break;
        const bool inheritedRaster=particle.nativePhysics&&(particle.nativeType==17||particle.nativeType==11);
        if(inheritedRaster)texture=previousNativeTexture;
        else if(particle.nativePhysics&&texture)previousNativeTexture=texture;
        if(!texture&&particle.kind==eParticleKind::MuzzleFlash)continue;
        if(softParticleFrame)softParticles.material(ParticleSoftDistance(particle),texture!=0,
            particle.nativePresentation.enabled&&NativeParticleBlend(particle)==eNativeParticleBlend::Additive);
        const CUltraFireMotion fireMotion{
            (gPortableShaderProfile==AeroShaderProfile),seconds,
            runtime?runtime->windVelocity:CVector{},particle.fireSourceVelocity,
            uint32_t(index*29u+particle.nativeFrame),
            particle.kind==eParticleKind::Explosion?1.0f:particle.fireVortex};
        if(particle.nativePresentation.enabled && (texture||inheritedRaster||spark)) {
            if(particle.kind==eParticleKind::MuzzleFlash) {
                auto attached=particle;attached.position=position;
                VcsDrawNativeParticle(attached,texture,view,projection,nativeFieldOfView,nativeRenderContext,&fireMotion);
            } else VcsDrawNativeParticle(particle,texture,view,projection,nativeFieldOfView,nativeRenderContext,&fireMotion);
            continue;
        }
        if(texture) {
            glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,texture);
            // # Native fire/explosion pixels already carry their warm colouring.
            const bool untinted=(flame||flash)&&!particle.nativePhysics;
            glColor4f(untinted?1:red,untinted?1:green,untinted?1:blue,alpha);
            if(fireMotion.enabled&&(flame||particle.kind==eParticleKind::Explosion)) {
                CNativeParticleQuad quad;
                const auto corner=[&](float x,float y) {
                    return CVector{position.x+right.x*x+up.x*y,
                        position.y+right.y*x+up.y*y,position.z+right.z*x+up.z*y};
                };
                quad.vertices={corner(-radius,height),corner(-radius,-height),
                    corner(radius,-height),corner(radius,height)};
                glBegin(GL_TRIANGLE_STRIP);
                VisitUltraFireMesh(quad,fireMotion,[](const auto& point,const auto& uv) {
                    glTexCoord2fv(uv.data());glVertex3f(point.x,point.y,point.z);
                });
                glEnd();continue;
            }
            if (flame && aeroFire) {
                glBegin(GL_TRIANGLE_STRIP);
                for (int segment=0;segment<=6;++segment) {
                    const float fraction=float(segment)/6.0f;
                    const float vertical=height*(2.0f*fraction-1.0f);
                    const float curlHeight=std::max(0.0f,fraction);
                    const auto offset=FireCurlOffset(position.x,position.y,position.z,
                        curlHeight,seconds,index);
                    const float upperWidth=radius*(1.0f-.32f*fraction);
                    for (int side=0;side<2;++side) {
                        const float fractal=FlameFractalEdge(fraction,seconds,
                            uint32_t(index*29u+particle.nativeFrame));
                        const float horizontal=(side?upperWidth:-upperWidth)*(1.0f+fractal);
                        glTexCoord2f(float(side),1.0f-fraction);
                        glVertex3f(position.x+right.x*horizontal+up.x*vertical+offset.x*std::max(.3f,radius),
                            position.y+right.y*horizontal+up.y*vertical+offset.y*std::max(.3f,radius),
                            position.z+right.z*horizontal+up.z*vertical+offset.z*std::max(.3f,height));
                    }
                }
                glEnd();
                continue;
            }
            glBegin(GL_QUADS);
            for(const auto corner:std::array<std::array<float,2>,4>{{{-1,-1},{1,-1},{1,1},{-1,1}}}) {
                glTexCoord2f((corner[0]+1)*.5f,(1-corner[1])*.5f);
                const float horizontal=corner[0]*radius,vertical=corner[1]*height;
                if(particle.waterSurface) {
                    const auto vertex=SwimmingSurfaceVertex(particle,horizontal,vertical);
                    glVertex3f(vertex.x,vertex.y,vertex.z);
                } else if(particle.kind==eParticleKind::BloodPool) {
                    const auto vertex=BloodPoolVertex(particle,horizontal,vertical);
                    glVertex3f(vertex.x,vertex.y,vertex.z);
                } else if(particle.nativePhysics&&(particle.nativeType==76||particle.nativeType==77))
                    glVertex3f(position.x+horizontal,position.y+vertical,position.z);
                else glVertex3f(position.x+right.x*horizontal+up.x*vertical,
                    position.y+right.y*horizontal+up.y*vertical,position.z+right.z*horizontal+up.z*vertical);
            }
            glEnd();continue;
        }
        if(dollar) {
            glColor4f(.25f,.62f,.32f,alpha);glBegin(GL_QUADS);
            for(const auto corner:std::array<std::array<float,2>,4>{{{-1,-1},{1,-1},{1,1},{-1,1}}}) {
                const float horizontal=corner[0]*radius,vertical=corner[1]*height;
                glVertex3f(position.x+right.x*horizontal+up.x*vertical,
                    position.y+right.y*horizontal+up.y*vertical,position.z+right.z*horizontal+up.z*vertical);
            }
            glEnd();continue;
        }
        // # Missing, malformed or unavailable native sprites retain the previous procedural particles, including their size, lifetime and blend mode.
        const int segments=particle.kind==eParticleKind::Debris?3:12;
        glBegin(GL_TRIANGLE_FAN);glColor4f(red,green,blue,alpha);
        glVertex3f(position.x,position.y,position.z);
        glColor4f(red,green,blue,0);
        for(int segment=0;segment<=segments;++segment) {
            const float angle=float(segment)*6.28318530718f/segments;
            const float horizontal=std::cos(angle)*radius;
            const float vertical=std::sin(angle)*height;
            if(particle.waterSurface) {
                const auto vertex=SwimmingSurfaceVertex(particle,horizontal,vertical);
                glVertex3f(vertex.x,vertex.y,vertex.z);
            } else if(particle.kind==eParticleKind::BloodPool) {
                const float irregular=1.0f+0.15f*std::sin(angle*3.0f+float(index));
                const auto vertex=BloodPoolVertex(particle,horizontal*irregular,vertical*irregular);
                glVertex3f(vertex.x,vertex.y,vertex.z);
            } else glVertex3f(position.x+right.x*horizontal+up.x*vertical,
                position.y+right.y*horizontal+up.y*vertical,position.z+right.z*horizontal+up.z*vertical);
        }
        glEnd();
    }
    if(useParticleDepthBias)glDisable(GL_POLYGON_OFFSET_FILL);
    if(softParticleFrame)softParticles.end();
    if(cannons) {
        const GLuint texture=textureFor("firehose");
        GLint wrapS=GL_REPEAT,wrapT=GL_REPEAT;
        if(texture) {
            glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,texture);
            glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,&wrapS);
            glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,&wrapT);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
        } else glDisable(GL_TEXTURE_2D);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        const std::array<float,3> forward{-view[2],-view[6],-view[10]};
        const float phase=std::fmod(seconds*6.0f,1.0f);
        glBegin(GL_QUADS);
        for(const auto& cannon:*cannons)
            WaterCannonRibbons(cannon,forward,phase,[](const auto& vertices) {
                for(const auto& vertex:vertices) {
                    glColor4ub(255,255,255,vertex.alpha);
                    glTexCoord2fv(vertex.uv.data());
                    glVertex3fv(vertex.position.data());
                }
            });
        glEnd();
        if(texture) {
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,wrapS);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,wrapT);
        }
    }
    VcsEndTransparentPass(renderState,selectTexture);
}
void drawMissionWorldMarkers(const CLinuxSession& session,const CVector& eye,
    const std::map<std::string,GLuint>& textures) {
    const auto& world=session.environment;
    const auto& runtime=session.runtime;
    const bool vcs=session.vcs();
    const int32_t remoteVehicle = world.remoteVehicle;
    const auto& focus=session.camera.initialized&&(world.camera.active||remoteVehicle>=0)?eye:session.playerPosition;
    const auto nearby=[&](const CVector& point) {
        return RadarFinitePoint(point)&&std::hypot(point.x-focus.x,point.y-focus.y)<90;
    };
    const auto selectTexture=[](GLenum unit){glActiveTexture(unit);};
    const auto renderState=VcsBeginNativeMarkers(true,selectTexture);
    const auto nativeMarkerTexture=[&](const char* name) {
        const auto found=textures.find(name);
        return found==textures.end()?GLuint(0):found->second;
    };
    const auto arrow=[&](const CVector& point,const std::array<uint8_t,4>& color) {
        if(!nearby(point))return;
        const auto model=session.nativeMarkerModels.find(1);
        if(model!=session.nativeMarkerModels.end()) {
            VcsDrawNativeMarker(model->second,1,[&](const auto& drawVertex) {
                VisitNativeDoorArrow(model->second,{point.x,point.y,point.z},
                    world.gameMilliseconds,{focus.x,focus.y,focus.z},color,drawVertex);
            },nativeMarkerTexture);
        }
    };
    if(!world.cutscene.playing&&!world.widescreen) {
        for(const auto& entry:runtime.entryExits) {
            if(runtime.visibleArea==entry.sourceArea&&
               EntryExitOpen(entry,runtime.clockHour))arrow(entry.entrance,{255,209,15,255});
            if(runtime.visibleArea==entry.destinationArea&&
               EntryExitOpen(entry,runtime.clockHour,true))arrow(entry.exit,{255,209,15,255});
        }
        VisitMissionWorldMarkers(world,runtime,session.archive.nativeWorld(),
            session.vehicles,session.playerPosition,vcs,[&](const CMissionWorldMarker& marker) {
                if(!nearby({marker.position[0],marker.position[1],marker.position[2]}))return;
                const auto model=session.nativeMarkerModels.find(marker.type);
                if(model==session.nativeMarkerModels.end())return;
                VcsDrawNativeMarker(model->second,marker.type,[&](const auto& drawVertex) {
                    if(marker.type==1u)
                        VisitNativeWorldArrow(model->second,marker.position,marker.size,marker.color,
                            marker.createdAt,world.gameMilliseconds,{focus.x,focus.y,focus.z},drawVertex);
                    else
                        VisitNativeWorldCylinderSet(model->second,marker.type,marker.position,
                            marker.size,marker.color,marker.createdAt,world.gameMilliseconds,
                            {focus.x,focus.y,focus.z},world.groundHeightAt,drawVertex,0.2f);
                },nativeMarkerTexture);
            });
        for(const auto& marker:world.markers) {
            if(!MissionMarkerVisibleInArea(marker,runtime.visibleArea,vcs)||!nearby({marker.x,marker.y,marker.z})||
                !std::isfinite(marker.radius)||marker.radius<=0)continue;
            if(marker.type==5u||marker.type==6u||marker.type==7u) {
                const auto model=session.nativeMarkerModels.find(marker.type);
                if(model==session.nativeMarkerModels.end())continue;
                VcsDrawNativeMarker(model->second,marker.type,[&](const auto& drawVertex) {
                    VisitNativePersistentMarker(model->second,marker,world,
                        {focus.x,focus.y,focus.z},drawVertex);
                },nativeMarkerTexture);
                continue;
            }
        }
    }
    const auto checkpoint=[&](const CScriptWorld::ScriptCheckpoint& marker) {
        if(marker.area!=runtime.visibleArea)return;
        const auto model=session.nativeMarkerModels.find(marker.type);
        if(model!=session.nativeMarkerModels.end()) {
            VcsDrawNativeMarker(model->second,marker.type,[&](const auto& drawVertex) {
                VisitNativeFrameMarker(model->second,marker,world,
                    {focus.x,focus.y,focus.z},drawVertex);
            },nativeMarkerTexture);
            return;
        }
    };
    for(const auto& entry:world.frameScriptCheckpoints)checkpoint(entry.second);
    if(world.pointerArrowActive) {
        CScriptWorld::ScriptCheckpoint pointer;
        GLfloat view[16];glGetFloatv(GL_MODELVIEW_MATRIX,view);
        if(NativePointerArrow(world.pointerArrowPosition,{eye.x,eye.y,eye.z},
            {-view[2],-view[6],-view[10]},runtime.visibleArea,pointer)) {
            checkpoint(pointer);
        }
    }
    VcsEndNativeMarkers(renderState,selectTexture);
}
} // namespace

#include "src/renderer/AeroVehicleVolumeGL.h"
#include "src/renderer/AeroLocalVolumeGL.h"
#include "src/renderer/AeroVehicleVolumeBudget.h"

struct CLinuxRenderer::Resources {
    CTaillightTrails taillightTrails;
    VcsWeaponFinishDraw::Resources weaponFinish;
    CFrameBlur speedBlur;
#ifdef __ANDROID__
    CAeroDepthCaptureGles aeroSsao;
#else
    CPs2PostEffectsGl ps2PostEffects;
    CAeroSsaoGl aeroSsao;
    CAeroClusteredGl aeroClustered;
    CFxaaGl fxaa;
#endif
    CUnderwaterGl underwater;
    CAeroSunRaysGl aeroSunRays;
    CAeroSceneColorGl aeroSceneColor;
    CAeroVehicleVolumeGl aeroVehicleVolume;
    CAeroLocalVolumeGl aeroLocalVolume;
    CAeroVehicleVolumeBudget aeroVehicleVolumeBudget;
    bool aeroVehicleVolumeAllowed=false;
    CAeroActorShadowGl actorShadow;
    unsigned actorShadowCount=0;
    unsigned actorShadowBudget=4;
    bool playerSelfShadowSeen=false;
    CAeroShadowBudget actorShadowBudgeting;
    CGeometryAoBudget geometryAoBudgeting;
    bool geometryAoWorkAllowed=true;
    struct GeometryAoTarget {
        CWorldMesh mesh;
        std::array<float,16> transform{};
        uint32_t id=UINT32_MAX;
        float distance=0;
    };
    std::unique_ptr<CRenderGeometryWorker> geometryAoScene;
    std::unique_ptr<CGeometryAoWorker> geometryAoWorker;
    std::vector<CGeometryAoPlacementKey> geometryAoKeys;
    std::vector<CGeometryAoTextureKey> geometryAoTextureKeys;
    std::vector<GeometryAoTarget> geometryAoTargets;
    std::map<uint32_t,std::shared_ptr<const CGeometryAoWorker::Result>> geometryAoPatches;
    std::set<uint32_t> geometryAoScheduled;
    std::set<uint32_t> geometryAoIncluded;
    std::shared_ptr<const CRenderGeometryWorker::Result> geometryAoReady;
    uint64_t geometryAoGeneration=0;
    std::vector<CViewerPlacementRange> mapViewerPlacements;
    uint64_t geometryAoArchiveRevision=UINT64_MAX;
    std::array<float,3> geometryAoTile{};
    float geometryAoRadius=0;
    bool geometryAoEnabled=false;
    const CMeshEffects* meshEffects=nullptr;
    bool headModelsAreVcs=false;
    float meshTime=0;
    const CWorld* hullWater=nullptr;
    float hullWaterTime=0;
    bool showActorBounds=false;

    void deform(eMeshCategory category,const std::array<float,6>& bounds,size_t seed=0,
        const float* placement=nullptr) const {
        if(!meshEffects||!meshEffects->enabled(category))return;
        const auto effect=MeshEffectTransform(*meshEffects,category,bounds,meshTime,seed,placement);
        glMultMatrixf(effect.data());
    }
    CSky sky;
    CRetailHudAssets hud;
    CWorldNameHud worldNames;
    std::array<float,3> lightEye{},upEye{};
    float rain=0;
    std::map<std::string,GLuint> particleTextures;
    std::vector<GLuint> presentationTextureHandles;
    CC2dLightFrame c2dLights;
    CC2dLightFrame viewerLights;
    CScriptCoronaFrame scriptCoronas;
    std::vector<CC2dPointLight> pspPointLights;
    CPs2PointLights ps2PointLights;
    std::vector<CVcsPickupVisual> pickupVisuals;
    uint32_t pickupVisualRandomState=180371;
    std::array<float,16> pspView{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    std::array<float,3> pspExtraDirection{};
    bool pspExtraColourActive=false;
    GLuint pspEnvironmentTexture=0;
    bool pspEnvironmentReady=false;
    float pspEnvironmentStrength=1.0f;
    GLuint ps2EnvironmentTexture=0;
#ifndef __ANDROID__
    Ps2EnvironmentGl ps2EnvironmentRenderer;
    PspEnvironmentGl pspEnvironmentRenderer;
#endif
    bool ps2EnvironmentReady=false;
    std::string ps2EnvironmentDiagnostic;
    unsigned pspActorAlphaReference=8;
    std::vector<uint8_t> pspFramebufferPixels;
    std::array<GLuint, 5> programs{};
#ifndef __ANDROID__
    GLuint portableTessellationProgram = 0;
    PatchParameteri portablePatchParameter = nullptr;
    bool portableTessellationAttempted = false;
#endif
    // # Backend handles belong to the loaded area/image, and are released on reload.
    CSurfaceNormalGl surfaceNormals;
    std::vector<std::vector<GLuint>> worldTextures;
    bool worldSourcePsp=false;
    uint64_t sceneryRevision=0;
    GLuint whiteTexture = 0;
    GLuint waterTexture = 0;
    GLuint aeroWaterProgram = 0;
    GLuint reactionTexture = 0;
    CWaterReaction waterReaction;
    CWaterSpectrum waterSpectrum;
    GLuint spectrumTexture=0;
    uint32_t lastWaterTime = UINT32_MAX;
    CVector lastWaterPosition{};
    bool waterPositionInitialized = false;
    GLuint charredVehicleTexture = 0;
    RgbaImage charredVehicleImage;
    CVehicleEnvironmentGlTarget vehicleEnvironmentTarget;
    CVehicleEnvironmentGlTarget waterReflectionTarget,diffuseProbeTarget;
    CVehicleEnvironmentState waterReflectionState;
    float waterReflectionHeight=0;
    std::array<float,16> waterReflectionMatrix{};
    CVehicleEnvironmentState* vehicleEnvironment = nullptr;
    GLuint targetTriangle = 0;
    GLuint shadowFramebuffer=0,shadowColor=0,shadowDepth=0,shadowProgram=0;
    int shadowSize=0;
    bool shadowValid=false;
    float shadowRadius=0;
    std::array<float,16> shadowProjection{},shadowView{};
    size_t renderedPlacements = 0, renderedActors = 0;
    double ps2EnvironmentCaptureMilliseconds = 0;
    uint32_t skyMilliseconds = 0;
    bool introSceneryPrewarmed = false;
    uint32_t worldLevel = 0;
    ~Resources() {
        sky.releaseNativeFlareGpu();
#ifndef __ANDROID__
        ps2PostEffects.release(SDL_GL_GetCurrentContext());
        ps2EnvironmentRenderer.release(SDL_GL_GetCurrentContext());
        pspEnvironmentRenderer.release(SDL_GL_GetCurrentContext());
        fxaa.release(SDL_GL_GetCurrentContext());
#endif
        underwater.release(SDL_GL_GetCurrentContext());
        aeroSunRays.release(SDL_GL_GetCurrentContext());
        aeroSceneColor.release(SDL_GL_GetCurrentContext());
        aeroSsao.release(SDL_GL_GetCurrentContext());
#ifndef __ANDROID__
        aeroClustered.release(SDL_GL_GetCurrentContext());
#endif
        aeroVehicleVolume.release(SDL_GL_GetCurrentContext());
        UltraClusterBuffer.release(SDL_GL_GetCurrentContext());
        UltraTemporalGl.release(SDL_GL_GetCurrentContext());
        aeroLocalVolume.release(SDL_GL_GetCurrentContext());
        surfaceNormals.release();
        actorShadow.release(SDL_GL_GetCurrentContext());
        if(pspEnvironmentTexture)glDeleteTextures(1,&pspEnvironmentTexture);
        if(ps2EnvironmentTexture)glDeleteTextures(1,&ps2EnvironmentTexture);
        vehicleEnvironmentTarget.release();
        waterReflectionTarget.release();diffuseProbeTarget.release();
        speedBlur.release();
        for (const auto texture : presentationTextureHandles) glDeleteTextures(1,&texture);
        for (const auto& area : worldTextures) for (auto texture : area)
            if (texture) glDeleteTextures(1, &texture);
        if (whiteTexture) glDeleteTextures(1, &whiteTexture);
        if (reactionTexture) glDeleteTextures(1, &reactionTexture);
        if (spectrumTexture) glDeleteTextures(1, &spectrumTexture);
        if (aeroWaterProgram) glDeleteProgram(aeroWaterProgram);
        if(shadowProgram)glDeleteProgram(shadowProgram);
        if(shadowFramebuffer)glDeleteFramebuffers(1,&shadowFramebuffer);
        if(shadowDepth)glDeleteRenderbuffers(1,&shadowDepth);
        if(shadowColor)glDeleteTextures(1,&shadowColor);
        gPortableShadowTexture=0;gPortableShadowReady=false;gPortableShadowSize=0;
        if (charredVehicleTexture) glDeleteTextures(1, &charredVehicleTexture);
        for (auto program : programs) if (program) glDeleteProgram(program);
#ifndef __ANDROID__
        if (portableTessellationProgram) glDeleteProgram(portableTessellationProgram);
#endif
    }

    bool loadShaders(int profile, std::string& error) {
        if (!VcsSelectableShaderProfile(profile)) {
            error = "Choose an available shader.";
            return false;
        }

        // # Keep the current shaders if any of the new ones fail.
        decltype(programs) next{};
        GLuint water = 0, shadow = 0;
        const auto prepare = [&]() {
            for (size_t kind = 0; kind < next.size(); ++kind) {
                const char* vertex = nullptr;
                const char* fragment = nullptr;
                if (profile == NeoShaderProfile) {
                    vertex = VcsShaderSources::neo_vertex;
                    fragment = VcsShaderSources::neo_world;
                } else if (profile == AeroShaderProfile) {
                    vertex = PortableAeroVertex;
                    fragment = PortableAeroFragment;
                } else {
                    const size_t console = profile == PspShaderProfile ? 1 : 0;
                    vertex = VcsShaderSources::console_vert[console][kind];
                    fragment = VcsShaderSources::console_frag[console][kind];
                }
                if (!compileProgram(vertex, fragment, next[kind], error)) return false;
            }
            if (profile == AeroShaderProfile) {
                if (!compileProgram(PortableWaterVertex, PortableWaterFragment,
                        water, error)) return false;
                if (!compileProgram(PortableShadowVertex, PortableShadowFragment,
                        shadow, error)) return false;
            }
            return true;
        };
        const bool ready = prepare();
        if (ready) {
            programs.swap(next);
            std::swap(aeroWaterProgram, water);
            std::swap(shadowProgram, shadow);
        }
        for (auto program : next) if (program) glDeleteProgram(program);
        if (water) glDeleteProgram(water);
        if (shadow) glDeleteProgram(shadow);
        if (!ready) return false;

        sky.setPspLighting(StoriesPspShaderProfile(profile));
        sky.setPs2Lighting(profile == 2);
        gPortableShaderProfile = profile;
        error.clear();
        return true;
    }

    void refreshNativeScenery(const CLinuxSession& session) {
        if(sceneryRevision==session.sceneryRevision)return;
        weaponFinish.release();
        surfaceNormals.release();
        worldTextures.resize(session.areas.size());
        for(size_t area=0;area<session.areas.size();++area) {
            if(!session.areas[area]->hasNativeScenery())continue;
            for(GLuint texture:worldTextures[area])if(texture)glDeleteTextures(1,&texture);
            worldTextures[area].assign(session.areas[area]->directTextures().size(),0);
        }
        sceneryRevision=session.sceneryRevision;
        if(vehicleEnvironment) {
            vehicleEnvironment->ready=false;
            vehicleEnvironment->completedFaces=0;
            vehicleEnvironment->nextCaptureFace=0;
        }
        introSceneryPrewarmed=false;
    }

    GLuint worldTexture(const CLinuxSession& session, size_t area,
        const CDirectTextureResource* source) {
        if (!source) return 0;
        const auto& textures = session.areas[area]->directTextures();
        const size_t index=source->index;
        if(index>=textures.size()||&textures[index]!=source||area>=worldTextures.size())return 0;
        auto& handles = worldTextures[area];
        if (handles.size() < textures.size()) handles.resize(textures.size());
        if (!handles[index]) handles[index] = uploadSurfaceTexture(*source);
        return handles[index];
    }

    void captureVehicleEnvironment(CLinuxSession& session,
        CVehicleEnvironmentState& suppliedState, const std::vector<AreaFrame>& frame,
        const std::vector<size_t>& offsets, const std::vector<uint8_t>& selected,
        const CVector& eye, float farClip,bool waterReflection=false,float waterHeight=0,
        CVehicleEnvironmentState* diffuseProbe=nullptr,unsigned diffuseFace=0) {
        auto& state=diffuseProbe?*diffuseProbe:suppliedState;
        auto& captureTarget=diffuseProbe?diffuseProbeTarget:waterReflection?waterReflectionTarget:vehicleEnvironmentTarget;
        const bool high=gPortableShaderProfile==AeroShaderProfile;
        std::array<float,16> cameraProjection{};glGetFloatv(GL_PROJECTION_MATRIX,cameraProjection.data());
        if(!waterReflection&&!diffuseProbe){vehicleEnvironment=&state;gPortableUltraProbe=&state;}
        glGetFloatv(GL_MODELVIEW_MATRIX,state.cameraView.data());
        if(!state.enabled&&!waterReflection&&!diffuseProbe) {
            state.ready=false;state.completedFaces=0;state.nextCaptureFace=0;
            return;
        }
        if(!high&&!waterReflection&&!diffuseProbe&&!VehicleEnvironmentHasConsumers(gPortableShaderProfile,state.viewerOpen,
            !session.vehicleAssets.empty(),!session.weaponAssets.empty()))return;
        if(state.texture!=captureTarget.texture) {
            state.ready=false;state.completedFaces=0;state.nextCaptureFace=0;
        }
        const bool progressive=!waterReflection&&!diffuseProbe&&session.isPlayingGame()&&!state.viewerOpen;
        const auto elapsed=std::chrono::steady_clock::now().time_since_epoch();
        const uint64_t nowMs=uint64_t(std::chrono::duration_cast<
            std::chrono::milliseconds>(elapsed).count());
        if(!waterReflection&&!diffuseProbe&&(!VehicleEnvironmentProbeMoved(state,{eye.x,eye.y,eye.z},nowMs,
            session.isPlayingGame(),progressive)||
            !VehicleEnvironmentCaptureDue(state,nowMs,session.isPlayingGame(),progressive)))return;
        const unsigned firstFace=diffuseProbe?diffuseFace%6u:progressive?state.nextCaptureFace:0u;
        const unsigned endFace=waterReflection||diffuseProbe||progressive?firstFace+1u:6u;
        glPushAttrib(GL_ALL_ATTRIB_BITS);
        glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
        GLint oldProgram=0, oldActive=0, oldClient=0;
        glGetIntegerv(GL_CURRENT_PROGRAM,&oldProgram);
        glGetIntegerv(GL_ACTIVE_TEXTURE,&oldActive);
        glGetIntegerv(GL_CLIENT_ACTIVE_TEXTURE,&oldClient);
        GLint textureUnits=1;
        glGetIntegerv(0x84E2,&textureUnits);
        for(GLint unit=0;unit<textureUnits;++unit) {
            glActiveTexture(GL_TEXTURE0+unit);
            glDisable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D,0);
#ifndef __ANDROID__
            glDisable(GL_TEXTURE_1D);glDisable(GL_TEXTURE_3D);glDisable(GL_TEXTURE_CUBE_MAP);
#endif
        }
        glActiveTexture(GL_TEXTURE0);glClientActiveTexture(GL_TEXTURE0);
        captureTarget.api={glGenFramebuffers,glBindFramebuffer,glFramebufferTexture2D,
            glCheckFramebufferStatus,glDeleteFramebuffers,glGenRenderbuffers,glBindRenderbuffer,
            glRenderbufferStorage,glFramebufferRenderbuffer,glDeleteRenderbuffers};
        if(!captureTarget.begin(state.faceSize,state.diagnostic)) {
            glClientActiveTexture(GLenum(oldClient));glActiveTexture(GLenum(oldActive));
            glPopClientAttrib();glPopAttrib();return;
        }
        if(!progressive||firstFace==0u) {
            const std::array<float,3> origin=diffuseProbe?state.position:std::array<float,3>{eye.x,eye.y,eye.z};
            const bool moved=origin!=state.position;
            state.position=origin;
            if(!waterReflection&&firstFace==0u) {
                if(diffuseProbe||moved)state.irradianceFaces=0;
                VcsUpdateUltraProbeBounds(state,session.archive.nativeWorld());
            }
            state.renderedTriangles=0;
        }
        // # Eligibility does not depend on the cubemap face. Preserve the archive/placement draw order while filtering it once per capture.
        const auto environmentPlacements=VehicleEnvironmentPlacements(
            session.areas,offsets,selected,state.position);
        state.faceSize=captureTarget.faceSize;
        const auto projection=waterReflection?cameraProjection:EnvironmentProjection(std::min(farClip,110.0f));
        glUseProgram(0);
        glDisable(GL_LIGHTING);glDisable(GL_FOG);glDisable(GL_CULL_FACE);
#ifndef __ANDROID__
        glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
#endif
        glDisable(GL_SCISSOR_TEST);glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);
        glDepthMask(GL_TRUE);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        glViewport(0,0,state.faceSize*3,state.faceSize*2);
        glClearColor(sky.state().fog.r,sky.state().fog.g,sky.state().fog.b,1);
        if(!progressive)glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        glMatrixMode(GL_TEXTURE);glPushMatrix();glLoadIdentity();
        glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();glMultMatrixf(projection.data());
        glMatrixMode(GL_MODELVIEW);glPushMatrix();
        for(unsigned face=firstFace;face<endFace;++face) {
            if(progressive) {
                glEnable(GL_SCISSOR_TEST);
                glScissor(int(face%3)*state.faceSize,int(face/3)*state.faceSize,
                    state.faceSize,state.faceSize);
                glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                glDisable(GL_SCISSOR_TEST);
            }
            const auto view=waterReflection?WaterReflectionView(state.cameraView,waterHeight):
                EnvironmentFaceView(face,state.position);
            if(waterReflection)glViewport(0,0,state.faceSize*3,state.faceSize*2);
            else glViewport(int(face%3)*state.faceSize,int(face/3)*state.faceSize,state.faceSize,state.faceSize);
            glLoadIdentity();glMultMatrixf(view.data());
            sky.drawBackground({},100.0f,true);
            glEnable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);glDisable(GL_LIGHTING);glDisable(GL_FOG);
            glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
            std::array<double,16> projectionDouble{}, viewDouble{};
            std::copy(projection.begin(),projection.end(),projectionDouble.begin());
            std::copy(view.begin(),view.end(),viewDouble.begin());
            CViewFrustum frustum;frustum.set(projectionDouble.data(),viewDouble.data());
            for(unsigned phase=0;phase<2;++phase) for(const auto& entry:environmentPlacements[phase]) {
                const size_t area=entry.first,index=entry.second;
                const auto& browser=*session.areas[area];
                const auto& placement=browser.placements()[index];
                const auto found=frame[area].findMesh(placement);
                const auto* mesh=browser.placementModelSwap(index);
                if(!mesh&&found)mesh=found->draw;
                if(!mesh||!frustum.visible(mesh->bounds,placement.matrix))continue;
                glPushMatrix();glMultMatrixf(placement.matrix);
                state.renderedTriangles+=VcsDrawVehicleEnvironmentMesh(*mesh,placement,
                    [&](uint32_t material) {
                        const auto* source=frame[area].resolveTexture(int32_t(material),*mesh,placement);
                        GLuint texture=worldTexture(session,area,source);
                        return texture;
                    }, [&](uint32_t material) {
                        const auto* source = frame[area].resolveTexture(int32_t(material), *mesh, placement);
                        const double seconds = session.active() ?
                            double(session.environment.gameMilliseconds) * 0.001 : double(SDL_GetTicks64()) * 0.001;
                        return WorldUvOffset(source, seconds);
                    },waterReflection?placement.matrix:nullptr,waterHeight);
                glPopMatrix();
            }
            if(waterReflection&&session.active()&&DrawFlags.vehicles&&
                (!DebugRender.enabled || (DebugRender.vehicles && DebugRender.boats && !DebugRender.wheelsOnly)) &&
                !session.environment.cutscene.playing)
                state.renderedTriangles+=VcsDrawReflectedBoats(session.runtime,session.environment,
                    session.archive.nativeWorld(),session.vehicles,session.vehicleAssets,
                    NativeVehiclePalette(session.archive.unpackedBytes(),session.vcs()),
                    sky.state(),frustum,state.position,waterHeight);
            if((high&&!waterReflection)||diffuseProbe)capturePortableUltraProbeFace(state,face);
        }
        glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();glMatrixMode(GL_MODELVIEW);
        glMatrixMode(GL_TEXTURE);glPopMatrix();glMatrixMode(GL_MODELVIEW);
        captureTarget.end();
        glUseProgram(GLuint(oldProgram));
        glClientActiveTexture(GLenum(oldClient));glActiveTexture(GLenum(oldActive));
        glPopClientAttrib();glPopAttrib();
        state.texture=captureTarget.texture;
        state.lastCaptureTimeMs=nowMs;
        state.nextCaptureFace=progressive?endFace%6u:0u;
        state.completedFaces=progressive?std::min(6u,state.completedFaces+1u):6u;
        state.ready=waterReflection||diffuseProbe||state.completedFaces==6u;
        if(!progressive||state.nextCaptureFace==0u)++state.captures;
    }

    void capturePspEnvironment(const std::array<float,3>& cameraForward) {
        pspEnvironmentReady=false;
        if(gPortableShaderProfile!=3)return;
        const auto& corona=sky.nativeFlareRaster(0);
        if(!corona.valid()||corona.width!=64||corona.height!=64)return;
#ifndef __ANDROID__
        const CPs2EnvironmentImageView gpuCorona{corona.rgba.data(), 64, 64};
        std::string gpuError;
        if (pspEnvironmentRenderer.capture(SDL_GL_GetCurrentContext(), SDL_GL_GetProcAddress,
            gpuCorona, PspEnvironmentHeading(cameraForward), pspEnvironmentTexture, gpuError)) {
            pspEnvironmentReady = true;
            return;
        }
#endif
        GLint viewport[4]{};
        glGetIntegerv(GL_VIEWPORT,viewport);
        if(viewport[2]<=0||viewport[3]<=0)return;
        pspFramebufferPixels.resize(size_t(viewport[2])*size_t(viewport[3])*4u);
        GLint packAlignment=0,packRowLength=0,packBuffer=0;
        glGetIntegerv(GL_PACK_ALIGNMENT,&packAlignment);
        glGetIntegerv(GL_PACK_ROW_LENGTH,&packRowLength);
        glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&packBuffer);
        glBindBuffer(GL_PIXEL_PACK_BUFFER,0);
        glPixelStorei(GL_PACK_ALIGNMENT,1);glPixelStorei(GL_PACK_ROW_LENGTH,0);
        glReadPixels(viewport[0],viewport[1],viewport[2],viewport[3],GL_RGBA,GL_UNSIGNED_BYTE,
            pspFramebufferPixels.data());
        glPixelStorei(GL_PACK_ALIGNMENT,packAlignment);glPixelStorei(GL_PACK_ROW_LENGTH,packRowLength);
        glBindBuffer(GL_PIXEL_PACK_BUFFER,GLuint(packBuffer));
        const CPspEnvironmentImageView framebuffer{pspFramebufferPixels.data(),
            viewport[2],viewport[3],size_t(viewport[2])*4u,true,false};
        const CPspEnvironmentImageView coronastar{corona.rgba.data(),64,64,64u*4u,false,false};
        PspEnvironmentPixels pixels{};
        std::string error;
        if(!PspComposeEnvironment(framebuffer,coronastar,
            PspEnvironmentHeading(cameraForward),pixels,error))return;
        GLint activeTexture=0,boundTexture=0;
        glGetIntegerv(GL_ACTIVE_TEXTURE,&activeTexture);glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D,&boundTexture);
        if(!pspEnvironmentTexture) {
            pspEnvironmentTexture=uploadTexture(64,64,pixels.data(),pixels.size());
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        } else {
            glBindTexture(GL_TEXTURE_2D,pspEnvironmentTexture);
            glTexSubImage2D(GL_TEXTURE_2D,0,0,0,64,64,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        }
        glBindTexture(GL_TEXTURE_2D,GLuint(boundTexture));glActiveTexture(GLenum(activeTexture));
        pspEnvironmentReady=pspEnvironmentTexture!=0;
    }

    void capturePs2Environment(const std::array<float,3>& cameraForward) {
        if(gPortableShaderProfile!=2)return;
        ps2EnvironmentReady=false;
        const auto& corona=sky.nativeFlareRaster(0);
        if(!corona.valid()) {
            ps2EnvironmentDiagnostic="The original coronastar raster is unavailable.";
            return;
        }
        const auto coronaPixels=Ps2UploadPixels(corona.rgba.data(),corona.rgba.size(),
            corona.ps2Alpha.data(),corona.ps2Alpha.size(),corona.ps2FiveBitColor);
        const CPs2EnvironmentImageView coronastar{coronaPixels.data(),
            int(corona.width),int(corona.height),size_t(corona.width)*4u,false,false};
#ifndef __ANDROID__
        if(ps2EnvironmentRenderer.capture(SDL_GL_GetCurrentContext(),SDL_GL_GetProcAddress,
            coronastar,Ps2EnvironmentHeading(cameraForward),ps2EnvironmentTexture,
            ps2EnvironmentDiagnostic)) {
            ps2EnvironmentReady=true;
            return;
        }
#endif
        GLint viewport[4]{};
        glGetIntegerv(GL_VIEWPORT,viewport);
        if(viewport[2]<=0||viewport[3]<=0||uint64_t(viewport[2])*uint64_t(viewport[3])>67108864u) {
            ps2EnvironmentDiagnostic="The environment source viewport is invalid.";
            return;
        }
        pspFramebufferPixels.resize(size_t(viewport[2])*size_t(viewport[3])*4u);
        GLint packAlignment=0,packRowLength=0,packBuffer=0;
        GLint packSkipPixels=0,packSkipRows=0;
        glGetIntegerv(GL_PACK_ALIGNMENT,&packAlignment);
        glGetIntegerv(GL_PACK_ROW_LENGTH,&packRowLength);
        glGetIntegerv(GL_PACK_SKIP_PIXELS,&packSkipPixels);
        glGetIntegerv(GL_PACK_SKIP_ROWS,&packSkipRows);
        glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&packBuffer);
        glBindBuffer(GL_PIXEL_PACK_BUFFER,0);
        glPixelStorei(GL_PACK_ALIGNMENT,1);glPixelStorei(GL_PACK_ROW_LENGTH,0);
        glPixelStorei(GL_PACK_SKIP_PIXELS,0);glPixelStorei(GL_PACK_SKIP_ROWS,0);
        glReadPixels(viewport[0],viewport[1],viewport[2],viewport[3],GL_RGBA,GL_UNSIGNED_BYTE,
            pspFramebufferPixels.data());
        const GLenum readError=glGetError();
        glPixelStorei(GL_PACK_ALIGNMENT,packAlignment);glPixelStorei(GL_PACK_ROW_LENGTH,packRowLength);
        glPixelStorei(GL_PACK_SKIP_PIXELS,packSkipPixels);glPixelStorei(GL_PACK_SKIP_ROWS,packSkipRows);
        glBindBuffer(GL_PIXEL_PACK_BUFFER,GLuint(packBuffer));
        if(readError!=GL_NO_ERROR) {
            ps2EnvironmentDiagnostic="The environment framebuffer read failed.";
            return;
        }
        const CPs2EnvironmentImageView framebuffer{pspFramebufferPixels.data(),
            viewport[2],viewport[3],size_t(viewport[2])*4u,true,false};
        Ps2EnvironmentPixels pixels{};
        if(!Ps2ComposeEnvironment(framebuffer,coronastar,
            Ps2EnvironmentHeading(cameraForward),pixels,ps2EnvironmentDiagnostic))return;
        GLint activeTexture=0,boundTexture=0,unpackAlignment=0,unpackRowLength=0,unpackBuffer=0;
        GLint unpackSkipPixels=0,unpackSkipRows=0;
        glGetIntegerv(GL_ACTIVE_TEXTURE,&activeTexture);glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D,&boundTexture);
        glGetIntegerv(GL_UNPACK_ALIGNMENT,&unpackAlignment);
        glGetIntegerv(GL_UNPACK_ROW_LENGTH,&unpackRowLength);
        glGetIntegerv(GL_UNPACK_SKIP_PIXELS,&unpackSkipPixels);
        glGetIntegerv(GL_UNPACK_SKIP_ROWS,&unpackSkipRows);
        glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&unpackBuffer);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
        glPixelStorei(GL_UNPACK_ALIGNMENT,1);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
        glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);glPixelStorei(GL_UNPACK_SKIP_ROWS,0);
        if(!ps2EnvironmentTexture) {
            ps2EnvironmentTexture=uploadTexture(128,128,pixels.data(),pixels.size());
        } else {
            glBindTexture(GL_TEXTURE_2D,ps2EnvironmentTexture);
            glTexSubImage2D(GL_TEXTURE_2D,0,0,0,128,128,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        }
        const GLenum uploadError=glGetError();
        glPixelStorei(GL_UNPACK_ALIGNMENT,unpackAlignment);glPixelStorei(GL_UNPACK_ROW_LENGTH,unpackRowLength);
        glPixelStorei(GL_UNPACK_SKIP_PIXELS,unpackSkipPixels);glPixelStorei(GL_UNPACK_SKIP_ROWS,unpackSkipRows);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER,GLuint(unpackBuffer));
        glBindTexture(GL_TEXTURE_2D,GLuint(boundTexture));glActiveTexture(GLenum(activeTexture));
        ps2EnvironmentReady=ps2EnvironmentTexture!=0&&uploadError==GL_NO_ERROR;
        if(!ps2EnvironmentReady)ps2EnvironmentDiagnostic="The environment texture upload failed.";
    }

    void applyPspLocalLights(GLuint program,const std::array<float,3>* entityPosition=nullptr) {
        if(gPortableShaderProfile!=3)return;
        float modelView[16]{};
        glGetFloatv(GL_MODELVIEW_MATRIX,modelView);
        const auto position=entityPosition?*entityPosition:PspEntityPosition(pspView.data(),modelView);
        const auto lights=PspSelectLocalLights(pspPointLights,position,sky.state().spriteBrightness,
            pspExtraColourActive?&pspExtraDirection:nullptr);
        const char* directionNames[]{"uPspExtraLightEye0","uPspExtraLightEye1"};
        const char* colorNames[]{"uPspExtraLightColor0","uPspExtraLightColor1"};
        for(size_t index=0;index<lights.lights.size();++index) {
            std::array<float,3> direction{};
            for(size_t axis=0;axis<3;++axis)
                direction[axis]=pspView[axis]*lights.lights[index].direction[0]+
                    pspView[4+axis]*lights.lights[index].direction[1]+
                    pspView[8+axis]*lights.lights[index].direction[2];
            glUniform3fv(glGetUniformLocation(program,directionNames[index]),1,direction.data());
            glUniform3fv(glGetUniformLocation(program,colorNames[index]),1,lights.lights[index].color.data());
        }
    }

    void applyPs2LocalLights(GLuint program,const std::array<float,3>* entityPosition=nullptr,uint8_t alpha=255) {
        if(gPortableShaderProfile!=2)return;
        float modelView[16]{};
        glGetFloatv(GL_MODELVIEW_MATRIX,modelView);
        const auto position=entityPosition?*entityPosition:Ps2EntityPosition(pspView.data(),modelView);
        const auto lights=Ps2SelectLocalLights(ps2PointLights,position);
        const char* directionNames[]{"uPs2ExtraLightEye0","uPs2ExtraLightEye1","uPs2ExtraLightEye2"};
        const char* colorNames[]{"uPs2ExtraLightColor0","uPs2ExtraLightColor1","uPs2ExtraLightColor2"};
        for(size_t index=0;index<lights.colors.size();++index) {
            const auto direction=Ps2EyeDirection(pspView.data(),lights.directions[index]);
            const auto color=Ps2LocalLightBytes(lights.colors[index]);
            glUniform3fv(glGetUniformLocation(program,directionNames[index]),1,direction.data());
            glUniform3fv(glGetUniformLocation(program,colorNames[index]),1,color.data());
        }
        const auto& state=sky.state();
        const auto selected=Ps2SelectLighting(
            {state.ambient.r,state.ambient.g,state.ambient.b},
            {state.ambientBlur.r,state.ambientBlur.g,state.ambientBlur.b},
            {state.objectAmbient.r,state.objectAmbient.g,state.objectAmbient.b},
            {state.objectAmbientBlur.r,state.objectAmbientBlur.g,state.objectAmbientBlur.b},
            {state.directional.r,state.directional.g,state.directional.b});
        auto lighting=Ps2EntityLighting(ePs2LightingGame::ViceCityStories,
            {state.ambient.r,state.ambient.g,state.ambient.b},selected,lights.ambientMultiplier);
        lighting.world.multiplier[3]=float(alpha)*Ps2FloatConstant(0x3B808081u);
        glUniform4fv(glGetUniformLocation(program,"uPs2WorldMultiplier"),1,lighting.world.multiplier.data());
        glUniform3fv(glGetUniformLocation(program,"uPs2ActorAmbient"),1,lighting.actorAmbient.data());
        glUniform3fv(glGetUniformLocation(program,"uPs2DirectionalColor"),1,lighting.actorDirectional.data());
    }

    void actor(CHeadMotion headMotion, const CGameModel& asset, const std::vector<CModelPoint>& pose,
        FrameActorTextures& textures, const std::vector<std::array<uint8_t,3>>& palette,
        uint8_t alpha = 255, const CVehicle* vehicle = nullptr,
        const std::array<uint32_t,6>* clothingColors = nullptr,
        eMeshCategory category=eMeshCategory::World,
        const CModelFile* selectedModel = nullptr,
        const std::array<float,3>* entityPosition=nullptr,bool vehicleComponent=false,
        bool heldInHand=false, const RgbaImage* faceOverride=nullptr,
        eTrafficPaint trafficPaint=eTrafficPaint::Original,uint32_t paintClock=0,size_t paintSlot=0,
        const VcsDismemberment::Mesh* severedMesh = nullptr,
        const VcsExtendedPaint::Finish* finish=nullptr) {
        const auto& model = selectedModel ? *selectedModel : asset.model;
        const auto& nativeMaterialColors = model.previewMaterialColors();
        const auto& materialEffects = model.previewMaterialEffects();
        const auto& materialEnvironments=model.previewMaterialEnvironmentNames();
        const auto& uvAnimations=model.previewMaterialUVAnimations();
        const auto& rslUVAnimations=model.previewRslUVAnimations();
        const auto& originalPoints = severedMesh ? severedMesh->points :
            pose.size() == model.previewPoints().size() ? pose : model.previewPoints();
        const auto& points = originalPoints;
        const auto& actorTriangles = severedMesh ? severedMesh->triangles : model.previewTriangles();
        const auto& actorUvs = severedMesh ? severedMesh->texcoords : model.previewTexcoords();
        const auto& actorPrelights = severedMesh ? severedMesh->prelights : model.previewPrelights();
        if (points.empty() || actorTriangles.empty() || alpha == 0) return;
        const auto kind = vehicle || model.modelKind() == eModelKind::VehicleModel ?
            eShaderKind::Vehicle : (model.modelKind() == eModelKind::PedModel ||
            ActorIsSkinnedCutscene(model)) ? eShaderKind::Pedestrian :
            eShaderKind::Generic;
        const bool aeroWorldMaterial=(gPortableShaderProfile==AeroShaderProfile)&&
            kind==eShaderKind::Generic&&model.modelKind()==eModelKind::WorldModel&&
            category==eMeshCategory::World&&!vehicleComponent;
        const auto aeroMaterialKind=aeroWorldMaterial?eShaderKind::World:kind;
        const bool budokaiReflection=gPortableShaderProfile==2&&(!vehicle||!vehicle->charred)&&
            (kind==eShaderKind::Vehicle||vehicleComponent||category==eMeshCategory::Weapons);
        if(category==eMeshCategory::World&&kind==eShaderKind::Pedestrian)
            category=eMeshCategory::Characters;
        if(vehicle)category=eMeshCategory::None;
        if(!vehicle&&!(meshEffects&&meshEffects->enabled(category))) {
            GLfloat projection[16]{},modelView[16]{};
            glGetFloatv(GL_PROJECTION_MATRIX,projection);
            glGetFloatv(GL_MODELVIEW_MATRIX,modelView);
            if(ActorOutsideClip(points,projection,modelView))return;
        }
        glPushMatrix();
        if(meshEffects&&meshEffects->enabled(category))
            deform(category,MeshEffectBounds(model.previewPoints()));
        GLuint program = programs[size_t(kind)];
#ifndef __ANDROID__
        bool tessellatedActor = false;
        GLint previousPatchVertices = 3;
        if (gPortableShaderProfile==AeroShaderProfile &&
            (kind==eShaderKind::Pedestrian||kind==eShaderKind::Vehicle)&&!severedMesh&&
            category!=eMeshCategory::Weapons) {
            GLfloat actorView[16]{};
            glGetFloatv(GL_MODELVIEW_MATRIX,actorView);
            const float distance=std::hypot(actorView[12],actorView[13],actorView[14]);
            if (distance<30.0f) {
                if (!portableTessellationAttempted) {
                    portableTessellationAttempted = true;
                    compilePortableTessellation(portableTessellationProgram,portablePatchParameter);
                }
                tessellatedActor = portableTessellationProgram && portablePatchParameter;
            }
        }
        if (tessellatedActor) {
            program = portableTessellationProgram;
            glGetIntegerv(GL_PATCH_VERTICES,&previousPatchVertices);
            portablePatchParameter(GL_PATCH_VERTICES,3);
        }
#endif
        setProgram(program, sky.state(), kind == eShaderKind::Vehicle, &lightEye,&upEye,rain,
            aeroMaterialKind,aeroWorldMaterial);
        if (gPortableShaderProfile == 4 && kind == eShaderKind::Pedestrian) {
            glUniform1i(glGetUniformLocation(program, "uLightingMode"), 0);
            glUniform1f(glGetUniformLocation(program, "uRimStrength"), DebugGraphics.rimLight ? DebugGraphics.rimStrength : 0.f);
        }
        if(hullWater&&vehicle&&entityPosition&&vehicle->nativeDefinition.domain==eVehicleDomain::Water&&
            !vehicle->craneCarried&&gPortableFrameCelestial.sun>0) {
            float surface=0;
            if(NativeWaterHeight(*hullWater,(*entityPosition)[0],(*entityPosition)[1],surface))
                glUniform3f(glGetUniformLocation(program,"uUltraHullLight"),surface,hullWaterTime,gPortableFrameCelestial.sun);
        }
#ifndef __ANDROID__
        if (tessellatedActor) {
            glUniform1f(glGetUniformLocation(program,"uTessellationLevel"),6.0f);
            glUniform1i(glGetUniformLocation(program,"uCharacterTessellation"),kind==eShaderKind::Vehicle?2:1);
            GLint patchViewport[4]{};glGetIntegerv(GL_VIEWPORT,patchViewport);
            glUniform2f(glGetUniformLocation(program,"uTessellationViewport"),float(patchViewport[2]),float(patchViewport[3]));
            glUniform1f(glGetUniformLocation(program,"uTessellationWorldPerEye"),
                1.f/std::max(.000001f,std::hypot(pspView[0],pspView[1],pspView[2])));
            glUniform1i(glGetUniformLocation(program,"uDisplacementEnabled"),0);
        }
#endif
        glUniform1i(glGetUniformLocation(program,"uPs2BudokaiReflection"),budokaiReflection?1:0);
        applyPspLocalLights(program,entityPosition);
        applyPs2LocalLights(program,entityPosition,alpha);
        glUniform1f(glGetUniformLocation(program,"uPspEnvironmentStrength"),pspEnvironmentStrength);
        if(vehicleEnvironment) {
            const auto basis=EnvironmentEyeToWorld(vehicleEnvironment->cameraView.data());
            const char* names[]{"uEnvironmentViewRight","uEnvironmentViewUp","uEnvironmentViewBack"};
            for(size_t axis=0;axis<3;++axis)
                glUniform3fv(glGetUniformLocation(program,names[axis]),1,basis[axis].data());
            glUniform1f(glGetUniformLocation(program,"uEnvironmentFaceSize"),float(vehicleEnvironment->faceSize));
        }
        glEnable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(gPortableShaderProfile==3?GL_GEQUAL:GL_GREATER,
            gPortableShaderProfile==3?float(pspActorAlphaReference)/255.0f:.02f);
        ApplyDebugFaceSettings();
        float pspModelSlopeScale=0.0008f;
        if(gPortableShaderProfile==3) {
            float projection[16]{};
            glGetFloatv(GL_PROJECTION_MATRIX,projection);
            pspModelSlopeScale=PspTextureCameraFactor(projection[0]);
        }
        const bool nativeVehicleMaterials=VcsRetailModelTextures::usesNativeVehicleMaterials(model);
        std::vector<const RgbaImage*> materialImages(model.previewMaterialTextureNames().size(),nullptr);
        std::vector<const RgbaImage*> materialNormalImages(materialImages.size(),nullptr);
        std::vector<const RgbaImage*> materialMicroNormalImages(materialImages.size(),nullptr);
        std::vector<eAeroCharacterMaterial> characterMaterials(materialImages.size(),
            eAeroCharacterMaterial::Unknown);
        const bool objectMaps=(gPortableShaderProfile==AeroShaderProfile)&&
            kind!=eShaderKind::Pedestrian&&category!=eMeshCategory::Weapons;
        const bool actorNormalMaps=objectMaps||(gPortableShaderProfile==AeroShaderProfile&&
            kind==eShaderKind::Pedestrian);
        std::vector<const RgbaImage*> materialBumpImages(materialImages.size(),nullptr);
        const VcsActorTextureNames::ImageLookup imageLookup(
            asset.textureNames, asset.images.size(), materialImages.size());
        std::vector<size_t> diffuseTextureSlots;
        for (size_t image=0; image<asset.images.size(); ++image) {
            if (image>=asset.textureNames.size() ||
                ActorDiffuseTextureAllowed(asset.textureNames[image],objectMaps||kind==eShaderKind::Pedestrian))
                diffuseTextureSlots.push_back(image);
        }
        for (size_t material = 0; material < materialImages.size(); ++material) {
            const auto name = VcsActorTextureNames::normalize(nativeVehicleMaterials ? VcsRetailModelTextures::materialName(model,material) :
                MaterialTextureName(model,material));
            if (actorNormalMaps) characterMaterials[material]=AeroCharacterMaterial(name);
            if (nativeVehicleMaterials && name.empty()) continue;
            size_t image = imageLookup.find(name);
            if (!nativeVehicleMaterials && image == SIZE_MAX && (name.empty() || name.front() == '<' ||
                name.rfind("texture", 0) == 0 || name.rfind("material", 0) == 0) &&
                material < diffuseTextureSlots.size()) image = diffuseTextureSlots[material];
            if (image != SIZE_MAX && image < asset.textureNames.size() &&
                !ActorDiffuseTextureAllowed(asset.textureNames[image],objectMaps||kind==eShaderKind::Pedestrian))
                image = SIZE_MAX;
            if (image != SIZE_MAX) {
                materialImages[material] = &asset.images[image];
                if (actorNormalMaps) {
                    if(characterMaterials[material]==eAeroCharacterMaterial::Unknown&&image<asset.textureNames.size())
                        characterMaterials[material]=AeroCharacterMaterial(asset.textureNames[image]);
                    const size_t height=ActorBumpTextureIndex(asset.textureNames,image);
                    if(height<asset.images.size())materialBumpImages[material]=&asset.images[height];
                    const size_t normal=ActorNormalTextureIndex(asset.textureNames,image);
                    if (normal < asset.images.size()) materialNormalImages[material]=&asset.images[normal];
                    const size_t micro=ActorMicroNormalTextureIndex(asset.textureNames,image);
                    if (micro < asset.images.size()) materialMicroNormalImages[material]=&asset.images[micro];
                }
            }
        }
        if (faceOverride && materialImages.size() == 2) {
            materialImages[1] = faceOverride;
            materialNormalImages[1] = nullptr;
        }
        std::vector<const RgbaImage*> materialEnvironmentImages(materialImages.size(),nullptr);
        for(size_t material=0;material<materialEnvironmentImages.size()&&material<materialEnvironments.size();++material) {
            if(material>=materialEffects.size()||!(materialEffects[material]>0.0f)||(vehicle&&vehicle->charred))continue;
            const std::string name=VcsActorTextureNames::normalize(materialEnvironments[material]);
            if(name.empty())continue;
            const size_t image=imageLookup.find(name);
            if(image!=SIZE_MAX)materialEnvironmentImages[material]=&asset.images[image];
        }
        std::set<std::string> damagedParts;
        if(vehicle)
            for (const auto& triangle : actorTriangles)
                if (triangle.damagedPart) damagedParts.insert(triangle.vehiclePart);
        const auto& definition = vehicle ? vehicle->nativeDefinition : asset.vehicleDefinition;
        const auto paintMaterial=[&](uint32_t material,uint32_t rgba) {
            const int paint=TrafficMaterialPaintSlot(definition,material,rgba);
            if(paint>=0||trafficPaint!=eTrafficPaint::Original||material<definition.materialPaintSlots.size())return paint;
            const uint32_t rgb=rgba&0xFFFFFFu;
            if(rgb==0x0000FF3Cu||rgb==0x00FF00FFu)return 0;
            if(rgb==0x00AF00FFu||rgb==0x0000FFFFu)return 1;
            return -1;
        };
        auto materialColor = [&](uint32_t material) {
            if (severedMesh && material == VcsDismemberment::CapMaterial) return uint32_t(0xFF100C70u);
            uint32_t color = !selectedModel && material < asset.materialColors.size() ? asset.materialColors[material] :
                material < nativeMaterialColors.size() ? nativeMaterialColors[material] : 0xFFFFFFFFu;
            if (clothingColors) {
                color = NativePedMaterialColor(color,*clothingColors);
            }
            const int paint=paintMaterial(material,color);
            if (vehicle && paint >= 0) {
                const int selected = paint == 0 ? vehicle->primaryColor : vehicle->secondaryColor;
                std::array<uint8_t,3> rgb{};
                bool valid = false;
                if(trafficPaint!=eTrafficPaint::Original) {
                    rgb=TrafficPaintColor(trafficPaint,paintClock+(paint==1?1200u:0u),paintSlot);
                    valid=true;
                } else if (finish && paint < 2) {
                    rgb=finish->channel(paint); valid=true;
                } else if (definition.vcsModelLayout && selected < 0 && definition.colors.empty()) {
                    rgb=VcsVehiclePaint::defaultDarkColor; valid=true;
                } else if (definition.vcsModelLayout && selected >= 240 && selected < 256) {
                    rgb = definition.customPaintColors[size_t(selected-240)]; valid = true;
                } else if (selected >= 0 && size_t(selected) < palette.size()) {
                    rgb = palette[size_t(selected)]; valid = true;
                }
                if (valid) color = (color & 0xFF000000u) | uint32_t(rgb[0]) |
                    (uint32_t(rgb[1])<<8) | (uint32_t(rgb[2])<<16);
            }
            if(vehicle&&vehicle->charred)color=(color&0xFF000000u)|0x00303030u;
            return color;
        };
        const bool spatialEffects=meshEffects&&meshEffects->spatial(category);
        const auto spatialBounds=spatialEffects?MeshEffectBounds(points):std::array<float,6>{};
        const auto poseActorPoint=[&](CModelPoint point,const CModelTriangle& triangle) {
        if (vehicle) {
            if (triangle.vehicleWheel) {
                const bool left=triangle.vehiclePivot.x<definition.previewRoot[12];
                const auto tyre=VehicleTyreIndex(definition.twoWheels(),triangle.vehicleFrontWheel,left);
                point = AnimateVehicleWheel(point, triangle.vehiclePivot,
                    triangle.vehicleFrontWheel ? vehicle->wheelRotation : vehicle->rearWheelRotation,
                    VehicleWheelSteer(vehicle->originalDrivingSettings.mode,definition,
                        triangle.vehicleFrontWheel,triangle.vehiclePivot.x,
                        vehicle->steeringAngle,vehicle->handbrake,vehicle->speed),vehicle->tyreStatus[tyre],
                    definition.twoWheels(),triangle.vehicleFrontWheel);
                for (size_t wheel = 0; wheel < definition.wheels.size() && wheel < 4; ++wheel) {
                    const auto& pivot = definition.wheels[wheel].previewPivot;
                    if (std::abs(pivot[0]-triangle.vehiclePivot.x)+std::abs(pivot[1]-triangle.vehiclePivot.y)+
                        std::abs(pivot[2]-triangle.vehiclePivot.z) < .0001f)
                        point.z += vehicle->wheelPositions[wheel] - definition.wheels[wheel].nativeZ;
                }
            }
            point = AnimateVehiclePanel(point, triangle.vehiclePivot, triangle.vehiclePart,
                vehicle->doorOpenRatios, vehicle->bonnetOpenRatio, vehicle->bootOpenRatio);
            if (definition.hasNativeForklift)
                point = AnimateForklift(point, triangle.vehiclePart,
                    definition.forkliftPart, vehicle->forklift);
            point = AnimateAircraftRotor(point, triangle.vehiclePivot,
                triangle.vehiclePart, vehicle->rotorAngle, AircraftRotorFacesForward(definition));
        }
            if(spatialEffects)point=MeshEffectVertex(
                *meshEffects,category,spatialBounds,meshTime,0,point);
            return point;
        };
        const auto visibleActorTriangle=[&](const CModelTriangle& triangle) {
            if(!vehicle)return !triangle.damagedPart;
            if(DebugRender.enabled && DebugRender.wheelsOnly && !triangle.vehicleWheel)return false;
            if(vehicle->explicitComponents&&
                !VehicleExtraVisible(triangle.vehicleExtraIndex,vehicle->components))return false;
            if(vehicle->charred&&triangle.vehicleWheel)return false;
            if(triangle.vehicleWheel) {
                const size_t tyre=VehicleTyreIndex(definition.twoWheels(),
                    triangle.vehicleFrontWheel,triangle.vehiclePivot.x<definition.previewRoot[12]);
                if(vehicle->tyreStatus[tyre]==VcsVehicleTyres::Missing)return false;
            }
            if(!VehiclePartVisible(triangle.vehiclePart,triangle.damagedPart,
                damagedParts.count(triangle.vehiclePart)!=0,vehicle->visiblyDamaged,
                vehicle->doorDamage,&vehicle->panelDamage))return false;
            return !(asset.sharedWheel&&definition.hasNativeSuspension&&triangle.vehicleWheel&&
                definition.domain!=eVehicleDomain::Water);
        };
        const bool highSelfShadow=gPortableShaderProfile==AeroShaderProfile;
        const bool selfShadowGeometry=highSelfShadow?
            !vehicleComponent&&(category==eMeshCategory::Weapons?heldInHand:
                kind==eShaderKind::Pedestrian||kind==eShaderKind::Vehicle||
                category==eMeshCategory::Characters):
            kind==eShaderKind::Pedestrian;
        const bool scenePose=highSelfShadow&&model.modelKind()==eModelKind::CutsceneModel;
        GLfloat selfShadowModelView[16]{};
        if((gPortableShaderProfile==AeroShaderProfile)&&selfShadowGeometry)
            glGetFloatv(GL_MODELVIEW_MATRIX,selfShadowModelView);
        const float selfShadowDistance=std::hypot(selfShadowModelView[12],selfShadowModelView[13],selfShadowModelView[14]);
        if(headMotion.localPlayer)playerSelfShadowSeen=true;
        const unsigned selfShadowLimit=playerSelfShadowSeen?actorShadowBudget:actorShadowBudget-1;
        if((gPortableShaderProfile==AeroShaderProfile)&&selfShadowGeometry&&(highSelfShadow||!spatialEffects)&&
            alpha>=128&&(highSelfShadow||gPortableShadowReady)&&shadowProgram&&(scenePose||selfShadowDistance<=50.0f)&&
            (highSelfShadow||actorShadowCount<selfShadowLimit)) {
            std::map<uint32_t,std::vector<const CModelTriangle*>> shadowBatches;
            std::vector<CModelPoint> shadowBounds(2);
            shadowBounds[0].x=shadowBounds[0].y=shadowBounds[0].z=std::numeric_limits<float>::infinity();
            shadowBounds[1].x=shadowBounds[1].y=shadowBounds[1].z=-std::numeric_limits<float>::infinity();

            for(const auto& triangle:actorTriangles) {
                if(!visibleActorTriangle(triangle)||triangle.a>=points.size()||triangle.b>=points.size()||
                    triangle.c>=points.size())continue;
                if(highSelfShadow) {
                    const unsigned materialAlpha=materialColor(triangle.materialIndex)>>24;
                    if((vehicle&&vehicle->charred&&materialAlpha<255)||materialAlpha*alpha<=32512u)continue;
                }
                shadowBatches[triangle.materialIndex].push_back(&triangle);
                for(const auto index:{triangle.a,triangle.b,triangle.c}) {
                    const auto point=poseActorPoint(points[index],triangle);
                    if(!std::isfinite(point.x)||!std::isfinite(point.y)||!std::isfinite(point.z))continue;
                    shadowBounds[0].x=std::min(shadowBounds[0].x,point.x);
                    shadowBounds[0].y=std::min(shadowBounds[0].y,point.y);
                    shadowBounds[0].z=std::min(shadowBounds[0].z,point.z);
                    shadowBounds[1].x=std::max(shadowBounds[1].x,point.x);
                    shadowBounds[1].y=std::max(shadowBounds[1].y,point.y);
                    shadowBounds[1].z=std::max(shadowBounds[1].z,point.z);
                }
            }
            const auto& actorSky=sky.state();
            const float directionalEnergy=gPortableNightLight.active?
                .2126f*gPortableNightLight.direct[0]+.7152f*gPortableNightLight.direct[1]+.0722f*gPortableNightLight.direct[2]:
                gPortableFrameCelestial.sun*(.2126f*actorSky.directional.r+.7152f*actorSky.directional.g+.0722f*actorSky.directional.b);
            CAeroActorShadowLight actorLight(shadowBounds,selfShadowModelView,lightEye,
                highSelfShadow?directionalEnergy:1.0f,!highSelfShadow||!gPortableActorInterior);
            // # CUT animation carries each actor's translation in the posed vertices.
            const bool inRange=!scenePose||(actorLight.boundsValid&&
                std::hypot(actorLight.center[0],actorLight.center[1],actorLight.center[2])<=50.0f);
            if(highSelfShadow&&inRange) {
                for(int index=0;index<gPortableEmissionPointCount;++index) {
                    const unsigned offset=unsigned(index)*3;
                    actorLight.consider({gPortableEmissionPointPosition[offset],gPortableEmissionPointPosition[offset+1],
                        gPortableEmissionPointPosition[offset+2]},
                        {gPortableEmissionPointColor[offset],gPortableEmissionPointColor[offset+1],gPortableEmissionPointColor[offset+2]},
                        gPortableEmissionPointEyeRange[index],
                        {gPortableEmissionPointDirection[offset],gPortableEmissionPointDirection[offset+1],gPortableEmissionPointDirection[offset+2]},
                        gPortableEmissionPointCutoff[index]);
                }
                if(UltraClusterBuffer.hasLights())for(const auto& light:UltraClusterBuffer.eyeLights())
                    actorLight.consider(light.position,light.color,light.radius,light.direction,
                        light.directional?light.coneCosine:-1.0f);
            }
            if(inRange&&!shadowBatches.empty()&&actorLight.valid&&actorShadow.render(shadowBounds,actorLight.direction,shadowProgram,
                SDL_GL_GetCurrentContext(),[&]() {
                    const GLint textured=glGetUniformLocation(shadowProgram,"uUseTexture");
                    for(const auto& entry:shadowBatches) {
                        const float opacity=float(uint8_t(materialColor(entry.first)>>24))*float(alpha)/(255.0f*255.0f);
                        if(opacity<=.5f)continue;
                        const auto* image=entry.first<materialImages.size()?materialImages[entry.first]:nullptr;
                        const GLuint texture=vehicle&&vehicle->charred&&charredVehicleTexture?
                            charredVehicleTexture:image?textures.get(*image):0;
                        glBindTexture(GL_TEXTURE_2D,texture?texture:whiteTexture);
                        glUniform1i(textured,texture?1:0);
                        glColor4f(1,1,1,opacity);
                        glBegin(GL_TRIANGLES);
                        for(const auto* triangle:entry.second) {
                            bool finite=true;
                            for(const auto index:{triangle->a,triangle->b,triangle->c}) {
                                const auto& point=points[index];
                                finite=finite&&std::isfinite(point.x)&&std::isfinite(point.y)&&std::isfinite(point.z);
                            }
                            if(!finite)continue;
                            for(const auto index:{triangle->a,triangle->b,triangle->c}) {
                                const auto uv=index<actorUvs.size()?actorUvs[index]:CModelTexcoord{};
                                const auto point=poseActorPoint(points[index],*triangle);
                                float u=std::isfinite(uv.u)?uv.u:0.0f;
                                float v=std::isfinite(uv.v)?uv.v:0.0f;
                                if(entry.first<rslUVAnimations.size()&&rslUVAnimations[entry.first].animated()) {
                                    const auto animated=rslUVAnimations[entry.first].transform(u,v,meshTime);
                                    u=animated[0];v=animated[1];
                                } else if(entry.first<uvAnimations.size()) {
                                    const auto animated=uvAnimations[entry.first].transform(u,v,meshTime);
                                    u=animated[0];v=animated[1];
                                }
                                glTexCoord2f(u,v);
                                glVertex3f(point.x,point.y,point.z);
                            }
                        }
                        glEnd();
                    }
                },false,highSelfShadow?512:256,actorLight.local?&actorLight.position:nullptr)) {
                ++actorShadowCount;
                glUniformMatrix4fv(glGetUniformLocation(program,"uActorShadowMatrix"),1,GL_FALSE,actorShadow.matrix().data());
                glUniform1i(glGetUniformLocation(program,"uActorShadowMap"),3);
                glUniform1i(glGetUniformLocation(program,"uActorShadowEnabled"),1);
                glUniform1f(glGetUniformLocation(program,"uActorShadowTexel"),actorShadow.texel());
                glUniform1i(glGetUniformLocation(program,"uActorLocalShadowMap"),3);
                glUniform4f(glGetUniformLocation(program,"uActorLocalShadowLight"),
                    actorLight.position[0],actorLight.position[1],actorLight.position[2],actorLight.local?actorShadow.texel():0.0f);
                if(actorLight.local)glUniformMatrix4fv(glGetUniformLocation(program,"uActorLocalShadowMatrix"),1,GL_FALSE,
                    actorShadow.eyeMatrix().data());
                glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_2D,actorShadow.texture());
                glActiveTexture(GL_TEXTURE0);
            }
        }
        if(UltraTemporalRecording) {
            GLfloat temporalModelView[16]{};glGetFloatv(GL_MODELVIEW_MATRIX,temporalModelView);
            UltraTemporalObjects.start(TemporalObjectIdentity(&model,vehicle,headMotion.identity,
                headMotion.localPlayer,paintSlot),model.previewPoints().data(),temporalModelView,
                UltraTemporalCamera.projection,actorTriangles.size()*3);
        }
        GLuint temporalTexture=0;
        int temporalMaterial=0;
#ifndef __ANDROID__
        Batch batch(tessellatedActor ? GL_PATCHES : GL_TRIANGLES);
#else
        Batch batch;
#endif
        for (unsigned pass = 0; pass < 2; ++pass) {
            if (pass) {glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);}
            else glDisable(GL_BLEND);
            glDepthMask(pass ? GL_FALSE : GL_TRUE);
            uint32_t lastMaterial = UINT32_MAX - 1;
            float lastPspSlope = -2.0f;
            bool lastPspPrelit = false;
            std::array<float,4> color{1,1,1,1};
            for (const auto& triangle : actorTriangles) {
                if (triangle.a >= points.size() || triangle.b >= points.size() || triangle.c >= points.size()) continue;
                const auto rgba = materialColor(triangle.materialIndex);
                if(vehicle&&vehicle->charred&&uint8_t(rgba>>24)<255)continue;
                const float opacity = float(uint8_t(rgba >> 24)) / 255 * float(alpha) / 255;
                if ((opacity < .999f) != (pass == 1) || opacity <= 0) continue;
                bool finite = true;
                for (auto index : {triangle.a, triangle.b, triangle.c}) {
                    const auto& point = points[index];
                    if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z)) finite = false;
                }
                if (!finite) continue;
                if(!visibleActorTriangle(triangle))continue;
                const auto& prelitPoints=severedMesh?points:model.previewPoints();
                const bool pspPrelit=triangle.a<prelitPoints.size()&&
                    !prelitPoints[triangle.a].hasNormal;
                if (triangle.materialIndex != lastMaterial || 
                    (gPortableShaderProfile==3&&(triangle.pspTextureLodSlope!=lastPspSlope||pspPrelit!=lastPspPrelit))||
                    ((gPortableShaderProfile==2)&&pspPrelit!=lastPspPrelit)) {
                    batch.flush(); lastMaterial = triangle.materialIndex;
                    lastPspSlope=triangle.pspTextureLodSlope;
                    lastPspPrelit=pspPrelit;
                    if(gPortableShaderProfile==2)
                        glUniform1i(glGetUniformLocation(program,"uPs2PrelitModel"),pspPrelit?1:0);
                    const uint32_t originalColor=!selectedModel&&lastMaterial<asset.materialColors.size()?
                        asset.materialColors[lastMaterial]:lastMaterial<nativeMaterialColors.size()?
                        nativeMaterialColors[lastMaterial]:0xFFFFFFFFu;
                    const bool chromePaint=vehicle&&!vehicle->charred&&trafficPaint==eTrafficPaint::Chrome&&
                        paintMaterial(lastMaterial,originalColor)>=0;
                    const bool authoredChrome = lastMaterial < materialEnvironments.size() &&
                        materialEnvironments[lastMaterial] == "chromeenv";
                    float materialEffect=((vehicle&&vehicle->charred)||
                        (authoredChrome&&(lastMaterial>=materialEnvironmentImages.size()||
                            !materialEnvironmentImages[lastMaterial])))?0.0f:chromePaint?1.0f:
                        lastMaterial<materialEffects.size()?materialEffects[lastMaterial]:0.0f;
                    const auto* image=lastMaterial<materialImages.size()?materialImages[lastMaterial]:nullptr;
                    const auto* environmentImage=lastMaterial<materialEnvironmentImages.size()?
                        materialEnvironmentImages[lastMaterial]:nullptr;
                    const GLuint authoredEnvironment=environmentImage?textures.get(*environmentImage):0;
                    const bool charredTexture=vehicle&&vehicle->charred&&charredVehicleTexture;
                    const auto* normalImage=actorNormalMaps && lastMaterial<materialNormalImages.size() ?
                        materialNormalImages[lastMaterial] : nullptr;
                    GLuint normalTexture=!objectMaps&&normalImage?textures.get(*normalImage):0;
                    const GLuint texture=charredTexture?charredVehicleTexture:image?textures.get(*image):0;
                    const RgbaImage* boundImage=charredTexture?&charredVehicleImage:image;
                    bindTexture(program,texture,whiteTexture,boundImage);
                    const int ultraCharacter=actorNormalMaps&&lastMaterial<characterMaterials.size()?int(characterMaterials[lastMaterial]):0;
                    const bool paintSurface=(kind==eShaderKind::Vehicle||vehicleComponent)&&
                        !(vehicle&&vehicle->charred)&&!authoredChrome&&paintMaterial(lastMaterial,originalColor)>=0;
                    const int ultraMaterial=gPortableShaderProfile==AeroShaderProfile?
                        int(UltraMaterialClass(MaterialTextureName(model,lastMaterial),ultraCharacter,paintSurface,false)):0;
                    glUniform1i(glGetUniformLocation(program,"uUltraMaterialClass"),ultraMaterial);
                    temporalTexture=texture;temporalMaterial=ultraMaterial;
                    if (actorNormalMaps) {
                        const auto characterMaterial=lastMaterial<characterMaterials.size()?characterMaterials[lastMaterial]:
                            eAeroCharacterMaterial::Unknown;
                        const auto* microImage=lastMaterial<materialMicroNormalImages.size()?
                            materialMicroNormalImages[lastMaterial]:nullptr;
                        const GLuint microTexture=microImage?textures.get(*microImage):0;
                        glActiveTexture(GL_TEXTURE4);
                        if(objectMaps&&boundImage&&texture){
                            const auto* bump=lastMaterial<materialBumpImages.size()?materialBumpImages[lastMaterial]:nullptr;
                            normalTexture=surfaceNormals.bind(texture,*boundImage,nullptr,normalImage,bump);
                        }
                        glBindTexture(GL_TEXTURE_2D,normalTexture);
                        glUniform1i(glGetUniformLocation(program,"uAeroObjectNormal"),objectMaps&&normalTexture?1:0);
                        if(objectMaps&&boundImage) {
                            glUniform2f(glGetUniformLocation(program,"uAeroObjectTexel"),1.f/boundImage->width,1.f/boundImage->height);
                            const bool vehicleSurface=kind==eShaderKind::Vehicle||vehicleComponent;
                            const auto name=MaterialTextureName(model,lastMaterial);
                            const float depth=vehicleSurface&&gPortableShaderProfile==AeroShaderProfile&&
                                SurfacePomEligible(name,materialEffect,environmentImage!=nullptr||authoredChrome)?.007f:0.f;
                            glUniform1f(glGetUniformLocation(program,"uAeroObjectPom"),depth);
                            if(depth>0)glUniform1f(glGetUniformLocation(program,"uAeroWorldPerEye"),1.f/std::max(.000001f,std::hypot(pspView[0],pspView[1],pspView[2])));
                        }
                        glActiveTexture(GL_TEXTURE5);
                        glBindTexture(GL_TEXTURE_2D,microTexture);
                        glActiveTexture(GL_TEXTURE0);
                        glUniform1i(glGetUniformLocation(program,"uAeroCharacterMaterial"),int(characterMaterial));
                        glUniform1i(glGetUniformLocation(program,"uHasNormalMap"),texture && normalTexture ? 1 : 0);
                        glUniform1i(glGetUniformLocation(program,"uAeroHasMicroNormal"),texture && microTexture ? 1 : 0);
                    }
                    if(gPortableShaderProfile==3) {
                        glUniform1i(glGetUniformLocation(program,"uPspPrelitModel"),pspPrelit?1:0);
                        const bool slope=lastPspSlope>=0.0f&&boundImage;
                        glUniform1i(glGetUniformLocation(program,"uPspTextureLodMode"),slope?2:0);
                        glUniform1f(glGetUniformLocation(program,"uPspTextureLodSlope"),
                            slope?PspModelTextureLodSlope(lastPspSlope,
                                float(boundImage->width),pspModelSlopeScale):1.0f);
                    }
                    glUniform1f(glGetUniformLocation(program,"uNativeMaterialEffect"),materialEffect);
                    const auto reflection=VcsSelectVehicleReflectionMaterial(gPortableShaderProfile,
                        kind==eShaderKind::Vehicle||vehicleComponent,
                        category==eMeshCategory::Weapons,vehicle&&vehicle->charred,materialEffect,
                        authoredEnvironment,
                        ps2EnvironmentReady?ps2EnvironmentTexture:0,
                        pspEnvironmentReady?pspEnvironmentTexture:0,vehicleEnvironment,false,authoredChrome);
                    const GLuint environmentTexture=reflection.texture;
                    const bool pspEnvironment=gPortableShaderProfile==3&&materialEffect>0.0f&&
                        pspEnvironmentReady&&!authoredChrome;
                    glUniform1i(glGetUniformLocation(program,"uPs2BudokaiReflection"),reflection.budokai?1:0);
                    const bool nativeEnvironment=environmentTexture!=0&&materialEffect>0.0f;
                    if(gPortableShaderProfile==3) {
                        glUniform2f(glGetUniformLocation(program,"uPspEnvironmentSize"),
                            pspEnvironment?64.0f:environmentImage?float(environmentImage->width):0.0f,
                            pspEnvironment?64.0f:environmentImage?float(environmentImage->height):0.0f);
                    }
                    glUniform1i(glGetUniformLocation(program,"uDualTextureMode"),reflection.mode);
                    glUniform1f(glGetUniformLocation(program,"uDualTextureStrength"),materialEffect);
                    if(gPortableShaderProfile==2)
                        glUniform1f(glGetUniformLocation(program,"uPs2EnvironmentCoefficient"),
                            float(Ps2EnvironmentCoefficient(materialEffect,
                                1.0f,
                                ePs2LightingGame::ViceCityStories)));
                    glActiveTexture(GL_TEXTURE1);
                    glBindTexture(GL_TEXTURE_2D,nativeEnvironment?environmentTexture:0);
                    glActiveTexture(GL_TEXTURE0);
                    const GLint emissionLocation=glGetUniformLocation(program,"uEmissiveStrength");
                    if(emissionLocation>=0) {
                        const auto materialName=lastMaterial<model.previewMaterialTextureNames().size()?
                            model.previewMaterialTextureNames()[lastMaterial]:std::string();
                        glUniform1f(emissionLocation,(!vehicle||!vehicle->charred)&&
                            AeroMaterialHasAuthoredGlow(materialName)?.85f:0.0f);
                    }
                    color = {float(uint8_t(rgba))/255, float(uint8_t(rgba>>8))/255,
                        float(uint8_t(rgba>>16))/255, opacity};
                }
                unsigned temporalCorner=0;
                for (auto index : {triangle.a, triangle.b, triangle.c}) {
                    const auto point=poseActorPoint(points[index],triangle);
                    const auto uv = index < actorUvs.size() ? actorUvs[index] : CModelTexcoord{};
                    float animatedU=std::isfinite(uv.u)?uv.u:0.0f;
                    float animatedV=std::isfinite(uv.v)?uv.v:0.0f;
                    if(triangle.materialIndex<rslUVAnimations.size() &&
                       rslUVAnimations[triangle.materialIndex].animated()) {
                        const auto animated=rslUVAnimations[triangle.materialIndex].transform(
                            animatedU,animatedV,meshTime);
                        animatedU=animated[0];animatedV=animated[1];
                    } else if(triangle.materialIndex<uvAnimations.size()) {
                        const auto animated=uvAnimations[triangle.materialIndex].transform(
                            animatedU,animatedV,meshTime);
                        animatedU=animated[0];animatedV=animated[1];
                    }
                    auto vertexColor=color;
                    if(gPortableShaderProfile==3&&index<actorPrelights.size()&&
                        actorPrelights[index].valid) {
                        const auto& prelight=actorPrelights[index];
                        vertexColor={float(prelight.red)/255.0f,float(prelight.green)/255.0f,
                            float(prelight.blue)/255.0f,float(prelight.alpha)/255.0f*float(alpha)/255.0f};
                    }
                    if((gPortableShaderProfile==2)&&pspPrelit&&
                        index<actorPrelights.size()&&actorPrelights[index].valid) {
                        const auto prelight=Ps2ModelPrelightColor(actorPrelights[index]);
                        vertexColor={prelight[0]/255.0f,prelight[1]/255.0f,prelight[2]/255.0f,
                            prelight[3]/255.0f};
                    }
                    const bool nativeNormal=(gPortableShaderProfile==2)&&point.hasPs2Normal;
                    batch.add({animatedU,animatedV,
                        vertexColor[0],vertexColor[1],vertexColor[2],vertexColor[3],
                        point.x,point.y,point.z,nativeNormal?point.ps2Nx:point.nx,
                        nativeNormal?point.ps2Ny:point.ny,nativeNormal?point.ps2Nz:point.nz});
                    if(UltraTemporalRecording&&pass==0)
                        UltraTemporalObjects.vertex(size_t(&triangle-actorTriangles.data())*3+temporalCorner,
                            {point.x,point.y,point.z},{animatedU,animatedV},opacity,temporalTexture,temporalMaterial);
                    ++temporalCorner;
                }
            }
            batch.flush();
        }
        if(UltraTemporalRecording)UltraTemporalObjects.finish();
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D,0);
        if (actorNormalMaps) {
            glActiveTexture(GL_TEXTURE4);
            glBindTexture(GL_TEXTURE_2D,0);
            glActiveTexture(GL_TEXTURE5);
            glBindTexture(GL_TEXTURE_2D,0);
            glUniform1i(glGetUniformLocation(program,"uHasNormalMap"),0);
            glUniform1i(glGetUniformLocation(program,"uAeroHasMicroNormal"),0);
            glUniform1i(glGetUniformLocation(program,"uAeroCharacterMaterial"),0);
        }
        glActiveTexture(GL_TEXTURE0);
#ifndef __ANDROID__
        if (tessellatedActor) {
            glUniform1i(glGetUniformLocation(program,"uCharacterTessellation"),0);
            portablePatchParameter(GL_PATCH_VERTICES,previousPatchVertices);
        }
#endif
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        if(headModelsAreVcs&&category==eMeshCategory::Weapons&&!vehicle&&!spatialEffects) {
            const GLuint nativeMap=gPortableShaderProfile==3&&pspEnvironmentReady?pspEnvironmentTexture:
                gPortableShaderProfile==2&&ps2EnvironmentReady?ps2EnvironmentTexture:0;
            weaponFinish.draw(model,VcsWeaponFinishDraw::lighting(sky.state(),pspView.data(),alpha,
                nativeMap,vehicleEnvironment));
        }
        if(showActorBounds&&(vehicle||category!=eMeshCategory::None)) {
            glUseProgram(0);
            glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT|GL_DEPTH_BUFFER_BIT);
            glDisable(GL_TEXTURE_2D);glDisable(GL_ALPHA_TEST);glDepthMask(GL_FALSE);
            const auto bounds=MeshEffectBounds(points);
            drawBoundingBox({bounds[0],bounds[1],bounds[2]},{bounds[3],bounds[4],bounds[5]});
            glPopAttrib();
        }
        glPopMatrix();
        ++renderedActors;
    }

    bool vehicle(CLinuxSession& session, size_t slot, FrameActorTextures& textures,
        const std::vector<std::array<uint8_t,3>>& palette) {
        if (slot >= session.vehicles.size() || slot >= session.runtime.vehicles.size()) return false;
        const auto& state = session.runtime.vehicles[slot];
        if (DebugRender.enabled && ((!DebugRender.boats && session.vehicles[slot].water) ||
            (!DebugRender.fading && state.renderAlpha < 255))) return false;
        if(CheatHideVehicle(session.runtime,state,slot))return false;
        if (state.scriptHandle >= 0) {
            const auto script = session.environment.missionVehicles.find(state.scriptHandle);
            if (script != session.environment.missionVehicles.end() && script->second.deleted) return false;
        } else if (session.environment.carDensityMultiplier <= 0 && !ManagedHelicopter(state) &&
            state.generator<0&&state.savedGarage<0&&
            int(slot) != session.runtime.occupiedVehicle) return false;
        if (!state.visible || !state.clumpVisible || state.renderAlpha == 0 || state.model >= session.vehicleAssets.size()) return false;
        const auto paint=CheatTrafficPaint(session.runtime,state,slot);
        const bool drawn=vehicleModel(session.vehicleAssets[state.model],session.vehicles[slot],state,textures,palette,
            paint,session.environment.gameMilliseconds,slot,VcsExtendedPaint::select(session.runtime,state));
        if(!drawn&&state.nativeDefinition.vcsJetSki())
            session.runtime.vehiclePhysicsError="The VCS jet ski could not be animated.";
        return drawn;
    }

    bool vehicleModel(const CGameModel& asset, const CTrafficActor& traffic,
        const CVehicle& state, FrameActorTextures& textures,
        const std::vector<std::array<uint8_t,3>>& palette,
        eTrafficPaint trafficPaint=eTrafficPaint::Original,uint32_t paintClock=0,size_t paintSlot=0,
        const VcsExtendedPaint::Finish* finish=nullptr) {
        const auto& definition = state.nativeDefinition;
        const auto* vehiclePoints=&asset.model.previewPoints();
        std::vector<CModelPoint> componentPoints;
        if(definition.vcsJetSki()) {
            if(!VcsJetSkiChassisPose(definition.vcsJetSkiChassis,
                VcsJetSkiNativeAngularZ(state),*vehiclePoints,componentPoints))return false;
            vehiclePoints=&componentPoints;
        }
        const auto matrix = VehicleRenderFrame(definition,
            {traffic.position.x,traffic.position.y,traffic.position.z}, traffic.yaw,
            minimumZ(asset), state.suspension, state.bodyRoll-state.roadRoll,
            state.bodyPitch+state.roadPitch, traffic.water, state.craneCarried ? &state.craneFrame : nullptr,
            state.bikeVisualLean);
        glPushMatrix(); glMultMatrixf(matrix.data());
        if(meshEffects&&meshEffects->enabled(eMeshCategory::Cars))
            deform(eMeshCategory::Cars,MeshEffectBounds(asset.model.previewPoints()),state.model);
        const std::array<float,3> hullPosition{traffic.position.x,traffic.position.y,traffic.position.z};
        actor({},asset,*vehiclePoints,textures,palette,state.renderAlpha,&state,nullptr,eMeshCategory::World,
            nullptr,traffic.water&&hullWater?&hullPosition:nullptr,false,false,nullptr,
            trafficPaint,paintClock,paintSlot,nullptr,finish);
        if (!state.charred && asset.sharedWheel && definition.hasNativeSuspension && !traffic.water) {
            auto wheel = [&](const CVehicleWheelDefinition& item, size_t contact) {
                if (contact >= state.wheelPositions.size()) return;
                const bool left=item.previewPivot[0]<definition.previewRoot[12];
                const size_t tyre=VehicleTyreIndex(definition.twoWheels(),item.front,left);
                if(state.tyreStatus[tyre]==VcsVehicleTyres::Missing)return;
                const float roll=item.front?state.wheelRotation:state.rearWheelRotation;
                auto attachment = item.previewFrame;
                attachment[14] += state.wheelPositions[contact]-definition.wheels[contact].nativeZ;
                glPushMatrix(); glMultMatrixf(attachment.data());
                glRotatef(VehicleWheelSteer(state.originalDrivingSettings.mode,
                    definition,item.front,item.previewPivot[0],state.steeringAngle,state.handbrake,state.speed)+
                    VcsVehicleTyres::steeringWobble(definition.twoWheels(),item.front,state.tyreStatus[tyre],roll),0,0,1);
                if (left) glRotatef(180,0,0,1);
                glRotatef((left ? 1.f : -1.f)*roll*180/Pi,1,0,0);
                const float scale = item.front ? definition.wheelScale : definition.rearWheelScale;
                glScalef(scale,scale,scale);
                actor({},*asset.sharedWheel,asset.sharedWheel->model.previewPoints(),textures,palette,state.renderAlpha,
                    nullptr,nullptr,eMeshCategory::None,nullptr,nullptr,true);
                glPopMatrix();
            };
            for (size_t index = 0; index < definition.wheels.size() && index < 4; ++index)
                wheel(definition.wheels[index],index);
            for (const auto& auxiliary : definition.auxiliaryWheels) {
                size_t nearest = SIZE_MAX; float distance = std::numeric_limits<float>::infinity();
                for (size_t i=0; i<definition.wheels.size() && i<4; ++i) {
                    if (definition.wheels[i].front) continue;
                    const float gap = std::hypot(auxiliary.previewPivot[0]-definition.wheels[i].previewPivot[0],
                        auxiliary.previewPivot[1]-definition.wheels[i].previewPivot[1]);
                    if (gap < distance) {distance = gap; nearest = i;}
                }
                if (nearest != SIZE_MAX) wheel(auxiliary,nearest);
            }
        }
        glPopMatrix();
        return true;
    }

    void heldWeapon(CLinuxSession& session, const CGameModel& character,
        const CAnimationBlendState& blend, const CVector& position,
        float heading, size_t weapon, FrameActorTextures& textures,
        const std::vector<std::array<uint8_t,3>>& palette, uint8_t alpha,
        const std::array<float,16>* nativeRoot=nullptr,
        eMuzzleOwner muzzleOwner=eMuzzleOwner::None,int32_t muzzleHandle=-1) {
        if (weapon >= session.runtime.weapons.size()) return;
        const size_t visual = session.runtime.weapons[weapon].visual;
        if (visual >= session.weaponAssets.size()) return;
        std::array<float,16> frame;
        const bool attached=nativeRoot?NativeRootWeaponAttachmentFrame(character.model.armatureBones(),
            blend.boneFrames,*nativeRoot,PedModelForwardAngle(character.model),frame):
            WeaponAttachmentFrame(character.model.armatureBones(),blend.boneFrames,
                character.model.previewPoints(),position,heading,PedModelForwardAngle(character.model),frame);
        if(!attached)return;
        CVector muzzle{};
        const auto& definition=session.runtime.weapons[weapon];
        const bool muzzleValid=definition.fireOffsetValid&&
            WeaponFirePoint(frame,definition.fireOffset,muzzle);
        if(muzzleOwner==eMuzzleOwner::Player) {
            session.runtime.playerMuzzle=muzzle;session.runtime.playerMuzzleValid=muzzleValid;
        } else if(muzzleOwner==eMuzzleOwner::AmbientPed&&muzzleHandle>=0&&
            size_t(muzzleHandle)<session.runtime.pedestrians.size()) {
            auto& ped=session.runtime.pedestrians[size_t(muzzleHandle)];
            ped.weaponMuzzle=muzzle;ped.weaponMuzzleValid=muzzleValid;
        } else if(muzzleOwner==eMuzzleOwner::MissionPed) {
            const auto found=session.runtime.missionCombat.find(muzzleHandle);
            if(found!=session.runtime.missionCombat.end()) {
                found->second.muzzle=muzzle;found->second.muzzleValid=muzzleValid;
            }
        }
        const auto& asset=session.weaponAssets[visual];
        glPushMatrix();
        glMultMatrixf(frame.data());
        actor({},asset,asset.model.previewPoints(),textures,palette,alpha,nullptr,nullptr,
            eMeshCategory::Weapons,nullptr,nullptr,false,true);
        glPopMatrix();
    }

};

CLinuxRenderer::CLinuxRenderer()
    : frontendArtwork(std::make_unique<CRetailHudAssets>()) {
    frontendArtwork->loadPcAssets(false);
}
CLinuxRenderer::~CLinuxRenderer() = default;
const std::string& CLinuxRenderer::status() const { return statusMessage; }

const CRetailHudAssets* CLinuxRenderer::frontendAssets() const {
    return resources?&resources->hud:frontendArtwork.get();
}
bool CLinuxRenderer::graphicsQualityApplies() const {
    return selectedShader != PspShaderProfile;
}
float CLinuxRenderer::maximumAnisotropy() {
#ifndef __ANDROID__
    return gPortableTextureQuality.maximumAnisotropy(SDL_GL_GetCurrentContext());
#else
    return 1.0f;
#endif
}
std::string CLinuxRenderer::fxaaStatus() const {
#ifndef __ANDROID__
    return resources?resources->fxaa.status():std::string{};
#else
    return "This graphics device cannot smooth edges with FXAA.";
#endif
}
double CLinuxRenderer::ps2EnvironmentCaptureMilliseconds() const {
    return resources ? resources->ps2EnvironmentCaptureMilliseconds : 0.0;
}

void CLinuxRenderer::shutdown() {
    if (resources) {
        resources->weaponFinish.release();
        BlimpGraphics::release();
    }
    RetailSpriteTexture(nullptr, "");
    if(resources)frontendArtwork=std::make_unique<CRetailHudAssets>(std::move(resources->hud));
    gPortableUltraProbe=nullptr;
    if(gUltraDiffuseTexture)glDeleteTextures(1,&gUltraDiffuseTexture);
    gUltraDiffuseTexture=0;gUltraDiffuseUploaded=0;UltraProbeVolume.reset();
    if(gUltraCloudTexture)glDeleteTextures(1,&gUltraCloudTexture);
    gUltraCloudTexture=0;gUltraCloudUploaded=0;VcsUltraCloudShadow.reset();
    resources.reset();
#ifndef __ANDROID__
    gPortableTextureQuality.reset();
#endif
    vehicleEnvironment.ready=false;
    vehicleEnvironment.texture=0;
    vehicleEnvironment.completedFaces=0;
    vehicleEnvironment.nextCaptureFace=0;
    gPortableEmissionCache.clear();
    statusMessage.clear();
}

bool CLinuxRenderer::setShaderProfile(int profile, std::string& error) {
    if (profile == selectedShader) return true;
    if (!resources) {
        error = "Load the game before changing shaders.";
        return false;
    }
    auto& scene = *resources;
    if (!scene.loadShaders(profile, error)) return false;
    const bool changeTextures = (selectedShader == 2) != (profile == 2);
    selectedShader = profile;
    scene.ps2EnvironmentReady = false;
    scene.pspEnvironmentReady = false;
    scene.ps2EnvironmentDiagnostic.clear();
    scene.shadowValid = false;
    vehicleEnvironment.ready = false;
    vehicleEnvironment.completedFaces = 0;
    vehicleEnvironment.nextCaptureFace = 0;

    // # The PS2 draws the same textures differently.
    if (changeTextures) {
        scene.surfaceNormals.release();
        for (auto& area : scene.worldTextures) {
            for (auto& texture : area) {
                if (texture) glDeleteTextures(1, &texture);
                texture = 0;
            }
        }
        if (scene.charredVehicleTexture) glDeleteTextures(1, &scene.charredVehicleTexture);
        scene.charredVehicleTexture = scene.charredVehicleImage.rgba.empty() ? 0 :
            uploadSurfaceTexture(scene.charredVehicleImage);
    }
    return true;
}

bool CLinuxRenderer::initialize(CLinuxSession& session, int profile, std::string& error) {
    shutdown(); error.clear();
    if (!glGetString(GL_VERSION)) {error = "The graphics display is not ready."; return false;}
    if (!session.loaded() || session.areas.empty()) {error = "Load GAME.DTZ and its map files first."; return false;}
    auto next = std::make_unique<Resources>();
    if (!next->loadShaders(profile, error)) return false;
    selectedShader = profile;
    const uint8_t whitePixel[] = {255,255,255,255};
    next->whiteTexture = uploadTexture(1,1,whitePixel,4);
    gPortableSkyIsVcs=session.vcs();
    next->hud.load(session.archive,{});
    if (!next->sky.loadNativeTimecycle(session.archive.unpackedBytes(),session.vcs(),session.archive.isPsp(),error)) return false;
    next->worldTextures.resize(session.areas.size());
    next->sceneryRevision=session.sceneryRevision;
    for (size_t area = 0; area < session.areas.size(); ++area)
        next->worldTextures[area].resize(session.areas[area]->directTextures().size());
    RgbaImage water; std::string waterError;
    if (LoadGameWaterTexture(session.archive,water,waterError))
        next->waterTexture = uploadTexture(water);
    if(next->waterTexture)next->presentationTextureHandles.push_back(next->waterTexture);
    const auto nativeSprite = [&](const char* name,bool surface=false) {
        RgbaImage image;
        if (!VcsFindNativeTexture(session.archive.unpackedBytes(), session.vcs(), name, image))
            return GLuint(0);
        if(surface)next->charredVehicleImage=image;
        const GLuint texture = surface?uploadSurfaceTexture(image):uploadTexture(image);
        if (texture && !image.pspRaster) {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        return texture;
    };
    std::set<std::string> auxiliaryNames;
    for(const auto& marker:session.nativeMarkerModels)
        for(const auto& name:marker.second.previewMaterialTextureNames())
            if(!name.empty())auxiliaryNames.insert(name);
    auto particleNames = ParticleTextureNames(session.vcs(), session.archive.isPsp());
    for(int kind=0;kind<4;++kind)
        particleNames.insert(RubbishTextureName(eRubbishKind(kind)));
    particleNames.insert("shad_car");
    particleNames.insert("shad_bike");
    particleNames.insert("shad_ped");
    particleNames.insert("shad_exp");
    particleNames.insert("headlight_single");
    particleNames.insert("skid");
    particleNames.insert("particleskid");
    {
        particleNames.insert("firehose");
        particleNames.insert("shad_ped");
        particleNames.insert("footprint");
        particleNames.insert("fight_ring");
    }
    std::set<std::string> coronaNames;
    for (int type = 0; type < 9; ++type) coronaNames.insert(CoronaTextureName(type));
    for (const auto& effect : session.archive.leeds2dfxEffects())
        if (effect.isLight && !effect.coronaTextureName.empty()) coronaNames.insert(effect.coronaTextureName);
    particleNames.insert(coronaNames.begin(),coronaNames.end());
    for(const auto& name:particleNames)auxiliaryNames.erase(name);
    auto sprites=VcsFindNativeDictionaryTextures(session.archive.unpackedBytes(),session.vcs(),"particle",particleNames);
    for (const auto& sprite : sprites) coronaNames.erase(sprite.name);
    auxiliaryNames.insert(coronaNames.begin(),coronaNames.end());
    for(auto& sprite:VcsFindNativeTextures(session.archive.unpackedBytes(),session.vcs(),auxiliaryNames))
        sprites.push_back(std::move(sprite));
    for (auto& sprite : sprites) {
        if(ParticleSmokeTexture(sprite.name)) {
            const auto& original=sprite.image;
            const GLuint texture=uploadTexture(original);
            if(texture) {
                if(!original.pspRaster) {
                    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
                    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
                }
                if(next->particleTextures.emplace(ParticleTextureKey(sprite.name.c_str(),true),texture).second)
                    next->presentationTextureHandles.push_back(texture);
                else glDeleteTextures(1,&texture);
            }
        }
        PrepareSmokeTexture(sprite.name,sprite.image);
        const auto& image=sprite.image;
        const GLuint texture=uploadTexture(image);
        if(texture) {
            if(!image.pspRaster) {
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            }
            if(next->particleTextures.emplace(sprite.name,texture).second)
                next->presentationTextureHandles.push_back(texture);
            else glDeleteTextures(1,&texture);
        }
    }
    const auto nativeSkid=next->particleTextures.find("particleskid");
    if(nativeSkid!=next->particleTextures.end())
        next->particleTextures.emplace("skid",nativeSkid->second);
    next->charredVehicleTexture = nativeSprite("xv_vehiclegrunge_sl", true);
    next->targetTriangle = nativeSprite("triangle16");
    if(next->targetTriangle)next->presentationTextureHandles.push_back(next->targetTriangle);
    next->worldSourcePsp=session.archive.isPsp();
    resources = std::move(next);
    frontendArtwork.reset();
    statusMessage = "The game graphics are ready.";
    return true;
}

bool CLinuxRenderer::prepareCredits(CLinuxSession& session,int32_t group,
    std::vector<CScriptWorld::CreditsLine>& lines,std::string& error) {
    if(!resources) {error="The on-screen display is not ready to show the credits.";return false;}
    return PrepareNativeCredits(session.missionGxt,resources->hud,group,lines,error,session.vcs());
}

bool CLinuxRenderer::loadScene(CLinuxSession& session,
    const std::array<float,3>& point, std::string& error) {
    error.clear();
    for(auto& area:session.areas)area->synchronizeNativeSceneryTransforms(session.archive.nativeWorld());
    if (!resources || !glGetString(GL_VERSION)) {
        error = "The graphics display is not ready to load a map section."; return false;
    }
    resources->refreshNativeScenery(session);
    if (!std::all_of(point.begin(),point.end(),[](float x){return std::isfinite(x);})) {
        error = "The requested map position is invalid."; return false;
    }
    size_t geometry = 0;
    const auto& env = session.environment;
    const float nativeFieldOfView = VcsCameraFieldOfView(
        env.camera.active ? env.camera.fieldOfView : session.camera.fieldOfView,
        env.camera.vcsFieldOfViewOverride);
    const float cameraHeight = session.camera.initialized ? session.camera.eye.z :
        env.camera.active && env.camera.positionSet ? env.camera.z : session.playerPosition.z + 3.0f;
    const bool nativeCutscene = env.cutscene.loaded && (env.cutscene.playing || env.cutscene.finished) &&
        session.cutscene.scene().ready();
    const float modelLodMultiplier = nativeModelLodMultiplier(
        session, nativeFieldOfView, cameraHeight, nativeCutscene);
    const uint32_t level=session.archive.nativeWorld().zones.worldLevelAt({point[0],point[1],point[2]},resources->worldLevel);
    for (size_t area = 0; area < session.areas.size(); ++area) {
        const auto& browser = *session.areas[area];
        const uint32_t owner=browser.authoredSectorLevel();
        if(owner&&level&&owner!=level)continue;
        if (!browser.worldStreamingComplete(session.environment.hour)) {
            error = "The requested map section is missing models or textures."; return false;
        }
        CWorldFrameResources frame;
        frame.build(browser.worldMeshes(),browser.directTextures());
        const auto visible = IntroVisibleSectors(browser,
            {point[0],point[1],point[2]},
            IntroSceneAnchor(session.archive.nativeWorld().zones,
            {session.environment.x,session.environment.y,session.environment.z},session.environment.introMissionProtected),
            session.environment.introMissionProtected,
            session.environment.camera.active||session.environment.cutscene.playing);
        const auto range = browser.placementRange(visible);
        for (size_t position = 0; position < range.count; ++position) {
            const size_t index = range[position];
            const auto& placement = browser.placements()[index];
            if (!browser.placementEnabled(placement,session.environment.hour) ||
                !browser.placementVisible(placement,visible,session.environment.hour)||
                (placement.nativeInstanceIndex!=UINT32_MAX && !CArchiveBrowser::nativePlacementVisible(placement,
                    std::hypot(placement.x-point[0],placement.y-point[1],placement.z-point[2]),
                    uint8_t(session.environment.area), modelLodMultiplier))) continue;
            const float preloadRange=session.environment.introMissionProtected?
                875.0f:600.0f;
            if (std::hypot(placement.x-point[0],placement.y-point[1]) >
                preloadRange+placement.boundRadius) continue;
            const auto found = frame.findMesh(placement);
            const auto* mesh = browser.placementModelSwap(index);
            if (!mesh && found) mesh = found->draw;
            if (!mesh || mesh->triangles.empty()) continue;
            ++geometry;
            if(!VisitSceneMaterialRuns(*mesh,[&](uint32_t material) {
                const auto* source = frame.resolveTexture(int32_t(material),*mesh,placement);
                if (source && !resources->worldTexture(session,area,source)) {
                    error = "Could not prepare a map texture for display."; return false;
                }
                return true;
            }))return false;
        }
    }
    if (!geometry) {error = "No map objects were found at the requested position."; return false;}
    glFlush();
    statusMessage = "Map ready: " + std::to_string(geometry) + " objects.";
    return true;
}

void CLinuxRenderer::drawWeatherMenu(CLinuxSession& session) {
    if(!resources)return;
    auto& sky=resources->sky;
    const auto gameProfile=WeatherProfile(session.vcs(),session.archive.isPsp());
    for(unsigned group=0;group<WeatherProfileCount;++group) {
        const auto profile=eWeatherProfile(group);
        if(!ImGui::BeginMenu(WeatherProfileName(profile),
            WeatherProfileAvailable(profile,session.active(),gameProfile)))continue;
        for(unsigned index=0;index<VcsWeatherCount(profile);++index) {
            if(ImGui::MenuItem(WeatherName(profile,index),nullptr,
                sky.weatherProfile()==profile&&sky.selectedWeather()==index,
                sky.weatherPresetAvailable(profile,index))) {
                if(sky.selectWeather(profile,index) && NativeWeatherProfile(profile) && profile==gameProfile) {
                    auto& env=session.environment;
                    env.weatherState.previous=env.weatherState.current=int16_t(index);
                    env.weatherState.interpolation=0;
                    env.weatherState.rain=sky.nativeWeatherRain();
                    env.forcedWeather=int(index);
                    env.weatherChanged=session.active();
                    env.weatherRestoreRequested=false;
                }
            }
        }
        ImGui::Separator();
        ImGui::TextDisabled("%s",sky.weatherSource(profile));
        ImGui::EndMenu();
    }
}

void CLinuxRenderer::drawEnvironmentControls(CLinuxSession& session) {
    if(!resources)return;
    auto& sky=resources->sky;
    DrawLiveRenderProperties(sky);
    if(ImGui::CollapsingHeader("Sky")) {
        bool enabled=sky.isEnabled();
        if(ImGui::Checkbox("Enabled##Sky",&enabled))sky.setEnabled(enabled);
        ImGui::Text("Style: %s",WeatherProfileName(sky.weatherProfile()));
    }
    DrawTimeMenu(session.runtime,session.environment,sky);
    if(ImGui::CollapsingHeader("Weather")) {
        drawWeatherMenu(session);
        ImGui::TextDisabled("Source: %s",sky.weatherSource(sky.weatherProfile()));
        float wind=sky.windDirection();
        if(ImGui::SliderFloat("Wind direction",&wind,-180,180,"%.0f deg")) {
            session.windDirectionDegrees=wind;
            sky.setWindDirection(wind);
        }
    }
}

void CLinuxRenderer::prepareCameraVisibility(CLinuxSession& session, int width, int height) {
    if (!resources || width <= 0 || height <= 0) return;
    prepareCameraView(session, resources->sky, resources->skyMilliseconds, width, height, aspectRatio);
}

void CLinuxRenderer::draw(CLinuxSession& session, int width, int height) {
    gPortablePspBrightness=session.archive.isPsp()?unsigned(session.pspPreferences.brightness):288u;
    auto& roadProbes = VcsDebugRoadProbes();
    roadProbes.enabled = session.active() && DrawFlags.roadDetectionPaths;
    if (!roadProbes.enabled) roadProbes.clear();
    if (!resources || width <= 0 || height <= 0) return;
    if(!session.scenePresentationReady()) {
        glViewport(0,0,width,height);
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        glDepthMask(GL_TRUE);
        glClearColor(0,0,0,1);
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        return;
    }
    CRenderPerformanceFrame performanceFrame(performance);
    const bool showVehicles = DrawFlags.vehicles && (!DebugRender.enabled || DebugRender.vehicles);
    const bool showVehicleBodies = showVehicles && !(DebugRender.enabled && DebugRender.wheelsOnly);
    const bool showBoats = showVehicleBodies && (!DebugRender.enabled || DebugRender.boats);
    const bool showPeds = !DebugRender.enabled || DebugRender.peds;
    const bool showObjects = !DebugRender.enabled || DebugRender.objects;
    const bool hideFading = DebugRender.enabled && !DebugRender.fading;
    const bool skipAlphaTest = DebugRender.enabled && DebugRender.alphaChanged && !DebugRender.alphaTest;
    const bool drawTrails = DebugRender.enabled && DebugRender.trailsChanged ? DebugRender.trails : trails;
    const bool aero = selectedShader == AeroShaderProfile;
    gPortableGraphicsQuality=graphicsQuality;
    for(auto& area:session.areas)area->synchronizeNativeSceneryTransforms(session.archive.nativeWorld());
    auto& r = *resources;
    r.actorShadowCount=0;
    r.playerSelfShadowSeen=false;
    const auto graphicsTime=std::chrono::steady_clock::now();
    r.actorShadowBudget=r.actorShadowBudgeting.update(graphicsTime);
    r.aeroVehicleVolumeAllowed=r.aeroVehicleVolumeBudget.update(graphicsTime);
    r.geometryAoWorkAllowed=r.geometryAoBudgeting.update(graphicsTime,geometryAoTargetFps);
    auto& env = session.environment;
    const bool waterVisible=showWater&&(!DebugRender.enabled || DebugRender.water)&&(!session.active()||
        (session.archive.nativeWorld().waterEnabled&&WaterVisibleInArea(session.runtime.visibleArea)));
    r.hullWater=aero&&waterVisible?
        &session.archive.nativeWorld():nullptr;
    r.hullWaterTime=float(env.gameMilliseconds)*.001f;
    const double uvSeconds = session.active() ? double(env.gameMilliseconds) * 0.001 :
        double(SDL_GetTicks64()) * 0.001;
    r.refreshNativeScenery(session);
    // # Upload the area sectors and placed gta3PS models before the first shot.
    if(!session.active()||!env.introMissionProtected)r.introSceneryPrewarmed=false;
    if(session.active()&&env.introMissionProtected&&
       !r.introSceneryPrewarmed) {
        const auto anchor=IntroSceneAnchor(session.archive.nativeWorld().zones,
            {env.x,env.y,env.z},true);
        std::string error;
        r.introSceneryPrewarmed=loadScene(session,{anchor.x,anchor.y,anchor.z},error);
        if(!r.introSceneryPrewarmed)
            statusMessage="The VCS opening scene could not load its map: "+error;
    }
    r.renderedPlacements = r.renderedActors = 0;
    r.meshEffects=session.active()?&meshEffects:nullptr;
    r.headModelsAreVcs=session.vcs();
    r.meshTime=session.animationSeconds();
    r.showActorBounds=showBounds;
    gPortableShadowReady=false;gPortableCascades={};
    gPortableActorInterior=false;
    const int outputWidth=width,outputHeight=height;
    const bool ultraTemporal=aero&&
        UltraTemporalGl.begin(width,height,SDL_GL_GetCurrentContext(),&SDL_GL_GetProcAddress,
            1000.0f/float(std::max(geometryAoTargetFps,1u)));
    if(!aero)UltraTemporalGl.reset(SDL_GL_GetCurrentContext());
    const auto cameraView = prepareCameraView(session, r.sky, r.skyMilliseconds, width, height, aspectRatio);
    if (cameraView.fieldOfView <= 0) {if(ultraTemporal)UltraTemporalGl.finish({});return;}
    const auto& sky = r.sky.state();
    UltraWeather.advance(uvSeconds,session.archive.unpackedBytes().data(),sky.rainIntensity,
        std::max(0.0f,sky.sunDirectionZ),sky.windStrength,false);
    gPortableFrameCelestial=VcsAeroCelestial(sky.sunDirectionZ,sky.moonDirectionZ,sky.moon.a,sky.rainIntensity);
    gPortableNightLight=aero?
        VcsAeroNightLight(sky):CAeroNightLight{};
    r.rain=env.weatherState.rain;
    const auto& viewRectangle = cameraView.rectangle;
    const auto& eye = cameraView.eye;
    const auto& target = cameraView.target;
    const auto& up = cameraView.up;
    const float fov = cameraView.fieldOfView;
    const double nearClip = cameraView.nearClip, farClip = cameraView.farClip;
    const bool nativeCutscene = cameraView.nativeCutscene;
    // # The pager scene uses a second player model.
    const bool scriptedPlayer = (env.widescreen || env.cutscene.playing || (env.camera.active && !env.control)) &&
        std::any_of(env.missionCharacters.begin(),env.missionCharacters.end(),[&](const auto& item) {
            const auto& actor=item.second;
            if(item.first<=0||!actor.visible||actor.removeFromWorld||!actor.renderAlpha||!actor.alive)return false;
            return (actor.model==0||(actor.model>=155&&actor.model<=167))&&!env.specialModelNames.count(actor.model);
        });
    const bool frameInterior=session.active()&&VcsSceneInterior(session.archive.nativeWorld(),
        session.runtime.visibleArea,env.area,eye,
        aero&&nativeCutscene?&session.cutscene.scene():nullptr,
        {env.cutscene.offsetX,env.cutscene.offsetY,env.cutscene.offsetZ});
    UltraFrame.outdoors=!frameInterior;
    gPortableActorInterior=frameInterior;
    const float modelLodMultiplier = nativeModelLodMultiplier(session,
        cameraView.nativeFieldOfView, cameraView.eye.z, cameraView.nativeCutscene);
    const bool speedCamera = cameraView.speedCamera;
    const auto displaySize = ImGui::GetIO().DisplaySize;
    const int hudAspectMode = VcsRetailScreen::resolvedAspectMode(
        int(aspectRatio), session.active(), session.archive.isPsp());
    // # The pause menu uses the whole window, even when the game is in 4:3.
    const bool pauseMap = session.runtime.pauseMenu && session.runtime.pauseMap;
    const auto hudRectangle = FitView(int(displaySize.x), int(displaySize.y),
        pauseMap ? eAspectRatio::Auto : eAspectRatio(hudAspectMode));
    glViewport(viewRectangle.x, viewRectangle.openGlY(height), viewRectangle.width, viewRectangle.height);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glDepthMask(GL_TRUE);
    glClearColor(0,0,0,1);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    glScissor(viewRectangle.x, viewRectangle.openGlY(height), viewRectangle.width, viewRectangle.height);
    glClearColor(sky.fog.r,sky.fog.g,sky.fog.b,1);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    glUseProgram(0);
    glActiveTexture(GL_TEXTURE0); glClientActiveTexture(GL_TEXTURE0);
    glBindBuffer(GL_ARRAY_BUFFER,0); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,0);
    glDisable(GL_LIGHTING); glDisable(GL_FOG); glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND); glDisable(GL_ALPHA_TEST);
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    const double vertical = nearClip*std::tan(fov*Pi/360);
    const double horizontal = vertical*viewRectangle.aspect();
    glFrustum(-horizontal,horizontal,-vertical,vertical,nearClip,farClip);
    if (env.invertedMap) glScalef(-1.0f,1.0f,1.0f);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();
    lookAt(eye,target,up);
    if(ultraTemporal) {
        GLfloat temporalView[16]{},temporalProjection[16]{};
        glGetFloatv(GL_MODELVIEW_MATRIX,temporalView);glGetFloatv(GL_PROJECTION_MATRIX,temporalProjection);
        const float elapsed=UltraTemporalCamera.valid?float(uvSeconds-UltraTemporalCamera.previousTime):1.f/60.f;
        if(UltraTemporalGl.setCamera(temporalView,temporalProjection,uvSeconds,session.archive.unpackedBytes().data()))
            UltraFrame=MakeUltraFrame(sky,uvSeconds,elapsed,
                !frameInterior,session.runtime.playerWater.underwater,nativeCutscene||env.cutscene.playing,
                std::hypot(target.x-eye.x,target.y-eye.y,target.z-eye.z));
    }
    const uint32_t skyClock=session.active()?env.gameMilliseconds:SDL_GetTicks();
    const auto& player=session.playerPosition;
    r.sky.updateNativeLightning(session.active()?env.nativeFrameCounter:skyClock/20u,skyClock,
        {eye.x,eye.y,eye.z},{player.x,player.y,player.z});
    r.sky.drawBackground({},100.0f,true,cameraView.nativeFieldOfView,
        session.active()?std::nullopt:std::optional<uint32_t>(skyClock),
        session.active()&&!frameInterior&&!session.runtime.playerWater.underwater&&!nativeCutscene&&!env.cutscene.playing);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDisable(GL_CULL_FACE);
    glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
    double projection[16],view[16]; glGetDoublev(GL_PROJECTION_MATRIX,projection); glGetDoublev(GL_MODELVIEW_MATRIX,view);
    const bool vegetationMotion = aero;
    const CAeroWorldMotion aeroWorldMotion{vegetationMotion,
        {eye.x,eye.y,eye.z},float(uvSeconds),sky.windX,sky.windY,sky.windStrength,0.0f,vegetationMotion};
    CViewFrustum frustum; frustum.set(projection,view);
    performanceFrame.next(CRenderPerformance::Selection);
    std::vector<CWorldDetailSource> sources;
    for (const auto& area : session.areas) sources.push_back({&area->placements(),&area->worldMeshes(),area->hasAuthoredSectorLod()||area->hasNativeScenery()});
    const auto sourceOffsets = WorldDetailSourceOffsets(sources);
    std::vector<uint8_t> visible(sourceOffsets.back());
    std::vector<CWorldPlacementRange> drawRanges(sources.size());
    // # The viewer clock sets the hour. Lamps still blink while the hour is frozen.
    const bool viewerEffects=!session.active()&&DrawFlags.effects&&
        session.archive.gameVariant()!=eDtzGameVariant::Unknown;
    const bool drawMapLights=session.active()||viewerEffects;
    const auto worldLightClock=session.active()?C2dClock(env,session.vcs()):
        C2dClock(skyClock,r.sky.time(),NativeWetRoads(r.sky.previousNativeWeather(),
            r.sky.nativeWeather(),r.sky.nativeWeatherInterpolation(),session.vcs()),session.vcs());
    const CC2dWorldLightState worldLightState(session.archive.leeds2dfxEffects(),
        session.archive.leeds2dfxWorldInstances(),worldLightClock);
    r.worldLevel=IntroWorldLevel(session.archive.nativeWorld().zones,eye,
        IntroSceneAnchor(session.archive.nativeWorld().zones,
            {env.x,env.y,env.z},env.introMissionProtected),env.introMissionProtected,r.worldLevel);
    auto frame=areaFrames(session,r.worldLevel);
    const bool leanViewer=!session.active()&&!fullMapDetail;
    if(leanViewer)r.mapViewerPlacements.resize(session.areas.size());
    for (size_t area=0; area<session.areas.size(); ++area) {
        const auto& browser=*session.areas[area];
        const uint32_t owner=browser.authoredSectorLevel();
        if(owner&&r.worldLevel&&owner!=r.worldLevel)continue;
        const auto sectors=session.active()?IntroVisibleSectors(browser,eye,
            IntroSceneAnchor(session.archive.nativeWorld().zones,
            {env.x,env.y,env.z},env.introMissionProtected),env.introMissionProtected,
            env.camera.active||env.cutscene.playing):browser.visibleSectors(false);
        auto range = browser.placementRange(sectors);
        if(leanViewer) {
            auto& index=r.mapViewerPlacements[area];
            index.update(browser,session.sceneryRevision);
            range=index.select({eye.x,eye.y,eye.z},SIZE_MAX,{viewerLod,viewerSlod});
        }
        drawRanges[area] = range;
        for (size_t position = 0; position < range.count; ++position) {
            const size_t index = range[position];
            const auto& placement=browser.placements()[index];
            if(!browser.placementEnabled(placement,env.hour)||
                !browser.placementVisible(placement,sectors,env.hour)||
                (placement.nativeInstanceIndex!=UINT32_MAX &&
                 (session.active() ? !CArchiveBrowser::nativePlacementVisible(placement,
                    std::hypot(placement.x-eye.x,placement.y-eye.y,placement.z-eye.z),
                    uint8_t(session.runtime.visibleArea),modelLodMultiplier) :
                    !ViewerNativePlacementVisible(placement))))continue;
            const auto found=frame[area].findMesh(placement);
            const auto* mesh=browser.placementModelSwap(index);
            if(!mesh&&found)mesh=found->draw;
            if (!ShowMapModel(browser, placement, mesh)) continue;
            const auto lightState=worldLightState.object(mesh?mesh->nativeModelInfoId:-1,
                placement.nativePoolHeader,placement.nativePoolIndex);
            const bool lightPass=placement.passName=="LIGHTS";
            visible[sourceOffsets[area]+index]=(!lightPass||drawMapLights)&&lightState.placementVisible(lightPass);
        }
    }
    std::vector<uint8_t> selected, cameraSelected;
    const auto findDetailMesh = [&](size_t area, const CWorldPlacement& placement) {
        const auto found = frame[area].findMesh(placement);
        return found ? found->detail : nullptr;
    };
    if (!session.active())selected=visible;
    else if (!SelectAuthoredWorldDetails(sources, {eye.x,eye.y,eye.z}, visible,
        findDetailMesh, selected, std::min(300.0, farClip * 0.45), farClip)) {
        CWorldDetailPlan detail;
        detail.build(sources,session.archive.unpackedBytes());
        selected=detail.select({eye.x,eye.y,eye.z},300,farClip,visible);
        std::vector<uint8_t> detailInCamera(visible.size(),1);
        for(size_t area=0;area<session.areas.size();++area) {
            const auto& browser=*session.areas[area];
            const auto range=drawRanges[area];
            for(size_t position=0;position<range.count;++position) {
                const auto index=range[position],global=sourceOffsets[area]+index;
                if(!visible[global]||detail.objects[global].authoredSectorLod)continue;
                const auto& placement=browser.placements()[index];
                const auto* swap=browser.placementModelSwap(index);
                detailInCamera[global]=swap?frustum.visible(swap->bounds,placement.matrix):
                    frustum.visibleWorld(detail.objects[global].bounds);
            }
        }
        cameraSelected=detail.select({eye.x,eye.y,eye.z},300,farClip,visible,detailInCamera);
    }
    if(!DrawFlags.worldGeometry) {
        std::fill(selected.begin(),selected.end(),uint8_t(0));
        std::fill(cameraSelected.begin(),cameraSelected.end(),uint8_t(0));
    }
    performanceFrame.next(CRenderPerformance::Lights);
    double lightView[16]; glGetDoublev(GL_MODELVIEW_MATRIX,lightView);
    const auto& lightSky=r.sky.state();
    std::array<float,3> sunlight{lightSky.sunDirectionX,lightSky.sunDirectionY,lightSky.sunDirectionZ};
    r.pspExtraColourActive=gPortableShaderProfile==3&&r.sky.extraColourInterpolation()>0;
    if(gPortableShaderProfile==3&&r.sky.extraColourInterpolation()>0)
        sunlight=env.extraLightDirectionSet?PspExtraLightDirection(env.extraLightDirection):
            PspExtraLightDirection();
    if (aero && gPortableNightLight.active) sunlight = gPortableNightLight.direction;
    r.pspExtraDirection=sunlight;
    for(size_t index=0;index<r.pspView.size();++index)r.pspView[index]=float(lightView[index]);
    const auto ps2EnvironmentBasis=Ps2EnvironmentBasis(
        {target.x-eye.x,target.y-eye.y,target.z-eye.z});
    gPortablePs2EnvironmentS=Ps2EyeDirection(r.pspView.data(),ps2EnvironmentBasis.s);
    gPortablePs2EnvironmentT=Ps2EyeDirection(r.pspView.data(),ps2EnvironmentBasis.t);
    r.pspPointLights.clear();
    r.ps2PointLights={};
    gPortableEmissionPointCount=0;
    std::vector<CAeroClusterLight> aeroClusterLights;
    UltraClusterBuffer.disable();
    std::vector<CDtz2dfxWorldInstance> aeroSceneLights;
    r.pickupVisuals.clear();
    if(session.active()){
        r.pickupVisuals=BuildVcsPickupVisualFrame(session.archive.unpackedBytes(),env,
            session.runtime,{eye.x,eye.y,eye.z},r.pickupVisualRandomState);
    }
    CAeroLocalVolumeSelection aeroFroxelLights;
    CAeroVehicleLampSet nearestVolumeLamps;
    if (drawMapLights && aero) {
        std::vector<CC2dPointLight> emissionLights;
        const auto addOtherLight=[&](const CPs2PointLight& light,bool wet) {
            emissionLights.push_back(AeroSurfaceEmission(light,wet));
            if(light.rearVehicleLamp||light.traceSample)return;
            if(light.muzzleFlash)
                SubmitFlashVolume(aeroFroxelLights,light.position,light.color,{eye.x,eye.y,eye.z});
            else aeroFroxelLights.add(light.position,light.color,light.radius,{eye.x,eye.y,eye.z});
        };
        if(session.active())
            aeroSceneLights=VcsAeroSceneLights(session.archive,env,session.cutscene.scene(),session.vcs());
        const auto addFixture=[&](CC2dPointLight light,float scale,bool wet) {
            for(auto& channel:light.color)channel*=scale;
            SubmitAeroC2dVolume(aeroFroxelLights,light,{eye.x,eye.y,eye.z},1,true);
            if(light.coronaOnly)return;
            ShapeAeroSurfaceFixture(light);
            light.wetReflection=wet;
            emissionLights.push_back(light);
        };
        ForEachC2dPointLight(session.archive.leeds2dfxEffects(),
            session.archive.leeds2dfxWorldInstances(),session.archive.nativeWorld(),worldLightClock,eye,
            [&](const auto& light){addFixture(light,1.0f,light.wetReflection);},true,
            session.active()?session.runtime.visibleArea:-1);
        if(!aeroSceneLights.empty())ForEachC2dPointLight(session.archive.leeds2dfxEffects(),
            aeroSceneLights,session.archive.nativeWorld(),worldLightClock,eye,
            [&](const auto& light){addFixture(light,.25f,light.wetReflection);},true,session.runtime.visibleArea);
        ForEachAeroTrafficLight(session.archive,worldLightClock,eye,sky.windStrength,
                session.active()&&session.runtime.trafficLightsForcedGreen,[&](const CC2dPointLight& source) {
                    CPs2PointLight light;
                    light.position={source.position.x,source.position.y,source.position.z};
                    light.color=source.color;light.radius=source.radius;
                    light.direction=source.direction;light.type=source.directional?1:0;
                    addOtherLight(light,source.wetReflection);
                });
        if(session.active()) {
            if(showVehicleBodies&&DrawFlags.effects)
                StreetLighting::visit(session.runtime,env,session.vehicles,
                    session.vehicleAssets.size(),{eye.x,eye.y,eye.z},[&](const auto& effect) {
                        StreetLighting::lights(effect,[&](const CPs2PointLight& light) {
                            addOtherLight(light,true);
                        });
                    });
            VisitAeroEmissionLights(session.runtime,session.vehicles,{eye.x,eye.y,eye.z},
                float(env.gameMilliseconds)*.001f,env.carDensityMultiplier,
                [&](const auto& light){
                    if(light.emergencySiren&&!showVehicleBodies)return;
                    if(!light.emergencySiren&&!DrawFlags.effects)return;
                    addOtherLight(light,!light.muzzleFlash);
                },true,false,false);
            if(DrawFlags.effects)
                SubmitTraceVolumes(aeroFroxelLights,session.runtime.shotTraces,{eye.x,eye.y,eye.z},false);
        }
        if(session.active()&&DrawFlags.effects) {
            VisitAeroPickupLights(session.vcs(),r.pickupVisuals,env,session.runtime,eye,
                float(env.gameMilliseconds)*.001f,session.weaponAssets,[&](const auto& pickup) {
                    const int32_t key=pickup.modelNameOverride.empty()?pickup.model:INT32_MIN+std::max(0,pickup.handle);
                    const auto found=session.missionAssets.find(key);
                    return found!=session.missionAssets.end()?found->second.name:std::string{};
                },[&](const CC2dPointLight& light){
                    emissionLights.push_back(light);
                    aeroFroxelLights.add({light.position.x,light.position.y,light.position.z},
                            light.color,light.radius,{eye.x,eye.y,eye.z});
                });
        }
        if(session.active()&&showVehicleBodies) {
            const bool shadowBudget=r.aeroVehicleVolumeAllowed&&r.shadowProgram;
            nearestVolumeLamps=CollectAeroVehicleVolumes(session.runtime,session.vehicles,eye,
                env.carDensityMultiplier,true,shadowBudget,aeroFroxelLights,
                [&](const auto& lamps){AddVehicleSurfaceLights(emissionLights,lamps);});
        }
        if(DrawFlags.worldGeometry) {
            VcsAeroNeon::Frame neon(eye,uvSeconds,gPortableFrameCelestial.sun);
            for(size_t area=0;area<session.areas.size();++area) {
                const auto& browser=*session.areas[area];
                const auto& range=drawRanges[area];
                for(size_t position=0;position<range.count;++position) {
                    const size_t index=range[position];
                    if(!selected[sourceOffsets[area]+index])continue;
                    const auto& placement=browser.placements()[index];
                    if(!neon.nearby(placement))continue;
                    const auto* mesh=browser.placementModelSwap(index);
                    const auto* found=frame[area].findMesh(placement);
                    if(!mesh&&found)mesh=found->draw;
                    if(!mesh||!worldLightState.object(mesh->nativeModelInfoId,
                        placement.nativePoolHeader,placement.nativePoolIndex).emissionEnabled())continue;
                    neon.add(placement,*mesh,[&](uint32_t id) {
                        const auto* source=frame[area].resolveTexture(int32_t(id),*mesh,placement);
                        return source;
                    });
                }
            }
            neon.appendTo(emissionLights);
        }
        const size_t count = std::min<size_t>(8, emissionLights.size());
        const size_t ranked = std::min<size_t>(count + CAeroClusterGrid::MaxLights, emissionLights.size());
        RankAeroSurfaceLights(emissionLights,eye,ranked);
        {
            for(size_t index=count;index<ranked;++index) {
                const auto& source=emissionLights[index];
                aeroClusterLights.push_back({{source.position.x,source.position.y,source.position.z},source.color,
                    source.radius,source.direction,source.directional,source.coneCosine});
            }
            GLfloat clusterProjection[16]{};glGetFloatv(GL_PROJECTION_MATRIX,clusterProjection);
            UltraClusterBuffer.prepare(aeroClusterLights,r.pspView.data(),clusterProjection,
                SDL_GL_GetCurrentContext(),&SDL_GL_GetProcAddress);
        }
        const auto materialLights=AeroMaterialLightFrame(emissionLights,count,r.pspView.data());
        gPortableEmissionPointCount=int(materialLights.count);
        for(unsigned index=0;index<materialLights.count;++index) {
            const auto& worldLight=emissionLights[index];
            const auto& pos=materialLights.positionsAndRadii[index];
            const auto& color=materialLights.colorsAndCutoffs[index];
            const auto& dir=materialLights.directionsAndWet[index];
            gPortableEmissionPointWorldPosition[index*3]=worldLight.position.x;
            gPortableEmissionPointWorldPosition[index*3+1]=worldLight.position.y;
            gPortableEmissionPointWorldPosition[index*3+2]=worldLight.position.z;
            for(unsigned axis=0;axis<3;++axis) {
                gPortableEmissionPointPosition[index*3+axis]=pos[axis];
                gPortableEmissionPointColor[index*3+axis]=color[axis];
                gPortableEmissionPointDirection[index*3+axis]=dir[axis];
            }
            gPortableEmissionPointRange[index]=worldLight.radius;
            gPortableEmissionPointEyeRange[index]=pos[3];
            gPortableEmissionPointCutoff[index]=color[3];
            gPortableEmissionPointMuzzle[index]=worldLight.muzzleFlash;
        }
    }
    if(drawMapLights&&gPortableShaderProfile==3) {
        const auto& clock=worldLightClock;
        r.pspPointLights=CollectPspPointLights(session.archive.leeds2dfxEffects(),
            session.archive.leeds2dfxWorldInstances(),session.archive.nativeWorld(),clock,eye);
    }
    if(drawMapLights&&(gPortableShaderProfile==2)) {
        const auto& clock=worldLightClock;
        r.ps2PointLights=CollectPs2PointLights(session.archive.leeds2dfxEffects(),
            session.archive.leeds2dfxWorldInstances(),session.archive.nativeWorld(),clock,eye,
            lightSky.spriteBrightness);
    }
    if(session.active()&&(gPortableShaderProfile==2||gPortableShaderProfile==3)) {
        size_t muzzleCount=0;
        VisitMuzzleEmissionLights(session.runtime,[&](const CPs2PointLight& light) {
            if(muzzleCount>=8)return;
            CPs2PointLights nearby;
            if(!Ps2RegisterPointLight(nearby,light,{eye.x,eye.y,eye.z}))return;
            ++muzzleCount;
            if(gPortableShaderProfile==3) {
                CC2dPointLight point;
                point.position={light.position[0],light.position[1],light.position[2]};
                point.color=nearby.lights[0].color;point.radius=light.radius;point.muzzleFlash=true;
                r.pspPointLights.push_back(point);
            } else if(r.ps2PointLights.count<r.ps2PointLights.lights.size())
                r.ps2PointLights.lights[r.ps2PointLights.count++]=nearby.lights[0];
            else r.ps2PointLights.lights[r.ps2PointLights.lights.size()-muzzleCount]=nearby.lights[0];
        });
    }
    if(session.active()&&showVehicleBodies) {
        if(gPortableShaderProfile==2)
            RegisterVehiclePointLights(r.ps2PointLights,session.runtime,session.vehicles,
                {eye.x,eye.y,eye.z},env.carDensityMultiplier,
                session.runtime.occupiedVehicle,float(env.gameMilliseconds)*.001f);
        else if(gPortableShaderProfile==3)
            RegisterPspVehiclePointLights(r.pspPointLights,session.runtime,session.vehicles,
                {eye.x,eye.y,eye.z},env.carDensityMultiplier,
                session.runtime.occupiedVehicle,float(env.gameMilliseconds)*.001f);
    }
    if(session.active()) {
        for(const auto& visual:r.pickupVisuals)if(visual.pointLightRadius>0) {
            CPs2PointLight light;
            light.position=visual.pointLightPosition;
            light.color=visual.pointLightColor;
            light.radius=visual.pointLightRadius;
            Ps2RegisterPointLight(r.ps2PointLights,light,{eye.x,eye.y,eye.z});
        }
    }
    for(size_t axis=0;axis<3;++axis) {
        r.lightEye[axis]=float(lightView[axis]*sunlight[0]+lightView[4+axis]*sunlight[1]+lightView[8+axis]*sunlight[2]);
        gPortablePspEnvironmentS[axis]=float(lightView[axis]);
        gPortablePspEnvironmentT[axis]=-float(lightView[8+axis]);
        r.upEye[axis]=float(lightView[8+axis]);
    }
    if(gPortableShaderProfile==2)
        r.lightEye=Ps2NormalizeLightDirection(r.lightEye);
    performanceFrame.next(CRenderPerformance::Reflections);
    if(gPortableShaderProfile!=3)
        r.captureVehicleEnvironment(session,vehicleEnvironment,frame,sourceOffsets,selected,eye,float(farClip));
    else r.vehicleEnvironment=nullptr;
    if(aero) {
        auto& volume=UltraProbeVolume;
        const std::array<float,3> camera{eye.x,eye.y,eye.z};
        if(volume.locate(camera,session.archive.unpackedBytes().data())) {
            if(auto* probe=volume.next(camera)) {
                const auto captures=probe->capture.captures;
                r.captureVehicleEnvironment(session,vehicleEnvironment,frame,sourceOffsets,selected,eye,float(farClip),
                    false,0,&probe->capture,volume.activeFace);
                const bool captured=probe->capture.captures!=captures;
                if(captured)volume.captureVisibility(session.archive.nativeWorld());
                volume.finishFace(captured);
            }
            uploadUltraDiffuseVolume();
        }
    }
    r.waterReflectionState.ready=false;
    if(aero&&waterVisible&&
        WaterReflectionPlane(session.archive.nativeWorld().water,eye.x,eye.y,eye.z,r.waterReflectionHeight)) {
        r.waterReflectionState.faceSize=128;
        r.captureVehicleEnvironment(session,r.waterReflectionState,frame,sourceOffsets,selected,eye,float(farClip),true,r.waterReflectionHeight);
        std::array<float,16> reflectionProjection{};glGetFloatv(GL_PROJECTION_MATRIX,reflectionProjection.data());
        r.waterReflectionMatrix=WaterReflectionMatrix(reflectionProjection.data(),r.waterReflectionState.cameraView,r.waterReflectionHeight);
    }
    performanceFrame.next(CRenderPerformance::ShadowMap);
    if(aero&&r.shadowProgram){
        const auto& celestial=gPortableFrameCelestial;
        const auto& sun = gPortableNightLight.active ? gPortableNightLight.direction : sunlight;
        const bool activeSun = std::max(celestial.sun, gPortableNightLight.visibility) >
            (gPortableNightLight.active ? .001f : .01f);
        if (activeSun) {
            constexpr float radius = 128.f;
            GLint maximumTexture = 0, maximumRenderbuffer = 0;
            glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maximumTexture);
            glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &maximumRenderbuffer);
            const int resolution = std::max(1, std::min({4096, int(maximumTexture), int(maximumRenderbuffer)}));
            if(resolution>=32) {
                float camera[16],projection[16];
                glGetFloatv(GL_MODELVIEW_MATRIX,camera);glGetFloatv(GL_PROJECTION_MATRIX,projection);
                gPortableCascades=VcsAeroCascades(camera,projection,sun,std::min(float(farClip),340.0f),resolution/2);
            }
            if(r.shadowSize!=resolution){
                if(r.shadowColor)glDeleteTextures(1,&r.shadowColor);
                if(r.shadowDepth)glDeleteRenderbuffers(1,&r.shadowDepth);
                if(r.shadowFramebuffer)glDeleteFramebuffers(1,&r.shadowFramebuffer);
                r.shadowColor=r.shadowDepth=r.shadowFramebuffer=0;
                r.shadowSize=resolution;r.shadowValid=false;
            }
            if(!r.shadowFramebuffer){
                GLint previousFramebuffer=0,previousRenderbuffer=0;
                glGetIntegerv(GL_FRAMEBUFFER_BINDING,&previousFramebuffer);
                glGetIntegerv(GL_RENDERBUFFER_BINDING,&previousRenderbuffer);
#ifdef __ANDROID__
                GLint previousReadFramebuffer=0;
                glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&previousReadFramebuffer);
#endif
                glGenTextures(1,&r.shadowColor);
                glBindTexture(GL_TEXTURE_2D,r.shadowColor);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
                glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,resolution,resolution,0,
                    GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
                glGenRenderbuffers(1,&r.shadowDepth);
                glBindRenderbuffer(GL_RENDERBUFFER,r.shadowDepth);
                glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,resolution,resolution);
                glGenFramebuffers(1,&r.shadowFramebuffer);
                glBindFramebuffer(GL_FRAMEBUFFER,r.shadowFramebuffer);
                glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,r.shadowColor,0);
                glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,r.shadowDepth);
                r.shadowValid=glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
#ifdef __ANDROID__
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER,GLuint(previousFramebuffer));
                glBindFramebuffer(GL_READ_FRAMEBUFFER,GLuint(previousReadFramebuffer));
#else
                glBindFramebuffer(GL_FRAMEBUFFER,GLuint(previousFramebuffer));
#endif
                glBindRenderbuffer(GL_RENDERBUFFER,GLuint(previousRenderbuffer));
            }
            if(r.shadowValid){
                {
                    GLint oldViewport[4]={},oldDepthFunction=GL_LEQUAL;
                    GLfloat oldClearColour[4]={};
                    GLboolean oldColourMask[4]={};
                    glGetIntegerv(GL_VIEWPORT,oldViewport);
                    glGetIntegerv(GL_DEPTH_FUNC,&oldDepthFunction);
                    glGetFloatv(GL_COLOR_CLEAR_VALUE,oldClearColour);
                    glGetBooleanv(GL_COLOR_WRITEMASK,oldColourMask);
                    glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_VIEWPORT_BIT);
                    GLint oldFramebuffer=0;
                    glGetIntegerv(GL_FRAMEBUFFER_BINDING,&oldFramebuffer);
                    glBindFramebuffer(GL_FRAMEBUFFER,r.shadowFramebuffer);
                    glViewport(0,0,resolution,resolution);
                    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
                    glDisable(GL_SCISSOR_TEST);
                    glDisable(GL_BLEND);glDisable(GL_CULL_FACE);
                    glDisable(GL_ALPHA_TEST);glEnable(GL_DEPTH_TEST);
                    glDepthFunc(GL_LESS);glDepthMask(GL_TRUE);
                    glClearColor(1,1,1,1);
                    #ifdef __ANDROID__
                    glClearDepthf(1.0f);
                    #else
                    glClearDepth(1.0);
                    #endif
                    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                    const unsigned cascadeCount=gPortableCascades.valid?3:1;
                    for(unsigned cascade=0;cascade<cascadeCount;++cascade) {
                    if(gPortableCascades.valid) {
                        const int tile=resolution/2;
                        glViewport(int(cascade%2)*tile,int(cascade/2)*tile,tile,tile);
                        const auto& cascadeFrame=gPortableCascades.frames[cascade];
                        glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadMatrixf(cascadeFrame.projection.data());
                        glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadMatrixf(cascadeFrame.view.data());
                    }else if(gPortableNightLight.active){
                        const auto moonFrame=AeroMoonShadowFrame({eye.x,eye.y,eye.z},sun,radius,resolution);
                        glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadMatrixf(moonFrame.projection.data());
                        glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadMatrixf(moonFrame.view.data());
                    }else{
                        glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();
                        glOrtho(-radius,radius,-radius,radius,-radius*4,radius*4);
                        glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();
                        const CVector shadowEye{
                            eye.x+sun[0]*radius*1.5f,eye.y+sun[1]*radius*1.5f,
                            eye.z+sun[2]*radius*1.5f};
                        const CVector shadowUp=std::abs(sun[2])>.94f?
                            CVector{0,1,0}:CVector{0,0,1};
                        lookAt(shadowEye,eye,shadowUp);
                    }
                    double shadowProj[16],shadowCamera[16];
                    glGetDoublev(GL_PROJECTION_MATRIX,shadowProj);
                    glGetDoublev(GL_MODELVIEW_MATRIX,shadowCamera);
                    for(int k=0;k<16;++k){
                        r.shadowProjection[k]=float(shadowProj[k]);
                        r.shadowView[k]=float(shadowCamera[k]);
                    }
                    CViewFrustum shadowFrustum;
                    shadowFrustum.set(shadowProj,shadowCamera);
                    glUseProgram(r.shadowProgram);
                    glUniform1i(glGetUniformLocation(r.shadowProgram,"tex0"),0);
                    const GLint shadowTextured=glGetUniformLocation(r.shadowProgram,"uUseTexture");
                    glActiveTexture(GL_TEXTURE0);
                    glClientActiveTexture(GL_TEXTURE0);
                    glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
                    glDisableClientState(GL_NORMAL_ARRAY);
                    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
                    glEnableClientState(GL_COLOR_ARRAY);
                    glEnableClientState(GL_VERTEX_ARRAY);
                    CWorldDrawVertices shadowVertices;
                    CWorldIndexBatches shadowIndices;
                    CNativeUvCoordinates shadowCoordinates;
                    std::vector<std::array<float,4>> shadowColors;
                    for(size_t area=0;area<session.areas.size();++area){
                        const auto& browser=*session.areas[area];
                        for(size_t index=0;index<browser.placements().size();++index){
                            if(!selected[sourceOffsets[area]+index])continue;
                            const auto& placement=browser.placements()[index];
                            if(!WorldCastsShadow(placement))continue;
                            const auto found=frame[area].findMesh(placement);
                            const auto* mesh=browser.placementModelSwap(index);
                            if(!mesh&&found)mesh=found->draw;
                            if(mesh)mesh=&mesh->forVegetationDraw(aero,placement,eye,
                                aero);
                            if(!mesh||mesh->vertices.empty()||mesh->triangles.empty()||
                                !shadowFrustum.visible(mesh->bounds,placement.matrix))continue;
                            shadowVertices.prepare(*mesh,r.meshEffects,r.meshTime,placement.matrix,false,
                                mesh->nativeVegetation?&aeroWorldMotion:nullptr);
                            shadowIndices.build(*mesh,false);
                            if(shadowIndices.indices.empty())continue;
                            shadowColors.resize(shadowVertices.count);
                            for(size_t vertex=0;vertex<shadowVertices.count;++vertex)
                                shadowColors[vertex]={1.0f,1.0f,1.0f,
                                    WorldShadowVertexAlpha(shadowVertices.vertices[vertex])};
                            glPushMatrix();glMultMatrixf(placement.matrix);
                            r.deform(eMeshCategory::World,MeshEffectBounds(mesh->bounds),
                                mesh->resourceIndex,placement.matrix);
                            glVertexPointer(3,GL_FLOAT,sizeof(CWorldMeshVertex),
                                &shadowVertices.vertices->x);
                            glTexCoordPointer(2,GL_FLOAT,sizeof(CWorldMeshVertex),
                                &shadowVertices.vertices->u);
                            glColorPointer(4,GL_FLOAT,sizeof(shadowColors.front()),shadowColors.data());
                            for(const auto& range:shadowIndices.ranges) {
                                const auto* source=frame[area].resolveTexture(int32_t(range.materialId),*mesh,placement);
                                GLuint texture=r.worldTexture(session,area,source);
                                shadowCoordinates.prepare(&shadowVertices.vertices->u, shadowVertices.count,
                                    sizeof(CWorldMeshVertex),
                                    WorldUvOffset(texture ? source : nullptr, uvSeconds));
                                glTexCoordPointer(2, GL_FLOAT, GLsizei(shadowCoordinates.stride),
                                    shadowCoordinates.data);
                                glBindTexture(GL_TEXTURE_2D,texture?texture:r.whiteTexture);
                                glUniform1i(shadowTextured,texture?1:0);
                                glDrawElements(GL_TRIANGLES,GLsizei(range.indexCount),GL_UNSIGNED_INT,
                                    shadowIndices.indices.data()+range.firstIndex);
                            }
                            glPopMatrix();
                        }
                    }
                    glPopClientAttrib();
                    glUseProgram(0);
                    glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();
                    glMatrixMode(GL_MODELVIEW);
                    }
                    glBindFramebuffer(GL_FRAMEBUFFER,GLuint(oldFramebuffer));
                    glPopAttrib();
                    glViewport(oldViewport[0],oldViewport[1],oldViewport[2],oldViewport[3]);
                    glDepthFunc(GLenum(oldDepthFunction));
                    glColorMask(oldColourMask[0],oldColourMask[1],oldColourMask[2],oldColourMask[3]);
                    glClearColor(oldClearColour[0],oldClearColour[1],oldClearColour[2],oldClearColour[3]);
                    r.shadowRadius=radius;
                }
                double currentView[16];glGetDoublev(GL_MODELVIEW_MATRIX,currentView);
                float viewFloat[16],inverse[16],combined[16];
                for(int k=0;k<16;++k)viewFloat[k]=float(currentView[k]);
                if(inverseMatrix(viewFloat,inverse)){
                    multiplyMatrices(r.shadowView.data(),inverse,combined);
                    multiplyMatrices(r.shadowProjection.data(),combined,gPortableEyeToShadow.data());
                    if(gPortableCascades.valid)
                        gPortableEyeToShadow=AeroCascadeAtlasMatrix(gPortableCascades.eyeToLight[2],2);
                    gPortableShadowReady=true;
                    gPortableShadowTexture=r.shadowColor;
                    gPortableShadowSize=resolution;
                }
            }
        }
    }

    GLuint worldProgram=r.programs[size_t(eShaderKind::World)];
#ifndef __ANDROID__
    if (aero && !r.portableTessellationAttempted) {
        r.portableTessellationAttempted = true;
        compilePortableTessellation(r.portableTessellationProgram, r.portablePatchParameter);
    }
    const bool tessellatedWorld = aero &&
        r.portableTessellationProgram && r.portablePatchParameter;
    GLint previousPatchVertices = 3;
    if (tessellatedWorld) {
        worldProgram = r.portableTessellationProgram;
        glGetIntegerv(GL_PATCH_VERTICES, &previousPatchVertices);
        r.portablePatchParameter(GL_PATCH_VERTICES, 3);
    }
#endif
    r.pspEnvironmentReady=false;
    r.pspEnvironmentStrength=PspEarlyEnvironmentStrength(env.hour);
    setProgram(worldProgram,sky,false,&r.lightEye,&r.upEye,r.rain,eShaderKind::World,true);
#ifndef __ANDROID__
    if (tessellatedWorld) {
        glUniform1f(glGetUniformLocation(worldProgram,"uTessellationLevel"),6.0f);
        glUniform1i(glGetUniformLocation(worldProgram,"uCharacterTessellation"),0);
        GLint patchViewport[4]{};glGetIntegerv(GL_VIEWPORT,patchViewport);
        glUniform2f(glGetUniformLocation(worldProgram,"uTessellationViewport"),float(patchViewport[2]),float(patchViewport[3]));
            glUniform1f(glGetUniformLocation(worldProgram,"uTessellationWorldPerEye"),
                1.f/std::max(.000001f,std::hypot(r.pspView[0],r.pspView[1],r.pspView[2])));
    }
#endif
    // Submit the authored vertices once per mesh. Expanding every triangle
    // repeats both CPU vertex copies and GPU transforms at shared corners.
    performanceFrame.next(CRenderPerformance::World);
    constexpr size_t indexCapacity = 12288;
    std::unique_ptr<uint32_t[]> indices(new uint32_t[indexCapacity]);
    size_t indexCount = 0;
    std::vector<std::array<uint8_t,4>> mixedPrelights;
    CNativeUvCoordinates animatedCoordinates;
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_VERTEX_ARRAY);
    GLuint activeWorldProgram=worldProgram;
    GLint useTextureLocation=glGetUniformLocation(worldProgram,"uUseTexture");
    int texturedState=-1;
    const bool pspWorld=gPortableShaderProfile==3;
    auto phases=WorldRenderPhases(sources,sourceOffsets,
        cameraSelected.empty()?selected:cameraSelected,drawRanges);
    // # Trace immutable render geometry. Per-hit material alpha is sampled by the worker; animated or unresolved materials do not cast AO.
    const bool geometryAoActive=aero && session.active() &&
        (!r.meshEffects || !r.meshEffects->enabled(eMeshCategory::World));
    if(!geometryAoActive) {
        if(r.geometryAoEnabled) {
            ++r.geometryAoGeneration;
            r.geometryAoScene->cancel();
            r.geometryAoWorker->activate(r.geometryAoGeneration);
            r.geometryAoKeys.clear();r.geometryAoTextureKeys.clear();r.geometryAoTargets.clear();r.geometryAoPatches.clear();
            r.geometryAoScheduled.clear();r.geometryAoIncluded.clear();r.geometryAoReady.reset();
            r.geometryAoEnabled=false;
        }
    } else {
        struct Candidate {
            const CWorldMesh* mesh;
            const CWorldPlacement* placement;
            size_t area;
            uint32_t id;
            float distance;
        };
        const std::array<float,3> tile{std::floor(eye.x/32.0f)*32.0f+16.0f,
            std::floor(eye.y/32.0f)*32.0f+16.0f,std::floor(eye.z/32.0f)*32.0f+16.0f};
        std::vector<Candidate> nearby,candidates;
        for(const auto& submitted:phases[0]) {
            const size_t global=sourceOffsets[submitted.area]+submitted.index;
            if(global>=UINT32_MAX)continue;
            const auto& browser=*session.areas[submitted.area];
            const auto& placement=browser.placements()[submitted.index];
            const float distance=std::hypot(placement.boundX-tile[0],placement.boundY-tile[1],
                placement.boundZ-tile[2])-std::max(0.0f,placement.boundRadius);
            if(!std::isfinite(distance)||distance>36.0f)continue;
            const auto found=frame[submitted.area].findMesh(placement);
            const auto* mesh=browser.placementModelSwap(submitted.index);
            if(!mesh&&found)mesh=found->draw;
            if(!mesh||mesh->vertices.empty()||mesh->triangles.empty()||
                mesh->nativeAlphaBlend||mesh->nativeVegetation)continue;
            std::array<float,16> transform{},inverse{};
            std::copy_n(placement.matrix,16,transform.begin());
            if(!revcs_render_bvh::inverseAffine(transform,inverse))continue;
            nearby.push_back({mesh,&placement,submitted.area,uint32_t(global),distance});
        }
        float sceneRadius=36.0f;
        for(const float radius:{36.0f,28.0f,20.0f,12.0f}) {
            candidates.clear();std::set<const CWorldMesh*> uniqueMeshes;
            size_t triangleBudget=0;
            for(const auto& candidate:nearby)if(candidate.distance<=radius) {
                candidates.push_back(candidate);
                if(uniqueMeshes.insert(candidate.mesh).second)triangleBudget+=candidate.mesh->triangles.size();
            }
            sceneRadius=radius;
            if(candidates.size()<=512 && triangleBudget<=250000)break;
        }
        std::vector<CGeometryAoPlacementKey> keys;
        keys.reserve(candidates.size());
        for(const auto& candidate:candidates)
            keys.push_back(GeometryAoPlacementKey(*candidate.mesh,
                candidate.placement->matrix,candidate.id));
        std::vector<CGeometryAoTextureKey> textureKeys;
        for(const auto& area:session.areas)
            for(const auto& texture:area->directTextures())
                textureKeys.push_back(GeometryAoTextureKey(texture));
        const auto revision=session.archive.contentRevision();
        if(!r.geometryAoEnabled || r.geometryAoArchiveRevision!=revision ||
            r.geometryAoTile!=tile || r.geometryAoRadius!=sceneRadius || r.geometryAoKeys!=keys ||
            r.geometryAoTextureKeys!=textureKeys) {
            if(!r.geometryAoScene)r.geometryAoScene=std::make_unique<CRenderGeometryWorker>();
            if(!r.geometryAoWorker)r.geometryAoWorker=std::make_unique<CGeometryAoWorker>();
            r.geometryAoEnabled=true;r.geometryAoArchiveRevision=revision;
            r.geometryAoTile=tile;r.geometryAoRadius=sceneRadius;
            r.geometryAoKeys=std::move(keys);r.geometryAoTextureKeys=std::move(textureKeys);
            ++r.geometryAoGeneration;
            r.geometryAoScene->cancel();r.geometryAoWorker->activate(r.geometryAoGeneration);
            r.geometryAoTargets.clear();r.geometryAoPatches.clear();r.geometryAoScheduled.clear();
            r.geometryAoIncluded.clear();r.geometryAoReady.reset();
            std::set<const CWorldMesh*> uniqueMeshes;
            size_t triangleBudget=0;
            for(const auto& candidate:candidates)
                if(uniqueMeshes.insert(candidate.mesh).second)triangleBudget+=candidate.mesh->triangles.size();
            if(candidates.size()<=512 && triangleBudget<=250000) {
                CRenderGeometrySnapshotBuilder builder(r.geometryAoGeneration);
                std::map<const CWorldMesh*,std::vector<uint32_t>> meshMaterials;
                for(const auto& candidate:candidates) {
                    auto foundMaterials=meshMaterials.find(candidate.mesh);
                    if(foundMaterials==meshMaterials.end()) {
                        std::set<uint32_t> ids;
                        for(const auto& triangle:candidate.mesh->triangles)ids.insert(triangle.textureId);
                        foundMaterials=meshMaterials.emplace(candidate.mesh,
                            std::vector<uint32_t>(ids.begin(),ids.end())).first;
                    }
                    std::vector<CRenderGeometrySnapshot::Material> materials;
                    materials.reserve(foundMaterials->second.size());
                    for(const auto id:foundMaterials->second) {
                        CRenderGeometrySnapshot::Material material;
                        material.id=id;
                        const auto* source=frame[candidate.area].resolveTexture(int32_t(id),
                            *candidate.mesh,*candidate.placement);
                        if(source) {
                            material.textured=true;material.rgba=source->rgba;
                            material.width=source->width;material.height=source->height;
                            material.known=source->width>0 && source->height>0 &&
                                source->rgba.size()==size_t(source->width)*size_t(source->height)*4u;
                            if(WorldUvAnimation(source).animated())material.known=false;
                        }
                        materials.push_back(std::move(material));
                    }
                    const bool native=candidate.placement->nativeInstanceIndex!=UINT32_MAX;
                    builder.add(*candidate.mesh,candidate.placement->matrix,candidate.id,
                        std::move(materials),true,native,!native||candidate.mesh->nativeAlphaTest);
                    if(candidate.mesh->vertices.size()<=4096 && candidate.mesh->triangles.size()<=8192) {
                        Resources::GeometryAoTarget target;
                        target.mesh=*candidate.mesh;target.id=candidate.id;
                        target.distance=std::hypot(candidate.placement->boundX-eye.x,
                            candidate.placement->boundY-eye.y,candidate.placement->boundZ-eye.z);
                        std::copy_n(candidate.placement->matrix,16,target.transform.begin());
                        r.geometryAoTargets.push_back(std::move(target));
                    }
                }
                std::sort(r.geometryAoTargets.begin(),r.geometryAoTargets.end(),
                    [](const auto& first,const auto& second){return first.distance<second.distance;});
                r.geometryAoScene->submit(builder.finish());
            }
        }
        r.geometryAoScene->setPaused(!r.geometryAoWorkAllowed);
        r.geometryAoWorker->setPaused(!r.geometryAoWorkAllowed);
        if(!r.geometryAoReady) {
            r.geometryAoReady=r.geometryAoScene->result(r.geometryAoGeneration);
            if(r.geometryAoReady)r.geometryAoIncluded.insert(r.geometryAoReady->includedPlacements.begin(),
                r.geometryAoReady->includedPlacements.end());
        }
        if(r.geometryAoReady) {
            for(auto entry=r.geometryAoScheduled.begin();entry!=r.geometryAoScheduled.end();) {
                auto result=r.geometryAoWorker->take(r.geometryAoGeneration,*entry);
                if(!result) {++entry;continue;}
                r.geometryAoPatches[*entry]=std::move(result);
                entry=r.geometryAoScheduled.erase(entry);
            }
            for(const auto& target:r.geometryAoTargets) {
                if(r.geometryAoPatches.size()+r.geometryAoScheduled.size()>=64)break;
                if(!r.geometryAoIncluded.count(target.id)||r.geometryAoPatches.count(target.id)||
                    r.geometryAoScheduled.count(target.id))continue;
                CGeometryAoWorker::Job job;
                job.geometry=r.geometryAoReady;job.mesh=target.mesh;job.transform=target.transform;
                job.generation=r.geometryAoGeneration;job.placement=target.id;
                job.radius=5.0f;job.bias=.02f;job.samples=16;
                job.limitReceivers=true;job.receiverCenter=r.geometryAoTile;
                job.receiverRadius=std::max(0.0f,r.geometryAoRadius-job.radius);
                if(!r.geometryAoWorker->submit(std::move(job)))break;
                r.geometryAoScheduled.insert(target.id);
            }
        }
    }
    const bool aeroWater = aero && r.aeroWaterProgram != 0;
    const bool drawPoolWater=aeroWater&&waterVisible;
    std::vector<CVector> poolWater;
    CWorldDrawVertices motionVertices;
    for(unsigned phase=0;phase<4;++phase) {
        glDisable(GL_BLEND); glDisable(GL_ALPHA_TEST); glDepthMask(phase==0?GL_TRUE:GL_FALSE);
        if (phase==1) {glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);}
        if (phase==3) {glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE);}
        for (const auto& submitted : phases[phase]) {
            const size_t area=submitted.area;
            const size_t index=submitted.index;
            const auto& browser=*session.areas[area];
            const auto& placement=browser.placements()[index];
            const bool nativeScenery=placement.nativeInstanceIndex!=UINT32_MAX;
            const auto found=frame[area].findMesh(placement);
            const auto* mesh=browser.placementModelSwap(index);
            if (!mesh&&found) mesh=found->draw;
            const auto surfaceOwner=mesh&&aero?SurfaceModelName(browser.resourceDisplayName(mesh->resourceIndex)):eSurfaceOwner::Other;
            if(mesh)mesh=&mesh->forVegetationDraw(aero,placement,eye,
                                aero);
            if (!mesh||mesh->vertices.empty()||mesh->triangles.empty()||!frustum.visible(mesh->bounds,placement.matrix)) continue;
            const CGeometryAoWorker::Result* geometryAo=nullptr;
            if(geometryAoActive&&phase==0) {
                const size_t global=sourceOffsets[area]+index;
                if(global<UINT32_MAX) {
                    const auto foundAo=r.geometryAoPatches.find(uint32_t(global));
                    if(foundAo!=r.geometryAoPatches.end() &&
                        foundAo->second->generation==r.geometryAoGeneration &&
                        foundAo->second->visibility.size()==mesh->vertices.size())
                        geometryAo=foundAo->second.get();
                }
            }
            if(geometryAo) {
                glClientActiveTexture(GL_TEXTURE2);
                glEnableClientState(GL_TEXTURE_COORD_ARRAY);
                glTexCoordPointer(1,GL_FLOAT,0,geometryAo->visibility.data());
                glClientActiveTexture(GL_TEXTURE0);
            }
            const auto objectLights=worldLightState.object(mesh->nativeModelInfoId,
                placement.nativePoolHeader,placement.nativePoolIndex);
            glPushMatrix(); glMultMatrixf(placement.matrix);
            r.deform(eMeshCategory::World,MeshEffectBounds(mesh->bounds),mesh->resourceIndex,placement.matrix);
            motionVertices.prepare(*mesh,r.meshEffects,r.meshTime,placement.matrix,false,&aeroWorldMotion);
            const auto* vertices=motionVertices.vertices;
            glTexCoordPointer(2,GL_FLOAT,sizeof(CWorldMeshVertex),&vertices->u);
            glVertexPointer(3,GL_FLOAT,sizeof(CWorldMeshVertex),&vertices->x);
            glEnableClientState(GL_NORMAL_ARRAY);
            glNormalPointer(GL_FLOAT,sizeof(CWorldMeshVertex),
                (gPortableShaderProfile==2)?&vertices->ps2Nx:&vertices->nx);
            const bool anyPrelight=std::any_of(mesh->vertices.begin(),mesh->vertices.end(),
                [](const auto& vertex){return vertex.hasPrelight;});
            const bool ps2Colors=(gPortableShaderProfile==2)&&
                std::all_of(mesh->vertices.begin(),mesh->vertices.end(),
                    [](const auto& vertex){return vertex.hasPs2Color;});
            if(ps2Colors) {
                glEnableClientState(GL_COLOR_ARRAY);
                glColorPointer(4,GL_UNSIGNED_BYTE,sizeof(CWorldMeshVertex),vertices->ps2Color.data());
            } else if(!anyPrelight) {
                glDisableClientState(GL_COLOR_ARRAY);glColor4f(1,1,1,1);
            } else {
                glEnableClientState(GL_COLOR_ARRAY);
                const bool allPrelit=std::all_of(mesh->vertices.begin(),mesh->vertices.end(),
                    [](const auto& vertex){return vertex.hasPrelight;});
                if(allPrelit)glColorPointer(nativeScenery?4:3,GL_UNSIGNED_BYTE,sizeof(CWorldMeshVertex),&vertices->red);
                else {
                    mixedPrelights.resize(mesh->vertices.size());
                    for(size_t vertex=0;vertex<mesh->vertices.size();++vertex) {
                        const auto& point=mesh->vertices[vertex];
                        mixedPrelights[vertex]=point.hasPrelight?std::array<uint8_t,4>{point.red,point.green,point.blue,nativeScenery?point.alpha:uint8_t(255)}:
                            std::array<uint8_t,4>{255,255,255,255};
                    }
                    glColorPointer(4,GL_UNSIGNED_BYTE,sizeof(mixedPrelights.front()),mixedPrelights.data());
                }
            }
            const auto flushIndices=[&](){
                if(indexCount==0)return;
#ifndef __ANDROID__
                glDrawElements(tessellatedWorld&&!mesh->grassTessellated ? GL_PATCHES : GL_TRIANGLES,
                    GLsizei(indexCount),GL_UNSIGNED_INT,indices.get());
#else
                glDrawElements(GL_TRIANGLES,GLsizei(indexCount),GL_UNSIGNED_INT,indices.get());
#endif
                indexCount=0;
            };
            const unsigned transparentPasses=skipAlphaTest ? 1 : WorldAlphaPassCount(
                gPortableShaderProfile,phase,nativeScenery);
            for(unsigned transparentPass=0;transparentPass<transparentPasses;++transparentPass) {
                const bool transparentReplay=transparentPass==1;
                uint32_t lastMaterial=UINT32_MAX-1;
                uint32_t lastPspStrip=UINT32_MAX-1;
                bool waterMaterial=false;
                for (const auto& triangle:mesh->triangles) {
                    if (triangle.a>=mesh->vertices.size()||triangle.b>=mesh->vertices.size()||triangle.c>=mesh->vertices.size()) continue;
                    if (lastMaterial!=triangle.textureId ||
                        (gPortableShaderProfile==3&&lastPspStrip!=triangle.pspStripIndex)) {
                        flushIndices();lastMaterial=triangle.textureId;
                        lastPspStrip=triangle.pspStripIndex;
                        const auto* source=frame[area].resolveTexture(int32_t(lastMaterial),*mesh,placement);
                        waterMaterial=drawPoolWater&&source&&
                            DecorativeWaterTexture(*source,WorldRasterHint(browser,*source));
                        GLuint texture=r.worldTexture(session,area,source);
                        animatedCoordinates.prepare(&vertices->u, mesh->vertices.size(),
                            sizeof(CWorldMeshVertex),
                            WorldUvOffset(texture ? source : nullptr, uvSeconds));
                        glTexCoordPointer(2, GL_FLOAT, GLsizei(animatedCoordinates.stride),
                            animatedCoordinates.data);
                        glBindTexture(GL_TEXTURE_2D,texture?texture:r.whiteTexture);
#ifndef __ANDROID__
                        if (texture && source) {
                            const bool qualityProfile = gPortableShaderProfile != PspShaderProfile;
                            const size_t mipCount = qualityProfile ?
                                AuthoredMipCount(source->width, source->height, source->mipLevels) : 0;
                            gPortableTextureQuality.applyMaterial(gPortableGraphicsQuality, qualityProfile,
                                SDL_GL_GetCurrentContext(), mipCount);
                        }
#endif
                        const int textured=texture!=0;
                        bool fractional=nativeScenery&&mesh->nativeAlphaBlend;
                        if(phase==2&&source&&!nativeScenery) {
                            auto alpha=frame[area].fractionalAlpha.find(source);
                            if(alpha==frame[area].fractionalAlpha.end())
                                alpha=frame[area].fractionalAlpha.emplace(source,translucent(*source)).first;
                            fractional=alpha->second;
                        }
                        const bool vegetation=nativeScenery?mesh->nativeVegetation:phase==2&&textured&&!fractional;
                        const bool ps2Profile=gPortableShaderProfile==2;
                        const auto worldKind=(gPortableShaderProfile==3||ps2Profile)&&nativeScenery&&mesh->nativeHasNormals?
                            eShaderKind::Generic:vegetation?eShaderKind::Vegetation:eShaderKind::World;
                        GLuint materialProgram=r.programs[size_t(worldKind)];
#ifndef __ANDROID__
                        if (tessellatedWorld&&!mesh->grassTessellated) materialProgram = r.portableTessellationProgram;
#endif
                        if(materialProgram!=activeWorldProgram) {
                            activeWorldProgram=materialProgram;
                            setProgram(activeWorldProgram,sky,false,&r.lightEye,&r.upEye,r.rain,worldKind,true);
                            useTextureLocation=glGetUniformLocation(activeWorldProgram,"uUseTexture");
                            texturedState=-1;
                        }
                        glUniform1i(glGetUniformLocation(activeWorldProgram,"uAeroMaterialKind"),int(worldKind));
                        glUniform1i(glGetUniformLocation(activeWorldProgram,"uAeroWorld"),1);
                        const bool foliage=mesh->nativeVegetation||mesh->roundedTrunk||surfaceOwner==eSurfaceOwner::Vegetation;
                        const int ultraMaterial=gPortableShaderProfile==AeroShaderProfile&&source?
                            int(UltraMaterialClass(source->name,0,false,foliage,phase==0)):0;
                        glUniform1i(glGetUniformLocation(activeWorldProgram,"uUltraMaterialClass"),ultraMaterial);
                        const bool objectDetail=(gPortableShaderProfile==AeroShaderProfile)&&source&&texture&&
                            (nativeScenery||vegetation||foliage||surfaceOwner==eSurfaceOwner::Prop);
                        GLuint detail=0;
                        if(objectDetail){
                            glActiveTexture(GL_TEXTURE4);
                            detail=r.surfaceNormals.bind(texture,*source,&browser.directTextures());
                            glBindTexture(GL_TEXTURE_2D,detail);glActiveTexture(GL_TEXTURE0);
                            glUniform2f(glGetUniformLocation(activeWorldProgram,"uAeroObjectTexel"),1.f/source->width,1.f/source->height);
                        }
                        glUniform1i(glGetUniformLocation(activeWorldProgram,"uHasNormalMap"),detail?1:0);
                        glUniform1i(glGetUniformLocation(activeWorldProgram,"uAeroObjectNormal"),detail?1:0);
                        glUniform1f(glGetUniformLocation(activeWorldProgram,"uAeroObjectPom"),
                            detail&&gPortableShaderProfile==AeroShaderProfile&&foliage&&!fractional?.015f:0.f);
                        if(detail&&foliage)glUniform1f(glGetUniformLocation(activeWorldProgram,"uAeroWorldPerEye"),1.f/std::max(.000001f,std::hypot(r.pspView[0],r.pspView[1],r.pspView[2])));
                        glUniform1i(glGetUniformLocation(activeWorldProgram,"uAeroGroundTexture"),
                            phase==0 && source && AeroGroundTexture(source->name) ? 1 : 0);
#ifndef __ANDROID__
                        if (tessellatedWorld) {
                            const bool displacement = !mesh->grassTessellated && !objectDetail && phase == 0 && texture && source &&
                                !vegetation && !fractional &&
                                (!nativeScenery || (!mesh->nativeAlphaTest && !mesh->nativeAlphaBlend));
                            glUniform1i(glGetUniformLocation(activeWorldProgram,"uHasNormalMap"),(detail||displacement)?1:0);
                            glUniform1i(glGetUniformLocation(activeWorldProgram,"uDisplacementEnabled"),displacement ? 1 : 0);
                        }
#endif
                        glUniform1i(glGetUniformLocation(activeWorldProgram,"uGeometryAoEnabled"),geometryAo?1:0);
                        const GLint emissionLocation=glGetUniformLocation(activeWorldProgram,"uEmissiveStrength");
                        if(emissionLocation>=0)
                            glUniform1f(emissionLocation,
                                objectLights.emissionEnabled()?PortableEmission(source):0.0f);
                        if(textured!=texturedState) {
                            if(textured)glEnable(GL_TEXTURE_2D);else glDisable(GL_TEXTURE_2D);
                            glUniform1i(useTextureLocation,textured);
                            texturedState=textured;
                        }
                        glUniform1f(glGetUniformLocation(activeWorldProgram,"uPs2ColorScale"),
                            textured||nativeScenery?255.0f/128.0f:1.0f);
                        if(ps2Profile) {
                            glUniform1i(glGetUniformLocation(activeWorldProgram,"uPs2BudokaiReflection"),0);
                            const bool litNativeModel=nativeScenery&&mesh->nativeHasNormals;
                            if(litNativeModel)r.applyPs2LocalLights(activeWorldProgram);
                            const float intensity=litNativeModel?mesh->nativeMaterialEffect:0.0f;
                            const GLuint reflection=intensity>0.0f&&r.ps2EnvironmentReady?r.ps2EnvironmentTexture:0;
                            glUniform1i(glGetUniformLocation(activeWorldProgram,"uDualTextureMode"),reflection?2:0);
                            glUniform1f(glGetUniformLocation(activeWorldProgram,"uPs2EnvironmentCoefficient"),
                                float(Ps2EnvironmentCoefficient(intensity,1.0f,ePs2LightingGame::ViceCityStories)));
                            glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,reflection);
                            glActiveTexture(GL_TEXTURE0);
                        }
                        if(gPortableShaderProfile==3) {
                            if(nativeScenery&&mesh->nativeHasNormals)r.applyPspLocalLights(activeWorldProgram);
                            glUniform1i(glGetUniformLocation(activeWorldProgram,"uPspPrelitModel"),
                                nativeScenery&&!mesh->nativeHasNormals?1:0);
                            setPspTextureSize(activeWorldProgram,source?source->width:0,source?source->height:0,
                                source?AuthoredMipCount(source->width,source->height,source->mipLevels):0);
                            const auto* strip=lastPspStrip<mesh->pspStrips.size()?&mesh->pspStrips[lastPspStrip]:nullptr;
                            glUniform1i(glGetUniformLocation(activeWorldProgram,"uPspTextureLodMode"),strip?2:0);
                            float slope=strip?PspWorldTextureLodSlope(strip->textureLodSlope):1.0f;
                            if(strip&&strip->modelSlope&&source)
                                slope=PspModelTextureLodSlope(strip->textureLodSlope,
                                    float(source->width),PspTextureCameraFactor(float(projection[0])));
                            glUniform1f(glGetUniformLocation(activeWorldProgram,"uPspTextureLodSlope"),
                                slope);
                            glUniform1f(glGetUniformLocation(activeWorldProgram,"uPspDepthOffset"),
                                strip&&strip->depthCenterOffset?-4.0f/65535.0f:0.0f);
                            if(strip&&strip->cullBackFaces){glEnable(GL_CULL_FACE);glCullFace(GL_BACK);}
                            else glDisable(GL_CULL_FACE);
                        }
                        const bool pspTransparent=pspWorld&&phase==2&&!nativeScenery;
                        const bool vcsCompiled=VcsPs2CompiledWorld(gPortableShaderProfile,nativeScenery);
                        if(vcsCompiled) {
                            BindWorldAlphaPass(gPortableShaderProfile,phase,transparentPass);
                        } else if(pspTransparent) {
                            glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
                            glDepthMask(transparentReplay?GL_FALSE:GL_TRUE);
                        } else if(phase==3) {
                            glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE);glDepthMask(GL_FALSE);
                        } else if(phase==2&&fractional) {
                            glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
                            glDepthMask(nativeScenery&&mesh->nativeAlphaTest?GL_TRUE:GL_FALSE);
                        } else if(phase==1) {
                            glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
                            glDepthMask(GL_FALSE);
                        } else {
                            glDisable(GL_BLEND);glDepthMask(GL_TRUE);
                        }
                        if(pspTransparent) {
                            glEnable(GL_ALPHA_TEST);
                            glAlphaFunc(transparentReplay?GL_LESS:GL_GREATER,240.0f/255.0f);
                        } else if(!vcsCompiled&&(gPortableShaderProfile==3||
                            (nativeScenery?mesh->nativeAlphaTest:textured&&!fractional))) {
                            glEnable(GL_ALPHA_TEST);
                            glAlphaFunc(gPortableShaderProfile==3?GL_GEQUAL:GL_GREATER,
                                gPortableShaderProfile==3?8.0f/255.0f:.08f);
                        }
                        else if(!vcsCompiled)glDisable(GL_ALPHA_TEST);
                        ApplyDebugFaceSettings();
                    }
                    // # Pool walls can share a raster with the surface. Move only level faces into the water pass.
                    if(waterMaterial&&DecorativeWaterTriangle(*mesh,triangle.a,triangle.b,triangle.c,placement.matrix)) {
                        if(!transparentReplay) {
                            const auto& m=placement.matrix;
                            for(const auto vertex:{triangle.a,triangle.b,triangle.c}) {
                                const auto& v=vertices[vertex];
                                poolWater.push_back({
                                    m[0]*v.x+m[4]*v.y+m[8]*v.z+m[12],
                                    m[1]*v.x+m[5]*v.y+m[9]*v.z+m[13],
                                    m[2]*v.x+m[6]*v.y+m[10]*v.z+m[14]});
                            }
                        }
                        continue;
                    }
                    indices[indexCount++]=triangle.a;
                    indices[indexCount++]=triangle.b;
                    indices[indexCount++]=triangle.c;
                    if(indexCount==indexCapacity)flushIndices();
                }
                flushIndices();
            }
            if(geometryAo) {
                glUniform1i(glGetUniformLocation(activeWorldProgram,"uGeometryAoEnabled"),0);
                glClientActiveTexture(GL_TEXTURE2);glDisableClientState(GL_TEXTURE_COORD_ARRAY);
                glClientActiveTexture(GL_TEXTURE0);
            }
            glPopMatrix();++r.renderedPlacements;
        }
    }
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
#ifndef __ANDROID__
    if (tessellatedWorld) {
        r.portablePatchParameter(GL_PATCH_VERTICES, previousPatchVertices);
        glUseProgram(0);
    }
#endif
    if(gPortableShaderProfile==3 || (DebugRender.enabled && DebugRender.cullingChanged))glDisable(GL_CULL_FACE);
#ifndef __ANDROID__
    if(aero&&!aeroClusterLights.empty()&&
        !UltraClusterBuffer.available()) {
        std::array<float,16> clusterView{},clusterProjection{};
        std::transform(view,view+16,clusterView.begin(),[](double value){return float(value);});
        std::transform(projection,projection+16,clusterProjection.begin(),[](double value){return float(value);});
        r.aeroClustered.draw(aeroClusterLights,clusterView.data(),clusterProjection.data(),SDL_GL_GetCurrentContext());
    }
#endif
    performanceFrame.next(CRenderPerformance::Water);
    FrameActorTextures actorTextures;
    const auto palette=NativeVehiclePalette(session.archive.unpackedBytes(),session.vcs());
    const auto drawCutsceneActors=[&]() {
        glPushMatrix();glTranslatef(env.cutscene.offsetX,env.cutscene.offsetY,env.cutscene.offsetZ);
        for(const auto& actor:session.cutscene.scene().actors()) {
            const std::array<float,3> position{actor.entityMatrix[12],
                actor.entityMatrix[13],actor.entityMatrix[14]};
            CHeadMotion motion{};
            r.actor(motion,actor.asset,actor.posed,actorTextures,palette,255,nullptr,nullptr,
                eMeshCategory::World,nullptr,&position);
        }
        glPopMatrix();
    };
    const bool earlyCutscene=nativeCutscene&&gPortableShaderProfile==3;
    if(earlyCutscene) {
        r.pspActorAlphaReference=16;
        drawCutsceneActors();
    }
    const float seconds=float(env.gameMilliseconds)/1000.0f;
    bool highWaterSceneReady=false;
    std::array<float,16> waterProjection{},waterView{},waterInverseProjection{};
    std::transform(projection,projection+16,waterProjection.begin(),[](double component){return float(component);});
    std::transform(view,view+16,waterView.begin(),[](double component){return float(component);});
    const float waterViewScale=std::sqrt(waterView[0]*waterView[0]+waterView[1]*waterView[1]+waterView[2]*waterView[2]);
    std::array<float,3> underwaterExtraColour{};
    const bool hasUnderwaterExtraColour=r.sky.underwaterExtraColour(underwaterExtraColour);
    auto immersion=waterVisible?UnderwaterFrame(session.archive.nativeWorld().water,
        {eye.x,eye.y,eye.z},seconds,session.environment.vcsSwimmingBoundary.waterWind(sky.windStrength),aeroWater,
        session.runtime.visibleArea,{sky.ambient.r,sky.ambient.g,sky.ambient.b},waterProjection.data(),waterView.data(),r.sky.time(),
        hasUnderwaterExtraColour?&underwaterExtraColour:nullptr,
        session.archive.isPsp()&&session.archive.nativeWorld().waterGrid.valid?
            &session.archive.nativeWorld().pspWaterSurface:nullptr,
        eUnderwaterProfile::ViceCity) : CUnderwaterFrame{};
    immersion.highOptics=aeroWater;
    immersion.wind=sky.windStrength;
    immersion.sunDirection={sky.sunDirectionX,sky.sunDirectionY,sky.sunDirectionZ};
    immersion.moonDirection={sky.moonDirectionX,sky.moonDirectionY,sky.moonDirectionZ};
    const auto waterCelestial=VcsAeroCelestial(sky.sunDirectionZ,sky.moonDirectionZ,sky.moon.a,sky.rainIntensity);
    immersion.sunRadiance={sky.sunCore.r*waterCelestial.sun,sky.sunCore.g*waterCelestial.sun,sky.sunCore.b*waterCelestial.sun};
    immersion.moonRadiance={sky.moon.r*waterCelestial.moon,sky.moon.g*waterCelestial.moon,sky.moon.b*waterCelestial.moon};
    const auto drawWaterSurface=[&]() {
        if(!waterVisible)return;
        glUseProgram(0);
        const auto selectTexture=[](GLenum unit){glActiveTexture(unit);};
        const auto renderState=VcsBeginTransparentPass(true,selectTexture);
        GLint previousSceneColor=0,previousSceneDepth=0,previousSpectrum=0,previousReflection=0;
        const bool spectralWater=aeroWater;
        const bool planarWater=spectralWater&&r.waterReflectionState.ready;
        if(planarWater) {
            glActiveTexture(GL_TEXTURE5);glGetIntegerv(GL_TEXTURE_BINDING_2D,&previousReflection);
            glBindTexture(GL_TEXTURE_2D,r.waterReflectionState.texture);glActiveTexture(GL_TEXTURE0);
        }
        if(spectralWater) {
            const float waterWind = session.environment.vcsSwimmingBoundary.waterWind(sky.windStrength);
            r.waterSpectrum.update(seconds,waterWind);
            glActiveTexture(GL_TEXTURE4);glGetIntegerv(GL_TEXTURE_BINDING_2D,&previousSpectrum);
            if(!r.spectrumTexture) {
                glGenTextures(1,&r.spectrumTexture);glBindTexture(GL_TEXTURE_2D,r.spectrumTexture);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
                glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,CWaterSpectrum::Width,CWaterSpectrum::Width,
                    0,GL_RGBA,GL_UNSIGNED_BYTE,r.waterSpectrum.image().data());
            } else {
                glBindTexture(GL_TEXTURE_2D,r.spectrumTexture);
                glTexSubImage2D(GL_TEXTURE_2D,0,0,0,CWaterSpectrum::Width,CWaterSpectrum::Width,
                    GL_RGBA,GL_UNSIGNED_BYTE,r.waterSpectrum.image().data());
            }
            glActiveTexture(GL_TEXTURE0);
        }
        if(aeroWater) {
            glActiveTexture(GL_TEXTURE2);glGetIntegerv(GL_TEXTURE_BINDING_2D,&previousSceneColor);
            glBindTexture(GL_TEXTURE_2D,highWaterSceneReady?r.aeroSceneColor.colorTexture():0);
            glActiveTexture(GL_TEXTURE3);glGetIntegerv(GL_TEXTURE_BINDING_2D,&previousSceneDepth);
            glBindTexture(GL_TEXTURE_2D,highWaterSceneReady?r.aeroSsao.depthTexture():0);
            glActiveTexture(GL_TEXTURE0);
        }
        std::vector<CBoatWaterMask> boatMasks;
        if(showBoats && session.active() && !session.archive.isPsp()) {
            const size_t count=std::min(session.vehicles.size(),session.runtime.vehicles.size());
            for(size_t index=0;index<count;++index) {
                const auto& actor=session.vehicles[index];
                const auto& vehicle=session.runtime.vehicles[index];
                if(!actor.water||!vehicle.visible||!vehicle.clumpVisible||!vehicle.renderAlpha||
                    vehicle.model>=session.vehicleAssets.size())continue;
                if(vehicle.scriptHandle>=0) {
                    const auto found=session.environment.missionVehicles.find(vehicle.scriptHandle);
                    if(found!=session.environment.missionVehicles.end()&&found->second.deleted)continue;
                } else if(session.environment.carDensityMultiplier<=0&&vehicle.generator<0&&
                    vehicle.savedGarage<0&&int(index)!=session.runtime.occupiedVehicle)continue;
                const auto& asset=session.vehicleAssets[vehicle.model];
                const auto& definition=vehicle.nativeDefinition;
                auto frame=VehicleRenderFrame(definition,
                    {actor.position.x,actor.position.y,actor.position.z},actor.yaw,minimumZ(asset),
                    vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,
                    true,vehicle.craneCarried?&vehicle.craneFrame:nullptr,vehicle.bikeVisualLean);
                if(vehicle.craneCarried||(definition.vcsModelLayout&&definition.domain==eVehicleDomain::Water&&
                    (definition.nativeType==1||definition.nativeType==2)))
                    frame=VehicleMatrixProduct(frame,definition.previewRoot);
                const auto quads = VcsPs2BoatWaterQuads(int(definition.modelId));
                for(const auto& quad:quads)boatMasks.push_back({frame,quad});
            }
        }
        const bool boatStencil=VcsBeginBoatWaterStencil(boatMasks);
        if(aeroWater&&highWaterSceneReady)glDepthMask(GL_TRUE);
        if (aeroWater) {
            bool contact=false;
            if (session.active() && session.runtime.playerWater.active) {
                const auto& player=session.playerPosition;
                for (const auto& region:session.archive.nativeWorld().water) {
                    if (player.x>=region.west && player.x<=region.east &&
                        player.y>=region.south && player.y<=region.north &&
                        player.z>=region.height-2.2f && player.z<=region.height+1.6f) {
                        contact=true;
                        break;
                    }
                }
            }
            float delta=0.0f;
            if (r.lastWaterTime!=UINT32_MAX && env.gameMilliseconds>=r.lastWaterTime)
                delta=std::min(.1f,float(env.gameMilliseconds-r.lastWaterTime)*.001f);
            r.lastWaterTime=env.gameMilliseconds;
            float movement=0.0f;
            if (r.waterPositionInitialized && delta>.0001f)
                movement=std::hypot(session.playerPosition.x-r.lastWaterPosition.x,
                    session.playerPosition.y-r.lastWaterPosition.y)/delta;
            r.lastWaterPosition=session.playerPosition;
            r.waterPositionInitialized=true;
            r.waterReaction.follow(session.playerPosition.x,session.playerPosition.y);
            r.waterReaction.bulletImpacts(session.runtime.particles);
            if(spectralWater) {
                const size_t boatCount=std::min(session.vehicles.size(),session.runtime.vehicles.size());
                for(size_t boat=0;boat<boatCount;++boat) {
                    const auto& actor=session.vehicles[boat];const auto& vehicle=session.runtime.vehicles[boat];
                    if(showBoats&&actor.water&&vehicle.visible&&vehicle.clumpVisible&&vehicle.renderAlpha)
                        r.waterReaction.boatWake(actor.position.x,actor.position.y,actor.yaw,vehicle.speed,delta);
                }
            }
            r.waterReaction.advance(delta,session.playerPosition.x,session.playerPosition.y,
                contact, movement);
            if (!r.reactionTexture) {
                glGenTextures(1,&r.reactionTexture);
                glActiveTexture(GL_TEXTURE1);
                glBindTexture(GL_TEXTURE_2D,r.reactionTexture);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
                glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,CWaterReaction::Width,
                    CWaterReaction::Height,0,GL_RGBA,GL_UNSIGNED_BYTE,
                    r.waterReaction.image().data());
            } else {
                glActiveTexture(GL_TEXTURE1);
                glBindTexture(GL_TEXTURE_2D,r.reactionTexture);
                glTexSubImage2D(GL_TEXTURE_2D,0,0,0,CWaterReaction::Width,
                    CWaterReaction::Height,GL_RGBA,GL_UNSIGNED_BYTE,
                    r.waterReaction.image().data());
            }
            glActiveTexture(GL_TEXTURE0);
        }
        if (r.waterTexture) {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D,r.waterTexture);
        } else glDisable(GL_TEXTURE_2D);
        const bool underside=immersion.immersion>.535f;
        glNormal3f(0,0,underside?-1.0f:1.0f);
        if(underside) {
            const auto& tint=immersion.waterColor;
            glColor4f(tint[0]*.55f,tint[1]*.68f,tint[2]*.72f,.82f);
        } else {
            if(!aeroWater)
                glColor4f(sky.water.r,sky.water.g,sky.water.b,sky.water.a);
            else glColor4f(.12f,.34f,.43f,.78f);
        }
        if (aeroWater) {
            const GLuint program=r.aeroWaterProgram;
            glUseProgram(program);
            const auto uniform1f=[&](const char* name,float value) {
                const GLint location=glGetUniformLocation(program,name);
                if(location>=0) glUniform1f(location,value);
            };
            const auto uniform1i=[&](const char* name,int value) {
                const GLint location=glGetUniformLocation(program,name);
                if(location>=0) glUniform1i(location,value);
            };
            const auto uniform3=[&](const char* name,float x,float y,float z) {
                const GLint location=glGetUniformLocation(program,name);
                if(location>=0) glUniform3f(location,x,y,z);
            };
            uniform1i("waterTexture",0);
            uniform1i("reactionTexture",1);
            uniform1i("spectrumTexture",4);
            uniform1i("spectrumEnabled",spectralWater&&r.spectrumTexture?1:0);
            uniform1i("reflectionTexture",5);
            uniform1i("reflectionAvailable",planarWater?1:0);
            uniform1f("reflectionHeight",r.waterReflectionHeight);
            if(planarWater) {
                glUniformMatrix4fv(glGetUniformLocation(program,"reflectionMatrix"),1,GL_FALSE,r.waterReflectionMatrix.data());
                glUniformMatrix4fv(glGetUniformLocation(program,"worldToEye"),1,GL_FALSE,waterView.data());
            }
            uniform1i("textured",r.waterTexture?1:0);
            uniform1i("reactionEnabled",aeroWater&&r.reactionTexture?1:0);
            uniform1i("ultraHigh",aeroWater?1:0);
            uniform1i("sceneAvailable",highWaterSceneReady?1:0);
            uniform1i("sceneColor",2);
            uniform1i("sceneDepth",3);
            if(highWaterSceneReady) {
                const auto& viewport=r.aeroSceneColor.viewport();
                glUniform4f(glGetUniformLocation(program,"sceneViewport"),float(viewport[0]),float(viewport[1]),
                    float(viewport[2]),float(viewport[3]));
                glUniformMatrix4fv(glGetUniformLocation(program,"inverseProjection"),1,GL_FALSE,waterInverseProjection.data());
                glUniformMatrix4fv(glGetUniformLocation(program,"worldToEye"),1,GL_FALSE,waterView.data());
                uniform1f("worldPerEye",1.0f/waterViewScale);
            }
            uniform1i("localLightCount",gPortableEmissionPointCount);
            if(gPortableEmissionPointCount>0) {
                glUniform3fv(glGetUniformLocation(program,"localLightPosition[0]"),
                    gPortableEmissionPointCount,gPortableEmissionPointWorldPosition.data());
                glUniform3fv(glGetUniformLocation(program,"localLightColor[0]"),
                    gPortableEmissionPointCount,gPortableEmissionPointColor.data());
                glUniform1fv(glGetUniformLocation(program,"localLightRadius[0]"),
                    gPortableEmissionPointCount,gPortableEmissionPointRange.data());
            }
            uniform1f("time",seconds);
            uniform1f("wind", session.environment.vcsSwimmingBoundary.waterWind(sky.windStrength));
            uniform1f("rain",sky.rainIntensity);
            uniform1f("fogStart",sky.worldFogStart);
            uniform1f("fogEnd",sky.worldFarClip);
            const auto celestial=VcsAeroCelestial(sky.sunDirectionZ,sky.moonDirectionZ,sky.moon.a,sky.rainIntensity);
            uniform1f("sunVisibility",celestial.sun);
            uniform1f("moonVisibility",celestial.moon);
            uniform3("skyHorizon",sky.horizon.r,sky.horizon.g,sky.horizon.b);
            uniform3("skyZenith",sky.zenith.r,sky.zenith.g,sky.zenith.b);
            uniform3("skyLower",sky.lower.r,sky.lower.g,sky.lower.b);
            uniform3("sunDirection",sky.sunDirectionX,sky.sunDirectionY,sky.sunDirectionZ);
            uniform3("sunColor",sky.sunCore.r,sky.sunCore.g,sky.sunCore.b);
            uniform3("moonDirection",sky.moonDirectionX,sky.moonDirectionY,sky.moonDirectionZ);
            uniform3("moonColor",sky.moon.r,sky.moon.g,sky.moon.b);
            uniform3("fogColor",sky.fog.r,sky.fog.g,sky.fog.b);
            uniform3("cameraPosition",eye.x,eye.y,eye.z);
            uniform3("reactionOrigin",r.waterReaction.west(),r.waterReaction.south(),0.0f);
            const float invExtent=1.0f/CWaterReaction::WorldSize;
            uniform3("reactionInvExtent",invExtent,invExtent,0.0f);
            uniform3("reactionTexel",1.0f/CWaterReaction::Width,
                1.0f/CWaterReaction::Height,0.0f);
        }
        const float waterOffsetU = seconds * .015f;
        const float waterOffsetV = seconds * .01f;
        const auto& nativeWater=session.archive.nativeWorld().pspWaterSurface;
        const bool pspWater=session.archive.isPsp()&&session.archive.nativeWorld().waterGrid.valid&&
            nativeWater.active&&!aeroWater;
        const auto nativeWaterVertices=pspWater?nativeWater.vertices():std::array<float,256>{};
        const int occupied=session.runtime.occupiedVehicle;
        const bool waterVehicle=session.active()&&occupied>=0&&size_t(occupied)<session.runtime.vehicles.size()&&
            (session.runtime.vehicles[size_t(occupied)].nativeDefinition.nativeType==1||
             session.runtime.vehicles[size_t(occupied)].nativeDefinition.nativeType==2);
        for (const auto& region:session.archive.nativeWorld().water) {
            auto grid=VcsWaterGrid(region.west,region.east,region.south,region.north);
            if (!grid.columns||!grid.rows)continue;
            if (!std::isfinite(region.height)) continue;
            if (aeroWater && session.playerPosition.x >= region.west-48.0f &&
                session.playerPosition.x <= region.east+48.0f &&
                session.playerPosition.y >= region.south-48.0f &&
                session.playerPosition.y <= region.north+48.0f) {
                // # Refine only the native water region containing/near the player. Avoid full-map tessellation, particularly on mobile hardware.
                grid.columns=std::clamp(int(std::ceil((region.east-region.west)/3.0f)),grid.columns,192);
                grid.rows=std::clamp(int(std::ceil((region.north-region.south)/3.0f)),grid.rows,192);
            }
            const auto range=VisibleWaterGrid(grid,eye.x,eye.y,float(farClip)+40.0f);
            if(range.firstColumn>=range.lastColumn||range.firstRow>=range.lastRow)continue;
            const auto emitWaterVertex=[&](float x,float py,bool waves) {
                float ripple=aeroWater||pspWater?0.0f:
                    WaterVisualWave(x,py,seconds,0,false);
                if(waves&&CVcsPspWaterSurface::insideMap(x,py)) {
                    const auto point=CVcsPspWaterSurface::vertexAt(x,py);
                    ripple=nativeWaterVertices[point[1]*16+point[0]];
                }
                const float reaction=aeroWater?r.waterReaction.sample(x,py)*.11f:0.0f;
                glTexCoord2f(x/32.0f+waterOffsetU,py/32.0f+waterOffsetV);
                const auto spectral=spectralWater?r.waterSpectrum.sample(x,py):CSpectralWaterSample{};
                glVertex3f(x+spectral.displacementX,py+spectral.displacementY,
                    region.height+ripple+reaction+spectral.height);
            };
            const auto drawGrid=[&](const CWaterGrid& patch,const CWaterGridRange& visible,bool waves) {
                for(int row=visible.firstRow;row<visible.lastRow;++row) {
                    glBegin(GL_TRIANGLE_STRIP);
                    for(int column=visible.firstColumn;column<=visible.lastColumn;++column) {
                        const float x=patch.x(column);
                        emitWaterVertex(x,patch.y(row),waves);
                        emitWaterVertex(x,patch.y(row+1),waves);
                    }
                    glEnd();
                }
            };
            if(pspWater) {
                CPspWaterStrip strip;
                glBegin(GL_TRIANGLE_STRIP);
                ForEachPspWaterGrid(region.west,region.east,region.south,region.north,
                    eye.x,eye.y,float(farClip)+40.0f,waterVehicle,[&](const CWaterGrid& patch,bool waves) {
                        strip.append(patch,waves,emitWaterVertex,[] {
                            glEnd();
                            glBegin(GL_TRIANGLE_STRIP);
                        });
                });
                glEnd();
            } else drawGrid(grid,range,false);
        }
        if(!poolWater.empty()) {
            // # Keep the original waterline at the rim. Surface ripples and reflections still animate.
            const GLint decorative=glGetUniformLocation(r.aeroWaterProgram,"decorativeWater");
            glUniform1i(decorative,1);
            glBegin(GL_TRIANGLES);
            for(const auto& point:poolWater)glVertex3f(point.x,point.y,point.z);
            glEnd();
            glUniform1i(decorative,0);
        }
        if (aeroWater) glUseProgram(0);
        if (aeroWater) {
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D,0);
            glActiveTexture(GL_TEXTURE0);
        }
        if(aeroWater) {
            glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_2D,GLuint(previousSceneDepth));
            glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,GLuint(previousSceneColor));
            glActiveTexture(GL_TEXTURE0);
        }
        if(planarWater) {
            glActiveTexture(GL_TEXTURE5);glBindTexture(GL_TEXTURE_2D,GLuint(previousReflection));glActiveTexture(GL_TEXTURE0);
        }
        if(spectralWater) {
            glActiveTexture(GL_TEXTURE4);glBindTexture(GL_TEXTURE_2D,GLuint(previousSpectrum));
            glActiveTexture(GL_TEXTURE0);
        }
        VcsEndBoatWaterStencil(boatStencil);
        VcsEndTransparentPass(renderState,selectTexture);
    };
    bool aeroDepthReady=false;
    const auto drawWaterWithScene=[&]() {
        const float occlusionStrength = aeroWater && !ultraTemporal ? .38f : 0.f;
        constexpr int occlusionDirections = 8;
        const bool useSceneDepth = aeroWater;
#ifndef __ANDROID__
        const bool aeroDepthCaptured=useSceneDepth&&!immersion.immersion&&
            r.aeroSsao.draw(waterProjection.data(),SDL_GL_GetCurrentContext(),
                occlusionStrength,occlusionDirections,16777216u,aeroWater&&!ultraTemporal);
#else
        const bool aeroDepthCaptured=useSceneDepth&&!immersion.immersion&&
            (occlusionStrength>0?r.aeroSsao.drawOcclusion(waterProjection.data(),SDL_GL_GetCurrentContext(),
                occlusionStrength,occlusionDirections,16777216u):
                r.aeroSsao.capture(SDL_GL_GetCurrentContext(),16777216u));
#endif
        aeroDepthReady=aero&&aeroDepthCaptured;
        highWaterSceneReady=aeroWater&&waterVisible&&aeroDepthCaptured&&
            std::isfinite(waterViewScale)&&waterViewScale>.0001f&&
            inverseMatrix(waterProjection.data(),waterInverseProjection.data())&&
            r.aeroSceneColor.capture(SDL_GL_GetCurrentContext());
        // # From above, grade opaque submerged world geometry before blending the transparent surface. Otherwise the composite tints the water twice.
        if(session.active()&&immersion.immersion<=.535f&&!highWaterSceneReady)
            r.underwater.draw(immersion,SDL_GL_GetCurrentContext(),&SDL_GL_GetProcAddress);
        drawWaterSurface();
    };
    if(!aeroWater)drawWaterWithScene();
    if(DrawFlags.paths || DrawFlags.trafficPaths ||
       DrawFlags.collision || DrawFlags.boundingSpheres ||
       DrawFlags.roadDetectionPaths) {
        const auto& world=session.archive.nativeWorld();
        glUseProgram(0);
        glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT|GL_DEPTH_BUFFER_BIT|GL_LINE_BIT);
        glDisable(GL_TEXTURE_2D);glDisable(GL_LIGHTING);glEnable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);
        if(DrawFlags.paths || DrawFlags.trafficPaths) {
            glColor4f(.2f,.8f,1.0f,1.0f);glBegin(GL_LINES);
            for(const auto& node:world.paths.nodes) {
                if(!DrawFlags.paths && !node.vehicle)continue;
                if(std::hypot(node.position.x-eye.x,node.position.y-eye.y)>250.0f)continue;
                for(const auto& link:node.links) {
                    if(link.target>=world.paths.nodes.size())continue;
                    const auto& target=world.paths.nodes[link.target].position;
                    glVertex3f(node.position.x,node.position.y,node.position.z+.15f);
                    glVertex3f(target.x,target.y,target.z+.15f);
                }
            }
            glEnd();
        }
        if(DrawFlags.collision || DrawFlags.boundingSpheres) {
            glColor4f(1.0f,.75f,.2f,1.0f);
            for(const auto& instance:world.instances) {
                if(std::hypot(instance.matrix[12]-eye.x,instance.matrix[13]-eye.y)>150.0f)continue;
                const auto found=world.collisionModels.find(instance.modelId);
                if(found==world.collisionModels.end()||!world.collisionModelEnabled(found->second))continue;
                const auto& model=found->second;
                glPushMatrix();glMultMatrixf(instance.matrix.data());glBegin(GL_LINES);
                if(DrawFlags.collision)for(const auto& triangle:model.triangles) {
                    if(triangle.vertices[0]>=model.vertices.size()||triangle.vertices[1]>=model.vertices.size()||triangle.vertices[2]>=model.vertices.size())continue;
                    for(size_t edge=0;edge<3;++edge) {
                        const auto& a=model.vertices[triangle.vertices[edge]];
                        const auto& b=model.vertices[triangle.vertices[(edge+1)%3]];
                        glVertex3f(a.x,a.y,a.z);glVertex3f(b.x,b.y,b.z);
                    }
                }
                if(DrawFlags.collision)for(const auto& box:model.boxes) {
                    for(int axis=0;axis<3;++axis)for(int side=0;side<4;++side) {
                        float a[3]={box.minimum.x,box.minimum.y,box.minimum.z};
                        const float maximum[3]={box.maximum.x,box.maximum.y,box.maximum.z};
                        a[(axis+1)%3]=(side&1)?maximum[(axis+1)%3]:a[(axis+1)%3];
                        a[(axis+2)%3]=(side&2)?maximum[(axis+2)%3]:a[(axis+2)%3];
                        float b[3]={a[0],a[1],a[2]};b[axis]=maximum[axis];
                        glVertex3fv(a);glVertex3fv(b);
                    }
                }
                if(DrawFlags.collision)for(const auto& sphere:model.spheres)for(int axis=0;axis<3;++axis)
                    for(int segment=0;segment<24;++segment)for(int end=0;end<2;++end) {
                        float p[3]={sphere.center.x,sphere.center.y,sphere.center.z};
                        const float angle=float(segment+end)*6.28318530718f/24.0f;
                        p[(axis+1)%3]+=std::cos(angle)*sphere.radius;
                        p[(axis+2)%3]+=std::sin(angle)*sphere.radius;
                        glVertex3fv(p);
                    }
                if(DrawFlags.boundingSpheres &&
                   std::isfinite(model.boundingRadius) && model.boundingRadius>0.0f &&
                   std::isfinite(model.boundingCenter.x) && std::isfinite(model.boundingCenter.y) &&
                   std::isfinite(model.boundingCenter.z)) {
                    glColor4f(1.0f,.35f,1.0f,1.0f);
                    for(int axis=0;axis<3;++axis)for(int segment=0;segment<24;++segment)
                        for(int end=0;end<2;++end) {
                            float point[3]={model.boundingCenter.x,model.boundingCenter.y,model.boundingCenter.z};
                            const float angle=float(segment+end)*6.28318530718f/24.0f;
                            point[(axis+1)%3]+=std::cos(angle)*model.boundingRadius;
                            point[(axis+2)%3]+=std::sin(angle)*model.boundingRadius;
                            glVertex3fv(point);
                        }
                    glColor4f(1.0f,.75f,.2f,1.0f);
                }
                glEnd();glPopMatrix();
            }
        }
        if(DrawFlags.roadDetectionPaths) {
            glBegin(GL_LINES);
            for(const auto& probe:roadProbes.probes) {
                const bool hit=probe.fraction<1.0f;
                if(hit)glColor4f(.25f,1.0f,.25f,1.0f);
                else glColor4f(1.0f,.25f,.2f,1.0f);
                glVertex3f(probe.start.x,probe.start.y,probe.start.z);
                const float fraction=hit?probe.fraction:1.0f;
                glVertex3f(probe.start.x+(probe.end.x-probe.start.x)*fraction,
                    probe.start.y+(probe.end.y-probe.start.y)*fraction,
                    probe.start.z+(probe.end.z-probe.start.z)*fraction);
            }
            glEnd();
        }
        roadProbes.clear();
        glPopAttrib();
    }
    r.capturePspEnvironment({target.x-eye.x,target.y-eye.y,target.z-eye.z});
    performanceFrame.next(CRenderPerformance::Actors);
    r.pspEnvironmentStrength=1.0f;
    r.pspActorAlphaReference=8;
    if (nativeCutscene) {
        if(!earlyCutscene)drawCutsceneActors();
    } else {
        session.vehicleDriverBlends.resize(session.vehicles.size());
        for(size_t index=0;showVehicles&&index<session.vehicles.size();++index) {
            if(!r.vehicle(session,index,actorTextures,palette))continue;
            if(!showVehicleBodies)continue;
            if(index>=session.runtime.vehicles.size())continue;
            const auto& vehicle=session.runtime.vehicles[index];
            const auto& traffic=session.vehicles[index];
            if(!traffic.water&&vehicle.health>0&&!vehicle.charred&&vehicle.visible&&
                vehicle.clumpVisible&&vehicle.renderAlpha) {
                const auto& definition=vehicle.nativeDefinition;
                const auto meshFrame=VehicleRenderFrame(definition,
                    {traffic.position.x,traffic.position.y,traffic.position.z},traffic.yaw,
                    definition.previewMinimumZ,vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,
                    vehicle.bodyPitch+vehicle.roadPitch,false,vehicle.craneCarried?&vehicle.craneFrame:nullptr,
                    vehicle.bikeVisualLean);
                const auto nativeFrame=VehicleMatrixProduct(meshFrame,definition.previewRoot);
                const auto lights=VcsVehicleLights(definition,nativeFrame,
                    VehicleLampState(session.runtime,vehicle,index,float(env.gameMilliseconds)*.001f),
                    {eye.x,eye.y,eye.z});
                glUseProgram(0);
                VcsDrawTaillightTrails(r.taillightTrails,session.runtime,index,vehicle,traffic,lights);
                VcsDrawVehicleLights(lights,session.archive.nativeWorld(),{eye.x,eye.y,eye.z},
                    [&](const char* name) {
                        const auto found=r.particleTextures.find(name);
                        return found==r.particleTextures.end()?GLuint(0):found->second;
                    },sky.spriteSize,r.sky.previousNativeWeather()==3u?1.0f:0.0f,
                    aero,
                    aero,false,false,r.sky.improvedCoronaMask());
            }
            if (!showPeds) continue;
            const auto scripted=env.missionVehicles.find(vehicle.scriptHandle);
            const bool seatedDriver=
                vehicle.hasDriver&&!vehicle.missionDriver&&vehicle.health>0&&
                !(int(index)==session.runtime.occupiedVehicle&&session.runtime.playerVehicleSeat<0)&&
                !(scripted!=env.missionVehicles.end()&&scripted->second.driver>=0);
            if(!seatedDriver&&vehicle.displacedDriverTime<=0)continue;
            const size_t driver=VehicleDriverModel(session.runtime,vehicle,uint32_t(index));
            if(driver>=session.pedestrianAssets.size())continue;
            const auto& asset=session.pedestrianAssets[driver];
            auto& blend=session.vehicleDriverBlends[index];
            if(vehicle.displacedDriverTime>0) {
                std::vector<CModelPoint> posed;std::string error;
                if(!session.pedestrianAnimation.sampleTree(asset.model,ePedMotion::Idle,
                    session.animationSeconds(),blend,posed,error))continue;
                glPushMatrix();pedestrianTransform(asset,vehicle.displacedDriverPosition,traffic.yaw);
                CScriptWorld::Character driverCharacter;
                driverCharacter.model=int32_t(asset.pedStats.modelId);
                std::array<uint32_t,6> clothing{};
                const bool hasClothing=characterClothing(session,driverCharacter,clothing);
                r.actor({},asset,posed,actorTextures,palette,vehicle.renderAlpha,nullptr,hasClothing?&clothing:nullptr);
                glPopMatrix();
            }
            if(!seatedDriver)continue;
            auto options=session.pedestrianAnimation.vehicleAnimationOptions(vehicle.nativeDefinition,&vehicle.vcsJetSkiPose.sample,&session.runtime.vehiclePhysicsError);
            options.seatRelative=true;options.boat=traffic.water;
            options.elapsedSeconds=session.animationSeconds();options.transition=&blend.poseTransition;
            SetDriverPose(options, vehicle);
            std::vector<CModelPoint> posed;std::string error;
            const auto matrix=VehicleOccupantFrame(vehicle.nativeDefinition,
                {traffic.position.x,traffic.position.y,traffic.position.z},traffic.yaw,
                vehicle.nativeDefinition.previewMinimumZ,vehicle.suspension,vehicle.bodyRoll-vehicle.roadRoll,
                vehicle.bodyPitch+vehicle.roadPitch,0,traffic.water,nullptr,VcsJetSkiNativeAngularZ(vehicle),
                vehicle.bikeVisualLean);
            std::array<float,3> anchor{};
            const auto carjack=VehicleCarjackSample(session.runtime,index,traffic);
            const bool sampled=carjack.active?SampleVehicleCarjackVictim(session.pedestrianAnimation,
                asset.model,vehicle.nativeDefinition,carjack,matrix,session.animationSeconds(),posed,anchor,error,
                &blend.boneFrames,&blend.poseTransition):
                vehicle.policeRoutine.driverExit.active?SamplePoliceCrewExit(session.pedestrianAnimation,
                    asset.model,vehicle.policeRoutine.driverExit,0,matrix,options,posed,error,&blend.boneFrames):
                session.pedestrianAnimation.sampleVehicleAction(asset.model,"sit",0,options,posed,error);
            if(!sampled)continue;
            glPushMatrix();glMultMatrixf(matrix.data());
            glTranslatef(anchor[0],anchor[1],anchor[2]);
            glRotatef(90-PedModelForwardAngle(asset.model),0,0,1);
            CScriptWorld::Character driverCharacter;
            driverCharacter.model=int32_t(asset.pedStats.modelId);
            std::array<uint32_t,6> clothing{};
            const bool hasClothing=characterClothing(session,driverCharacter,clothing);
            r.actor({std::fabs(vehicle.speed)*0.18f,uint32_t(index)},asset,posed,actorTextures,palette,
                vehicle.renderAlpha,nullptr,hasClothing?&clothing:nullptr);
            glPopMatrix();
        }
        const bool playerNativeAttached=env.activeVcsCharacterAttachment(0)&&
            session.runtime.occupiedVehicle<0&&session.runtime.vehicleAction==eVehicleAction::None;
        std::array<float,16> playerNativeRoot{};
        const bool playerNativeFrameReady=!playerNativeAttached||
            VcsCharacterEntityFrame(env,0,playerNativeRoot);
        if(!playerNativeFrameReady)statusMessage="The attached player position is unavailable.";
        const bool showPlayerTransition=session.runtime.vehicleAction!=eVehicleAction::None||
            (session.runtime.occupiedVehicle>=0&&session.runtime.playerVehicleSeat<0&&
                VehicleCarjackSample(session.runtime,size_t(session.runtime.occupiedVehicle)).active);
        const bool hiddenByCamera=session.camera.vehicleCameraActive&&
            session.camera.vehicleMode==0&&!env.camera.active;
        const bool showAimBody=!session.runtime.manualAimActive||
            (session.runtime.manualAimMode==11&&session.runtime.occupiedVehicle>=0);
        if (showPeds && !(hideFading && env.playerRenderAlpha < 255) &&
            session.active()&&session.playerLoaded&&env.playerVisible&&!scriptedPlayer&&playerNativeFrameReady&&
            (showPlayerTransition||(!hiddenByCamera&&showAimBody))) {
            glPushMatrix();
            const int occupied=session.runtime.occupiedVehicle;
            std::vector<CModelPoint> seated;
            const std::vector<CModelPoint>* points=&session.playerPoints;
            bool transitionPose=false;
            size_t seatedWeapon=SIZE_MAX;
            std::array<float,16> seatedWeaponFrame{};
            const int transitioning=session.runtime.transitionVehicle;
            if (session.runtime.health>0&&session.runtime.vehicleAction!=eVehicleAction::None&&transitioning>=0&&
                size_t(transitioning)<session.vehicles.size()&&size_t(transitioning)<session.runtime.vehicles.size()&&
                session.runtime.vehicleTransitionPrepared&&session.runtime.vehiclePhase.phase!=eVehiclePhase::Approach) {
                const auto& vehicle=session.runtime.vehicles[size_t(transitioning)];
                const auto& traffic=session.vehicles[size_t(transitioning)];
                if (vehicle.nativeDefinition.retailTransitions) {
                    auto options=session.playerAnimation.vehicleAnimationOptions(vehicle.nativeDefinition,&vehicle.vcsJetSkiPose.sample,&session.runtime.vehiclePhysicsError);
                    options.rootMotion=true;options.seatRelative=true;options.boat=traffic.water;
                    options.elapsedSeconds=session.animationSeconds();
                    options.transition=&session.playerBlend.poseTransition;
                    options.rightHandSide=session.runtime.vehicleExitRight;
                    options.rearExit=session.runtime.vehicleExitRear;
                    options.variant=session.runtime.vehicleEntryVariant;
                    options.strongWaterContact=session.runtime.vehicleJetSkiWaterContact;
                    options.highAlign=session.runtime.vehicleJetSkiHighAlign;
                    options.rearDoor=session.runtime.playerVehicleSeat>=1;
                    options.passenger=session.runtime.playerVehicleSeat>=0;
                    const unsigned selectedDoor=VehicleSeatDoor(
                        unsigned(session.runtime.playerVehicleSeat+1),options.rightHandSide);
                    options.doorMissing=selectedDoor+2<vehicle.doorDamage.size()&&vehicle.doorDamage[selectedDoor+2]==3;
                    CVehicleRootMotion root;std::string error;
                    const auto phase=session.runtime.vehiclePhase.phase;
                    const bool helicopterBailout=VcsHelicopterBailout(vehicle.nativeDefinition,options.variant);
                    if (session.playerAnimation.sampleVehicleAction(session.player.model,VehiclePhaseAction(phase),
                        session.runtime.vehiclePhase.fraction,options,seated,error,&root,&session.playerBlend.boneFrames)) {
                        const bool pickupUpright=(options.variant==eVehicleEntryVariant::BikePickup||
                            options.variant==eVehicleEntryVariant::BikePullup)&&
                            (phase==eVehiclePhase::Align||phase==eVehiclePhase::Open||
                                phase==eVehiclePhase::PullOut);
                        auto frame=VehicleOccupantFrame(vehicle.nativeDefinition,
                            {traffic.position.x,traffic.position.y,traffic.position.z},traffic.yaw,
                            vehicle.nativeDefinition.previewMinimumZ,vehicle.suspension,
                            pickupUpright?0:vehicle.bodyRoll-vehicle.roadRoll,
                            pickupUpright?0:vehicle.bodyPitch+vehicle.roadPitch,
                            unsigned(session.runtime.playerVehicleSeat+1),traffic.water,
                            vehicle.craneCarried?&vehicle.craneFrame:nullptr,VcsJetSkiNativeAngularZ(vehicle),
                            pickupUpright?0:vehicle.bikeVisualLean);
                        OrientVehicleEntryFrame(vehicle.nativeDefinition,options.variant,phase,session.runtime.vehiclePhase.fraction,frame);
                        if(helicopterBailout&&!VcsHelicopterBailoutFrame(vehicle.nativeDefinition,
                            {traffic.position.x,traffic.position.y,traffic.position.z},traffic.yaw,vehicle.suspension,
                            vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,frame)) {
                            session.runtime.vehiclePhysicsError="Could not position the player while jumping from the VCS helicopter.";
                            glPopMatrix();return;
                        }
                        const auto bounds=MeshBounds(session.player.model.previewPoints());
                        float hipHeight=float(bounds.maximum[2]-bounds.minimum[2])*.56f;
                        for(const auto& bone:session.player.model.armatureBones())
                            if(bone.boneId==1&&bone.hasPreviewPosition) {hipHeight=bone.previewPosition.z-float(bounds.minimum[2]);break;}
                        const auto& door=session.runtime.vehicleActionDoor;
                        const auto doorLocal=VehicleInversePoint(frame,{door.x,door.y,door.z+(root.endGroundClearance>=0?root.endGroundClearance:hipHeight)});
                        auto anchor=VehicleEntryPoseAnchor(vehicle.nativeDefinition,
                            session.runtime.vehicleEntryVariant,phase,session.runtime.vehiclePhase.fraction,
                            options.doorMissing,root.start,root.current,root.end,doorLocal,
                            90.0f-PedModelForwardAngle(session.player.model));
                        if(helicopterBailout)anchor={};
                        if(!ApplyScriptedPedLook(env,session.vcs(),0,session.player.model,
                            PedLookSeatFrame(session.player.model,frame,anchor),
                            {frame[12],frame[13],frame[14]},session.playerBlend,seated,error))seated.clear();
                        glMultMatrixf(frame.data());glTranslatef(anchor[0],anchor[1],anchor[2]);
                        glRotatef(90-PedModelForwardAngle(session.player.model),0,0,1);
                        points=&seated;transitionPose=true;
                    } else if(helicopterBailout) {
                        session.runtime.vehiclePhysicsError="Could not animate the player jumping from the VCS helicopter: "+error;
                        glPopMatrix();return;
                    }
                }
            }
            if (!transitionPose&&occupied>=0&&size_t(occupied)<session.vehicles.size()&&size_t(occupied)<session.runtime.vehicles.size()) {
                const auto& vehicle=session.runtime.vehicles[size_t(occupied)];const auto& traffic=session.vehicles[size_t(occupied)];
                if (vehicle.model<session.vehicleAssets.size()) {
                    const auto& asset=session.vehicleAssets[vehicle.model];
                    const auto matrix=VehicleOccupantFrame(vehicle.nativeDefinition,
                        {traffic.position.x,traffic.position.y,traffic.position.z},traffic.yaw,minimumZ(asset),vehicle.suspension,
                        vehicle.bodyRoll-vehicle.roadRoll,vehicle.bodyPitch+vehicle.roadPitch,
                        unsigned(session.runtime.playerVehicleSeat+1),traffic.water,vehicle.craneCarried?&vehicle.craneFrame:nullptr,
                        VcsJetSkiNativeAngularZ(vehicle),vehicle.bikeVisualLean);
                    std::string error;auto options=session.playerAnimation.vehicleAnimationOptions(vehicle.nativeDefinition,&vehicle.vcsJetSkiPose.sample,&session.runtime.vehiclePhysicsError);
                    options.seatRelative=true;options.boat=traffic.water;
                    options.elapsedSeconds=session.animationSeconds();
                    options.transition=&session.playerBlend.poseTransition;
                    options.passenger=session.runtime.playerVehicleSeat>=0;
                    options.driveBySide=session.runtime.driveBySide;
                    options.rightHandSide=options.passenger&&session.runtime.playerVehicleSeat%2==0;
                    SetDriverPose(options, vehicle);
                    std::array<float,16> driveByFrame{};
                    std::array<float,3> anchor{};
                    const auto carjack=session.runtime.playerVehicleSeat<0?
                        VehicleCarjackSample(session.runtime,size_t(occupied),traffic):CVehicleCarjackSample{};
                    const bool driveBy=session.runtime.health>0&&
                        session.runtime.equippedWeapon<session.runtime.weapons.size()&&
                        PlayerSeatedDriveByVehicle(env,session.runtime.weapons[session.runtime.equippedWeapon].nativeId,&driveByFrame);
                    if(carjack.active) {
                        if(SampleVehicleCarjackVictim(session.playerAnimation,session.player.model,
                            vehicle.nativeDefinition,carjack,matrix,session.animationSeconds(),seated,anchor,error,
                            &session.playerBlend.boneFrames,&session.playerBlend.poseTransition))points=&seated;
                    } else if(driveBy) {
                        if(session.playerAnimation.sampleSeatedDriveBy(session.player.model,env.occupiedMissionVehicle,
                            session.runtime.playerVehicleSeat,SeatedDriveByLocalTarget(env,driveByFrame,session.runtime.manualAimActive),
                            session.animationSeconds(),session.playerBlend,seated,error)) {
                            points=&seated;seatedWeapon=session.runtime.equippedWeapon;seatedWeaponFrame=matrix;
                        }
                    } else if(session.playerAnimation.sampleVehicleAction(session.player.model,"sit",0,options,
                        seated,error,nullptr,&session.playerBlend.boneFrames)&&
                        (ApplyScriptedPedLook(env,session.vcs(),0,session.player.model,
                            PedLookSeatFrame(session.player.model,matrix),
                            {matrix[12],matrix[13],matrix[14]},session.playerBlend,seated,error,true,true))) {
                        points=&seated;
                        if (options.driveBySide) {
                            seatedWeapon=session.runtime.lastDriveByWeapon;
                            seatedWeaponFrame=matrix;
                        }
                    }
                    glMultMatrixf(matrix.data());glTranslatef(anchor[0],anchor[1],anchor[2]);
                    glRotatef(90-PedModelForwardAngle(session.player.model),0,0,1);
                }
            } else if(!transitionPose&&playerNativeAttached) {
                glMultMatrixf(playerNativeRoot.data());
                glRotatef(90-PedModelForwardAngle(session.player.model),0,0,1);
            } else if(!transitionPose) pedestrianTransform(session.player,session.playerPosition,session.playerHeading);
            auto& playerSeverance = session.runtime.playerDismemberment;
            const auto playerLimbRoot = VcsDismemberment::groundFrame(session.player.model,
                session.playerPosition, session.playerHeading);
            std::vector<CModelPoint> playerPhysicalPose;
            if (occupied < 0 && !transitionPose && !playerNativeAttached &&
                (session.runtime.playerRagdoll.requested || session.runtime.playerRagdoll.active)) {
                if (!session.runtime.playerRagdoll.active) playerPhysicalPose = *points;
                std::string physicalError;
                if (VcsRagdoll::apply(session.runtime.playerRagdoll, session.player.model,
                    playerLimbRoot, session.playerPosition, playerSeverance.removedMask,
                    playerPhysicalPose, session.playerBlend.boneFrames, physicalError)) points = &playerPhysicalPose;
            }
            VcsDismemberment::Mesh playerBody;
            const bool playerHasCut = VcsDismemberment::prepareBody(session.runtime,
                playerSeverance, session.player, *points, playerLimbRoot, playerBody);
            const float headSpeed = occupied >= 0 && size_t(occupied) < session.runtime.vehicles.size() ?
                std::fabs(session.runtime.vehicles[size_t(occupied)].speed)*0.18f : session.runtime.movementSpeed;
            r.actor({session.runtime.health > 0 ? headSpeed : -1.0f,0,true},session.player,*points,actorTextures,palette,env.playerRenderAlpha,nullptr,nullptr,
                eMeshCategory::World,nullptr,nullptr,false,false,nullptr,
                eTrafficPaint::Original,0,0,
                playerHasCut ? &playerBody : nullptr);
            const bool handVisible=!transitionPose&&occupied<0&&session.runtime.health>0&&
                !session.runtime.manualAimActive;
            glPopMatrix();
            if(seatedWeapon!=SIZE_MAX)
                r.heldWeapon(session,session.player,session.playerBlend,session.playerPosition,
                    session.playerHeading,seatedWeapon,actorTextures,palette,
                    env.playerRenderAlpha,&seatedWeaponFrame,eMuzzleOwner::Player);
            if (handVisible)
                r.heldWeapon(session, session.player, session.playerBlend, session.playerPosition,
                    session.playerHeading, session.runtime.equippedWeapon, actorTextures,
                    palette, env.playerRenderAlpha,playerNativeAttached?&playerNativeRoot:nullptr,
                    eMuzzleOwner::Player);
        }
        session.pedestrianBlends.resize(session.pedestrians.size());
        for(size_t index=0;showPeds&&index<session.pedestrians.size()&&index<session.runtime.pedestrians.size();++index) {
            const auto& actor=session.pedestrians[index];
            auto& ped=session.runtime.pedestrians[index];
            if((hideFading && ped.renderAlpha < 255) || CheatHideAmbientPed(session.runtime,ped))continue;
            if(ped.scriptHandle>=0||ped.model>=session.pedestrianAssets.size()||
                ped.renderAlpha==0)continue;
            if(env.sphereOnScreen&&!env.sphereOnScreen({actor.position.x,actor.position.y,actor.position.z+1},
                ped.ragdoll.active ? 7.0f : 3.0f))continue;
            const auto& asset=session.pedestrianAssets[ped.model];
            auto& blend=session.pedestrianBlends[index];
            std::vector<CModelPoint> posed;std::string error;
            const bool held=PlayerReactionHoldsTarget(session.runtime.playerReaction,
                eReactionTargetKind::Ambient,int32_t(index),ped.stats.modelId);
            const bool physicsMesh = !ped.serviceVehicleIdentity && VcsRagdoll::suppliesGeometry(ped.ragdoll);
            if(!session.samplePedestrian(index,posed,error,!physicsMesh)&&!(physicsMesh&&ped.health<=0))continue;
            if(ped.serviceVehicleIdentity) {
                VehicleMatrix seat;
                if(!VcsServicePassengerFrame(session.runtime,session.vehicles,ped,seat))continue;
                glPushMatrix();glMultMatrixf(seat.data());
                glRotatef(90-PedModelForwardAngle(asset.model),0,0,1);
                CScriptWorld::Character seatedCharacter;
                seatedCharacter.model=int32_t(asset.pedStats.modelId);
                std::array<uint32_t,6> clothing{};
                const bool hasClothing=characterClothing(session,seatedCharacter,clothing);
                if (!ped.bloodBurst) r.actor({ped.health > 0 ? std::max(0.0f,blend.measuredSpeed) : -1.0f,uint32_t(index)},
                asset,posed,actorTextures,palette,ped.renderAlpha,nullptr,hasClothing?&clothing:nullptr,
                    eMeshCategory::World,nullptr,nullptr,false,false,nullptr);
                glPopMatrix();
                continue;
            }
            glPushMatrix();pedestrianTransform(asset,actor.position,actor.yaw);
            CScriptWorld::Character clothingCharacter;
            clothingCharacter.model=int32_t(asset.pedStats.modelId);
            std::array<uint32_t,6> clothing{};
            const bool hasClothing=characterClothing(session,clothingCharacter,clothing);
            const auto limbRoot = VcsDismemberment::groundFrame(asset.model, actor.position, actor.yaw);
            if (!VcsRagdoll::applyPedestrianPose(ped.ragdoll, session.pedestrianAnimation,
                asset.model, limbRoot, actor.position, ped.dismemberment.removedMask,
                posed, blend.boneFrames, error) && physicsMesh)
                session.samplePedestrian(index, posed, error);
            VcsDismemberment::Mesh body;
            const bool hasCut = VcsDismemberment::prepareBody(session.runtime, ped.dismemberment,
                asset, posed, limbRoot, body, hasClothing ? &clothing : nullptr);
            if (!ped.bloodBurst)
                r.actor({ped.health > 0 ? std::max(0.0f,blend.measuredSpeed) : -1.0f,uint32_t(index)},
                    asset,posed,actorTextures,palette,ped.renderAlpha,nullptr,hasClothing?&clothing:nullptr,
                    eMeshCategory::World,nullptr,nullptr,false,false,nullptr,
                    eTrafficPaint::Original,0,0,hasCut ? &body : nullptr);
            glPopMatrix();
            if(ped.health>0&&!ped.water.active&&!held&&!ped.bloodBurst&&
                !ped.ragdoll.active&&!ped.ragdoll.requested)
                r.heldWeapon(session,asset,blend,actor.position,actor.yaw,ped.weapon,
                    actorTextures,palette,ped.renderAlpha,nullptr,eMuzzleOwner::AmbientPed,int32_t(index));
        }
        if (showPeds) for (const auto& item:env.missionCharacters) {
            const auto& character=item.second;
            const auto physicalState = session.runtime.missionCombat.find(item.first);
            if (!character.visible||character.removeFromWorld||(hideFading && character.renderAlpha < 255)) continue;
            if(character.vehicle<0&&!character.attached&&env.sphereOnScreen&&
                !env.sphereOnScreen({character.x,character.y,character.z+1},
                    physicalState != session.runtime.missionCombat.end() && physicalState->second.ragdoll.active ? 7.0f : 3.0f))continue;
            const auto found=session.missionAssets.find(character.model);
            if (found==session.missionAssets.end()) continue;
            const auto& asset=found->second;
            std::vector<CModelPoint> posed;std::string ignored;
            bool seated=false;
            const bool nativeAttached = character.attached;
            std::array<float,16> nativeRoot{};
            const bool frameReady = !nativeAttached || VcsCharacterEntityFrame(env, item.first, nativeRoot);
            if(nativeAttached&&(!frameReady||!session.sampleMissionCharacter(item.first,posed,ignored))) {
                statusMessage="Attached character "+std::to_string(item.first)+
                    " could not be positioned or animated: "+ignored;
                continue;
            }
            glPushMatrix();
            if(nativeAttached) {
                glMultMatrixf(nativeRoot.data());
                glRotatef(90-PedModelForwardAngle(asset.model),0,0,1);
            }
            const auto task=env.characterVehicleTasks.find(item.first);
            const bool transitioning=task!=env.characterVehicleTasks.end()&&task->second.animating&&
                ScriptVehiclePhase(task->second,env.gameMilliseconds).phase!=eVehiclePhase::Approach;
            const int32_t vehicleHandle=transitioning?task->second.vehicle:character.vehicle;
            const auto missionVehicle=env.missionVehicles.find(vehicleHandle);
            if (!nativeAttached&&missionVehicle!=env.missionVehicles.end()) {
                const int slot=missionVehicle->second.spawnedSlot;
                if(slot>=0&&size_t(slot)<session.vehicles.size()&&size_t(slot)<session.runtime.vehicles.size()) {
                    const auto& state=session.runtime.vehicles[size_t(slot)];
                    const auto& traffic=session.vehicles[size_t(slot)];
                    const int seat=transitioning?task->second.seat:character.passengerSeat;
                    auto frame=VehicleOccupantFrame(state.nativeDefinition,
                        {traffic.position.x,traffic.position.y,traffic.position.z},traffic.yaw,
                        state.nativeDefinition.previewMinimumZ,state.suspension,state.bodyRoll-state.roadRoll,
                        state.bodyPitch+state.roadPitch,unsigned(seat+1),traffic.water,state.craneCarried?&state.craneFrame:nullptr,
                        VcsJetSkiNativeAngularZ(state),state.bikeVisualLean);
                    std::array<float,3> anchor{};
                    if(transitioning)
                        seated=SampleScriptVehicleAnimation(session.pedestrianAnimation,asset.model,task->second,
                            env.gameMilliseconds,frame,posed,anchor,ignored,&session.missionBlends[item.first].boneFrames,
                            &session.missionBlends[item.first].poseTransition,&state.nativeDefinition);
                    else if(character.vehicle>=0) {
                        const auto carjack=character.passengerSeat<0||character.passengerSideCarjack?
                            VehicleCarjackSample(session.runtime,size_t(slot),traffic):CVehicleCarjackSample{};
                        auto options=session.pedestrianAnimation.vehicleAnimationOptions(state.nativeDefinition,&state.vcsJetSkiPose.sample,&session.runtime.vehiclePhysicsError);
                        options.seatRelative=true;options.passenger=seat>=0;options.rightHandSide=seat>=0&&seat%2==0;
                        options.elapsedSeconds=session.animationSeconds();
                        options.transition=&session.missionBlends[item.first].poseTransition;
                        options.boat=traffic.water;SetDriverPose(options, state);
                        seated=carjack.active?SampleVehicleCarjackVictim(session.pedestrianAnimation,
                            asset.model,state.nativeDefinition,carjack,frame,session.animationSeconds(),posed,anchor,ignored,
                            &session.missionBlends[item.first].boneFrames,&session.missionBlends[item.first].poseTransition):
                            session.pedestrianAnimation.sampleVehicleAction(asset.model,"sit",0,options,
                                posed,ignored,nullptr,&session.missionBlends[item.first].boneFrames);
                    }
                    if(seated)seated=ApplyScriptedPedLook(env,session.vcs(),item.first,asset.model,
                        PedLookSeatFrame(asset.model,frame,anchor),{frame[12],frame[13],frame[14]},
                        session.missionBlends[item.first],posed,ignored,true,
                        !transitioning);
                    if(seated) {
                        glMultMatrixf(frame.data());glTranslatef(anchor[0],anchor[1],anchor[2]);
                        glRotatef(90-PedModelForwardAngle(asset.model),0,0,1);
                    }
                }
            }
            const bool physicsMesh = !seated && !nativeAttached &&
                physicalState != session.runtime.missionCombat.end() &&
                VcsRagdoll::suppliesGeometry(physicalState->second.ragdoll);
            if(!seated&&!nativeAttached) {
                if(transitioning) {
                    statusMessage="Mission character "+std::to_string(item.first)+
                        " could not play the animation for entering or leaving a vehicle: "+ignored;
                    glPopMatrix();continue;
                }
                session.sampleMissionCharacter(item.first, posed, ignored, !physicsMesh);
            }
            std::array<uint32_t,6> clothing{};
            const bool hasClothing=characterClothing(session,character,clothing);
            auto& physical = session.runtime.missionCombat[item.first];
            auto& severance = physical.dismemberment;
            if (character.health > 0 && severance.removedMask) severance = {};
            severance.removedMask = character.dismemberedParts;
            const auto limbRoot = VcsDismemberment::groundFrame(asset.model,
                {character.x, character.y, character.z}, character.heading + 90.0f);
            const auto characterBlend = session.missionBlends.find(item.first);
            if (!seated && !nativeAttached && characterBlend != session.missionBlends.end()) {
                if (!VcsRagdoll::applyPedestrianPose(physical.ragdoll, session.pedestrianAnimation,
                    asset.model, limbRoot, {character.x,character.y,character.z}, severance.removedMask,
                    posed, characterBlend->second.boneFrames, ignored) && physicsMesh)
                    session.sampleMissionCharacter(item.first, posed, ignored);
            }
            VcsDismemberment::Mesh body;
            const bool hasCut = VcsDismemberment::prepareBody(session.runtime, severance,
                asset, posed, limbRoot, body, hasClothing ? &clothing : nullptr);
            CHeadMotion motion{character.alive ? std::max(0.0f,character.movementSpeed) : -1.0f,uint32_t(item.first)};
            const auto& visibleActor=asset;
            if(!seated&&!nativeAttached)
                pedestrianTransform(visibleActor,{character.x,character.y,character.z},character.heading+90);
            if (!physical.bloodBurst) r.actor(motion,
                visibleActor,posed,actorTextures,palette,character.renderAlpha,nullptr,
                hasClothing?&clothing:nullptr,eMeshCategory::World,nullptr,nullptr,false,false,
                nullptr,eTrafficPaint::Original,0,0,
                hasCut ? &body : nullptr);glPopMatrix();
            const auto combat = session.runtime.missionCombat.find(item.first);
            const auto blend = session.missionBlends.find(item.first);
            if (!seated && character.alive && combat != session.runtime.missionCombat.end() &&
                blend != session.missionBlends.end() && !physical.bloodBurst &&
                !physical.ragdoll.active && !physical.ragdoll.requested)
                r.heldWeapon(session, asset, blend->second, {character.x, character.y, character.z},
                    character.heading + 90, combat->second.weapon, actorTextures, palette, character.renderAlpha,
                    nativeAttached?&nativeRoot:nullptr,eMuzzleOwner::MissionPed,item.first);
        }
    }
    // Authored scene props remain part of the world while the CUT replaces its
    // characters and camera; they are not members of the cutscene actor list.
    std::vector<const CScriptWorld::Object*> scriptObjectOrder,drawLastObjects;
    std::array<CScriptWorld::Object,20> empireObjects;
    scriptObjectOrder.reserve(env.objects.size()+empireObjects.size());drawLastObjects.reserve(env.objects.size());
    if(env.area==0)for(size_t slot=0;slot<env.animatedEmpireEntities.size();++slot) {
        const auto& entity=env.animatedEmpireEntities[slot];
        if(entity.site<0 || entity.model<0)continue;
        const auto& pose=VcsEmpireSites[size_t(entity.site)];
        auto& object=empireObjects[slot];
        object.handle=int32_t(0x800000u|uint32_t(slot));object.model=entity.model;
        object.x=pose[0];object.y=pose[1];object.z=pose[2];object.heading=pose[3]*57.2957763671875f;
        scriptObjectOrder.push_back(&object);
    }
    for(const auto& object:env.objects) {
        if(object.deferredRender)continue;
        if(object.drawLast)drawLastObjects.push_back(&object);
        else scriptObjectOrder.push_back(&object);
    }
    std::stable_sort(drawLastObjects.begin(),drawLastObjects.end(),[&](const auto* left,const auto* right) {
        return std::hypot(left->x-eye.x,left->y-eye.y,left->z-eye.z)>
            std::hypot(right->x-eye.x,right->y-eye.y,right->z-eye.z);
    });
    scriptObjectOrder.insert(scriptObjectOrder.end(),drawLastObjects.begin(),drawLastObjects.end());
    for(const auto& object:env.objects)if(object.deferredRender)scriptObjectOrder.push_back(&object);
    if(showVehicleBodies && session.active() && env.area==0 && !env.cutscene.playing && env.planesAllowedToMove) {
        glUseProgram(0);
        BlimpGraphics::draw(session.runtime.blimp,eye,r.sky.state(),r.sky.time(),float(farClip));
    }
    if (showObjects) for(const auto* pointer:scriptObjectOrder) {
        const auto& object=*pointer;
        if(!object.damage.visible||env.invisibleScriptObjects.count(object.handle)||
            (!VcsScriptObjectAreaVisible(object.area,env.area)))continue;
        if (!NativeObjectTimeAllowsDraw(session.archive.unpackedBytes(), object.model,
                session.vcs(), session.runtime.clockHour, [&](int32_t id) {
                    return session.missionAssets.count(id) || session.compiledWorldAssets.count(id);
                })) continue;
        const auto compiled=session.compiledWorldAssets.find(object.model);
        if(compiled!=session.compiledWorldAssets.end()) {
            const auto& asset=compiled->second;
            if(asset.sourceArea>=session.areas.size())continue;
            const auto& browser=*session.areas[asset.sourceArea];
            const auto matrix=NormalizedPlacement(ScriptObjectMatrix(
                object.x,object.y,object.z,object.rotationX,object.rotationY,object.heading),
                asset.geometry.scale,asset.geometry.offset);
            glPushMatrix();glMultMatrixf(matrix.data());
            glDisable(GL_CULL_FACE);glEnable(GL_DEPTH_TEST);
            CWorldPlacement owner;owner.sectorIndex=UINT32_MAX;
            for(unsigned pass=0;pass<2;++pass)for(const auto& part:asset.geometry.parts) {
                if(part.transparent!=(pass!=0))continue;
                const auto& mesh=part.mesh;
                glPushMatrix();
                r.deform(eMeshCategory::World,MeshEffectBounds(mesh.bounds),mesh.resourceIndex,matrix.data());
                uint32_t material=UINT32_MAX-1;bool drawing=false;
                std::array<float, 2> uvOffset{};
                for(const auto& triangle:mesh.triangles) {
                    if(triangle.a>=mesh.vertices.size()||triangle.b>=mesh.vertices.size()||triangle.c>=mesh.vertices.size())continue;
                    if(material!=triangle.textureId) {
                        if(drawing)glEnd();material=triangle.textureId;
                        const auto* source=frame[asset.sourceArea].resolveTexture(int32_t(material),mesh,owner);
                        GLuint texture=r.worldTexture(session,asset.sourceArea,source);
                        uvOffset = WorldUvOffset(texture ? source : nullptr, uvSeconds);
                        bool fractional=false;
                        if(source&&part.transparent) {
                            auto& known=frame[asset.sourceArea].fractionalAlpha;
                            auto alpha=known.find(source);
                            if(alpha==known.end()) {
                                size_t count=0;const size_t pixels=source->rgba.size()/4;
                                for(size_t pixel=0;pixel<pixels;++pixel)
                                    if(source->rgba[pixel*4+3]>8&&source->rgba[pixel*4+3]<247)++count;
                                alpha=known.emplace(source,count>=std::max<size_t>(32,pixels/5)).first;
                            }
                            fractional=alpha->second;
                        }
                        const auto materialKind=part.transparent&&texture&&!fractional?
                            eShaderKind::Vegetation:eShaderKind::World;
                        const GLuint program=r.programs[size_t(materialKind)];
                        setProgram(program,sky,false,&r.lightEye,&r.upEye,r.rain,materialKind,true);
                        const GLint scale=glGetUniformLocation(program,"uPs2ColorScale");
                        if(scale>=0)glUniform1f(scale,texture?255.0f/128.0f:1.0f);
                        bindTexture(program,texture,r.whiteTexture);
                        const float emission=PortableEmission(source);
                        glUniform1f(glGetUniformLocation(program,"uEmissiveStrength"),emission);
                        if(fractional) {
                            glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
                            glDepthMask(GL_FALSE);glDisable(GL_ALPHA_TEST);
                        } else {
                            glDisable(GL_BLEND);glDepthMask(GL_TRUE);
                            if(texture) {glEnable(GL_ALPHA_TEST);glAlphaFunc(GL_GREATER,.08f);}
                            else glDisable(GL_ALPHA_TEST);
                        }
                        ApplyDebugFaceSettings();
                        glBegin(GL_TRIANGLES);drawing=true;
                    }
                    for(uint32_t index:{triangle.a,triangle.b,triangle.c}) {
                        const auto& vertex=mesh.vertices[index];
                        if((gPortableShaderProfile==2)&&vertex.hasPs2Color)
                            glColor4ubv(vertex.ps2Color.data());
                        else if(vertex.hasPrelight)glColor4ub(vertex.red,vertex.green,vertex.blue,vertex.alpha);
                        else glColor4f(1,1,1,1);
                        if(gPortableShaderProfile==2)
                            glNormal3f(vertex.ps2Nx,vertex.ps2Ny,vertex.ps2Nz);
                        else glNormal3f(vertex.nx,vertex.ny,vertex.nz);
                        glTexCoord2f(vertex.u + uvOffset[0], vertex.v + uvOffset[1]);
                        glVertex3f(vertex.x,vertex.y,vertex.z);
                    }
                }
                if(drawing)glEnd();
                glPopMatrix();
            }
            glPopMatrix();continue;
        }
        const auto found=session.missionAssets.find(object.model);
        if(found==session.missionAssets.end())continue;
        CModelFile selectedAtomic;
        const CModelFile* selectedModel = nullptr;
        if (found->second.model.modelKind() == eModelKind::SimpleModel) {
            size_t atomic = 0;
            std::string error;
            const auto distance = session.archive.isPsp() ? std::optional<float>(std::hypot(
                object.x-eye.x, object.y-eye.y, object.z-eye.z)) : std::nullopt;
            if (!NativeObjectAtomicIndex(session.archive.unpackedBytes(),
                    session.archive.gameVariant(), object.model, object.damage.renderDamaged, atomic, error,
                    distance, modelLodMultiplier)) {
                session.mission.state = eMissionState::Unsupported;
                session.mission.diagnostic = "Script object " + std::to_string(object.handle) + ": " + error;
                statusMessage = session.mission.diagnostic;
                return;
            }
            if (atomic == NoObjectAtomic) continue;
            selectedAtomic = found->second.model;
            if (!selectedAtomic.selectSimpleModelAtomic(atomic, error)) {
                session.mission.state = eMissionState::Unsupported;
                session.mission.diagnostic = "Script object " + std::to_string(object.handle) +
                    " atomic " + std::to_string(atomic) + ": " + error;
                statusMessage = session.mission.diagnostic;
                return;
            }
            selectedModel = &selectedAtomic;
        }
        const int weaponId=PickupWeaponNativeId(object.model,found->second.name,
            session.runtime.weapons,[&](const std::string& name) {
                return env.modelIdByName?env.modelIdByName(name):-1;
            });
        const auto& asset=found->second;
        const auto& points=selectedModel?selectedModel->previewPoints():asset.model.previewPoints();
        glPushMatrix();glTranslatef(object.x,object.y,object.z);glRotatef(object.heading,0,0,1);
        glRotatef(object.rotationX,1,0,0);glRotatef(object.rotationY,0,1,0);
        r.actor({},asset,points,actorTextures,palette,255,nullptr,nullptr,
            weaponId>=0?eMeshCategory::Weapons:eMeshCategory::World,selectedModel);glPopMatrix();
    }
    if(showObjects && session.escalatorStepAsset) {
        const auto& asset=*session.escalatorStepAsset;
        for(const auto& escalator:session.runtime.escalators.escalators)if(escalator.active)
            for(const auto& step:escalator.steps) {
                if(step.worldIndex>=session.archive.nativeWorld().instances.size())continue;
                const auto& instance=session.archive.nativeWorld().instances[step.worldIndex];
                glPushMatrix();glMultMatrixf(instance.matrix.data());
                r.actor({},asset,asset.model.previewPoints(),actorTextures,palette);glPopMatrix();
            }
    }
    if(showObjects && session.active())for(const auto& projectile:session.runtime.projectiles) {
        if(projectile.kind!=eProjectileKind::SeaMine||projectile.weapon>=session.runtime.weapons.size())continue;
        const size_t visual=session.runtime.weapons[projectile.weapon].projectileVisual;
        if(visual>=session.weaponAssets.size())continue;
            const auto& asset=session.weaponAssets[visual];
        glPushMatrix();
        glTranslatef(projectile.position.x,projectile.position.y,projectile.position.z);
        glRotatef(projectile.yaw,0,0,1);
        r.actor({},asset,asset.model.previewPoints(),actorTextures,palette,255,nullptr,nullptr,
            eMeshCategory::Weapons);
        glPopMatrix();
    }
    if(showObjects && session.active()) {
        const auto renderPickup=[&](const CGameModel& original,CVector position,
            int weaponId, const CVcsPickupVisual* nativeVisual) {
            const float dx=position.x-eye.x,dy=position.y-eye.y;
            if(dx*dx+dy*dy>140.0f*140.0f)return;
            if (!nativeVisual || !nativeVisual->valid) return;
            const auto& asset=original;
            glPushMatrix();
            glMultMatrixf(nativeVisual->matrix.data());
            r.actor({},asset,asset.model.previewPoints(),actorTextures,palette,255,nullptr,nullptr,
                weaponId>=0?eMeshCategory::Weapons:eMeshCategory::World);glPopMatrix();
        };
        if(session.runtime.pickupsEnabled)for(size_t index=0;index<session.runtime.pickups.size();++index) {
            const auto& pickup=session.runtime.pickups[index];
            if(pickup.respawn>0||pickup.ammunition<=0||pickup.weapon>=session.runtime.weapons.size())continue;
            const auto& weapon=session.runtime.weapons[pickup.weapon];
            if(weapon.visual>=session.weaponAssets.size())continue;
            auto position=pickup.position;position.z+=.5f;
            const auto* nativeVisual=index<r.pickupVisuals.size()?&r.pickupVisuals[index]:nullptr;
            renderPickup(session.weaponAssets[weapon.visual], position, weapon.nativeId, nativeVisual);
        }
        for(size_t index=0;index<env.pickups.size();++index) {
            const auto& pickup=env.pickups[index];
            if(pickup.unavailable || pickup.removed || pickup.type==0 ||
                pickup.area!=session.runtime.visibleArea)continue;
            const int32_t assetKey=pickup.modelNameOverride.empty()?pickup.model:INT32_MIN+std::max(0,pickup.handle);
            const auto asset=session.missionAssets.find(assetKey);
            if(asset==session.missionAssets.end())continue;
            const int weaponId=PickupWeaponNativeId(pickup.model,asset->second.name,
                session.runtime.weapons,[&](const std::string& name) {
                    return env.modelIdByName?env.modelIdByName(name):-1;
                });
            const size_t nativeIndex=session.runtime.pickups.size()+index;
            const auto* nativeVisual=nativeIndex<r.pickupVisuals.size()?&r.pickupVisuals[nativeIndex]:nullptr;
            renderPickup(asset->second, {pickup.x,pickup.y,pickup.z}, weaponId, nativeVisual);
        }
    }
    glUseProgram(0);glDepthMask(GL_TRUE);glDisable(GL_ALPHA_TEST);glDisable(GL_BLEND);glDisable(GL_TEXTURE_2D);
    if(aeroWater) {
        performanceFrame.next(CRenderPerformance::Water);
        drawWaterWithScene();
    }
    performanceFrame.next(CRenderPerformance::ProjectedShadows);
    if(session.active() && !nativeCutscene && env.groundHeightAt) {
        glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_CURRENT_BIT|GL_TEXTURE_BIT|GL_POLYGON_BIT);
        const auto selectTexture=[](GLenum unit) {glActiveTexture(unit);};
        const auto shadowTextureState=VcsBeginActorShadowTextureState(true,selectTexture);
        glUseProgram(0);glDisable(GL_LIGHTING);glDisable(GL_CULL_FACE);glDisable(GL_ALPHA_TEST);
        glEnable(GL_DEPTH_TEST);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);glEnable(GL_TEXTURE_2D);glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
#ifndef __ANDROID__
        glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(0.0f,-2.0f);
#endif
        const float strength=r.sky.hasNativeTimecycle()?r.sky.state().shadowStrength:128.0f;
        const auto drawActorShadow=[&](const CActorShadow& shadow) {
            if(env.sphereOnScreen&&!env.sphereOnScreen(shadow.position,
                2.0f+std::hypot(shadow.halfWidth,shadow.halfLength)))return;
            const auto texture=r.particleTextures.find(shadow.texture);
            if(texture==r.particleTextures.end()||!texture->second)return;
            glBindTexture(GL_TEXTURE_2D,texture->second);
            glColor4f(0,0,0,std::clamp(shadow.opacity,0.0f,1.0f));
            glBegin(GL_TRIANGLES);
            VisitNativeActorShadow(shadow,session.archive.nativeWorld(),[](const auto& triangle) {
                for(const auto& vertex:triangle) {
                    glTexCoord2fv(vertex.uv.data());glVertex3fv(vertex.position.data());
                }
            });
            glEnd();
        };
        if(showVehicleBodies)
            VisitVehicleActorShadows(session.runtime,env,session.vehicles,session.vehicleAssets.size(),eye,strength,drawActorShadow);
        if(showPeds && ActorShadowSpriteVisible((gPortableShaderProfile==AeroShaderProfile),true)) {
            VisitPedActorShadows(session.runtime,env,session.pedestrians,session.playerPosition,
                session.playerHeading,eye,strength,drawActorShadow,
                {r.sky.state().sunDirectionX,r.sky.state().sunDirectionY,r.sky.state().sunDirectionZ});
        }
        if(showVehicleBodies&&DrawFlags.effects)
            StreetLighting::drawStreetEffects(session.runtime,env,session.vehicles,
                session.vehicleAssets.size(),eye,session.archive.nativeWorld(),[&](const char* name) {
                    const auto texture=r.particleTextures.find(name);
                    return texture==r.particleTextures.end()?GLuint(0):texture->second;
                });
        VcsEndActorShadowTextureState(shadowTextureState,selectTexture);
    }
    if (session.active() && env.groundHeightAt && !env.frameScriptShadows.empty()) {
        glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_CURRENT_BIT | GL_TEXTURE_BIT | GL_POLYGON_BIT);
        glDisable(GL_LIGHTING);glDisable(GL_CULL_FACE);glDisable(GL_ALPHA_TEST);
        glEnable(GL_DEPTH_TEST);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);glEnable(GL_TEXTURE_2D);glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
#ifndef __ANDROID__
        glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(0.0f,-2.0f);
#endif
        for (const auto& entry : env.frameScriptShadows) {
            const auto& shadow = entry.second;
            if(!ActorShadowSpriteVisible((gPortableShaderProfile==AeroShaderProfile),shadow.pedestrian))continue;
            if (shadow.intensity <= 0 || shadow.radius <= 0 ||
                std::hypot(shadow.position[0] - eye.x, shadow.position[1] - eye.y) >
                    float(shadow.pedestrian ? 240 : 200)) continue;
            const auto texture = r.particleTextures.find(shadow.pedestrian ? "shad_ped" : "fight_ring");
            if (texture == r.particleTextures.end() || !texture->second) continue;
            glBindTexture(GL_TEXTURE_2D, texture->second);
            glColor4ub(shadow.color[0], shadow.color[1], shadow.color[2],
                uint8_t(std::clamp(int(shadow.intensity), 0, 255)));
            ProjectScriptShadow(shadow.position, shadow.radius, env.groundHeightAt,
                [](const std::array<CScriptShadowVertex, 4>& tile) {
                    glBegin(GL_QUADS);
                    for (const auto& vertex : tile) {
                        glTexCoord2fv(vertex.uv.data());
                        glVertex3fv(vertex.position.data());
                    }
                    glEnd();
                });
        }
        glPopAttrib();
    }
    glUseProgram(0);
#ifdef __ANDROID__
    aeroDepthReady=aero&&!immersion.immersion&&
        r.aeroSsao.capture(SDL_GL_GetCurrentContext(),
            16777216u);
#else
    if(aero&&!immersion.immersion)
        aeroDepthReady=r.aeroSsao.draw(waterProjection.data(),SDL_GL_GetCurrentContext(),0.f,4,16777216u);
#endif
    const bool volumeFrame=aero&&drawMapLights&&!immersion.immersion;
    const unsigned shadowLampCount=volumeFrame?nearestVolumeLamps.frontCount:0;
    GLuint volumeDepth=aeroDepthReady?r.aeroSsao.depthTexture():0;
    int volumeWidth=r.aeroSsao.textureWidth(),volumeHeight=r.aeroSsao.textureHeight();
#ifndef __ANDROID__
    if(!volumeDepth&&volumeFrame&&(aeroFroxelLights.count||shadowLampCount)) {
        volumeDepth=r.aeroSsao.prepareVolumeDepth(SDL_GL_GetCurrentContext());
        GLint viewport[4]{};
        glGetIntegerv(GL_VIEWPORT,viewport);
        volumeWidth=viewport[2];
        volumeHeight=viewport[3];
    }
#endif
    bool drawnVehicleVolume=false;
    if(shadowLampCount&&volumeDepth) {
        drawnVehicleVolume=r.aeroVehicleVolume.draw(nearestVolumeLamps.lamps,shadowLampCount,volumeDepth,
            volumeWidth,volumeHeight,waterProjection.data(),waterView.data(),
                SDL_GL_GetCurrentContext(),[&](const double* lightProjection,const double* lightView) {
                    CViewFrustum lightFrustum;lightFrustum.set(lightProjection,lightView);
                    glUseProgram(r.shadowProgram);glUniform1i(glGetUniformLocation(r.shadowProgram,"tex0"),0);
                    const GLint textured=glGetUniformLocation(r.shadowProgram,"uUseTexture");
                    glActiveTexture(GL_TEXTURE0);glClientActiveTexture(GL_TEXTURE0);
                    glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);glDisableClientState(GL_NORMAL_ARRAY);
                    glEnableClientState(GL_TEXTURE_COORD_ARRAY);glEnableClientState(GL_COLOR_ARRAY);glEnableClientState(GL_VERTEX_ARRAY);
                    CWorldDrawVertices vertices;CWorldIndexBatches batches;
                    CNativeUvCoordinates coordinates;std::vector<std::array<float,4>> colors;
                    for(size_t area=0;area<session.areas.size();++area) {
                        const auto& browser=*session.areas[area];
                        for(size_t index=0;index<browser.placements().size();++index) {
                            if(!selected[sourceOffsets[area]+index])continue;
                            const auto& placement=browser.placements()[index];
                            if(!WorldCastsShadow(placement))continue;
                            const auto found=frame[area].findMesh(placement);
                            const auto* mesh=browser.placementModelSwap(index);if(!mesh&&found)mesh=found->draw;
                            if(mesh)mesh=&mesh->forVegetationDraw(aero,placement,eye,
                                aero);
                            if(!mesh||mesh->vertices.empty()||mesh->triangles.empty()||
                                !lightFrustum.visible(mesh->bounds,placement.matrix))continue;
                            vertices.prepare(*mesh,r.meshEffects,r.meshTime,placement.matrix,false);batches.build(*mesh,false);
                            if(batches.indices.empty())continue;
                            colors.resize(vertices.count);
                            for(size_t v=0;v<vertices.count;++v)colors[v]={1,1,1,WorldShadowVertexAlpha(vertices.vertices[v])};
                            glPushMatrix();glMultMatrixf(placement.matrix);
                            r.deform(eMeshCategory::World,MeshEffectBounds(mesh->bounds),mesh->resourceIndex,placement.matrix);
                            glVertexPointer(3,GL_FLOAT,sizeof(CWorldMeshVertex),&vertices.vertices->x);
                            glColorPointer(4,GL_FLOAT,sizeof(colors.front()),colors.data());
                            for(const auto& range:batches.ranges) {
                                const auto* source=frame[area].resolveTexture(int32_t(range.materialId),*mesh,placement);
                                GLuint texture=r.worldTexture(session,area,source);
                                coordinates.prepare(&vertices.vertices->u,vertices.count,sizeof(CWorldMeshVertex),
                                    WorldUvOffset(texture?source:nullptr,uvSeconds));
                                glTexCoordPointer(2,GL_FLOAT,GLsizei(coordinates.stride),coordinates.data);
                                glBindTexture(GL_TEXTURE_2D,texture?texture:r.whiteTexture);glUniform1i(textured,texture?1:0);
                                glDrawElements(GL_TRIANGLES,GLsizei(range.indexCount),GL_UNSIGNED_INT,batches.indices.data()+range.firstIndex);
                            }
                            glPopMatrix();
                        }
                    }
                    glPopClientAttrib();
                },aero);
    }
    if(aero)SubmitAeroVehicleLamps(aeroFroxelLights,nearestVolumeLamps,
        {eye.x,eye.y,eye.z},drawnVehicleVolume);
    if(aero)aeroFroxelLights.limitInterior(frameInterior,nativeCutscene||env.cutscene.playing);
    if(volumeFrame&&volumeDepth&&aeroFroxelLights.count) {
        r.aeroLocalVolume.draw(aeroFroxelLights.lights,aeroFroxelLights.count,volumeDepth,
            volumeWidth,volumeHeight,waterProjection.data(),waterView.data(),
            SDL_GL_GetCurrentContext(),aero);
    }

    if(aeroDepthReady && r.sky.isEnabled() && gPortableShadowReady && gPortableShadowTexture) {
        const auto& celestial=gPortableFrameCelestial;
        std::array<float,16> inverseProjection{};
        const auto volume=gPortableNightLight.active?CAeroCelestialVolume{true,.38f*gPortableNightLight.visibility}:
            AeroCelestialVolume(celestial.sun,0.0f,true);
        if(volume.intensity>.001f&&!frameInterior&&gPortableCascades.valid&&
            inverseMatrix(waterProjection.data(),inverseProjection.data())) {
            const float scale=std::sqrt(waterView[0]*waterView[0]+waterView[1]*waterView[1]+waterView[2]*waterView[2]);
            const auto color = AeroShaftColor(sky, volume.moon,
                volume.moon ? gPortableNightLight.visibility : celestial.sun);
            r.aeroSunRays.draw(r.aeroSsao.depthTexture(),r.aeroSsao.textureWidth(),
                r.aeroSsao.textureHeight(),gPortableShadowTexture,inverseProjection.data(),
                gPortableEyeToShadow.data(),r.lightEye,color,
                volume.intensity,r.shadowRadius,scale,SDL_GL_GetCurrentContext(),
                32,&gPortableCascades,r.shadowSize);
        }
    }
    if(session.active()&&DrawFlags.effects) {
        glUseProgram(0);
        VcsDrawVcsLandingPrints(session.runtime,[&](const char* name) {
            const auto texture=r.particleTextures.find(name);
            return texture==r.particleTextures.end()?GLuint(0):texture->second;
        });
    }
    if(session.active()&&immersion.immersion>.535f)
        r.underwater.draw(immersion,SDL_GL_GetCurrentContext(),&SDL_GL_GetProcAddress);
    performanceFrame.next(CRenderPerformance::CoronasMarkers);
    if (session.active()) {
        const auto& sun=r.sky.state();
        const CVector sunPosition{eye.x+sun.sunDirectionX*150.0f,
            eye.y+sun.sunDirectionY*150.0f,eye.z+sun.sunDirectionZ*150.0f};
        const bool clearSun=TraceNativeBuildings(session.archive.nativeWorld(),sunPosition,eye)>=.999f;
        if(DrawFlags.effects)
            r.sky.drawNativeSunCoronas(clearSun,env.gameMilliseconds,env.nativeScriptTimeStep,
                session.runtime.visibleArea!=0,cameraView.nativeFieldOfView);
    }
    if(!viewerEffects&&r.viewerLights.initialized)r.viewerLights={};
    if (drawMapLights) {
        auto& lightFrame=viewerEffects?r.viewerLights:r.c2dLights;
        // # Use elapsed viewer time on the opening frame, then fade changes normally.
        if(viewerEffects&&!lightFrame.initialized)lightFrame.initialized=true;
        VcsUpdateC2dLights(lightFrame, session.archive.leeds2dfxEffects(),
            session.archive.leeds2dfxWorldInstances(), session.archive.nativeWorld(), eye,
            worldLightClock, sky.spriteSize,
            [&](const CVector& point, float radius) {
                if(viewerEffects)return cameraView.sphereVisible({point.x,point.y,point.z},radius);
                return !env.sphereOnScreen || env.sphereOnScreen({point.x, point.y, point.z}, radius);
            }, [&](const CVector& point, const CVector& camera) {
                return TraceNativeBuildings(session.archive.nativeWorld(), point, camera) >= .999f;
            }, aeroSceneLights.empty()?nullptr:&aeroSceneLights);

        glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT | GL_DEPTH_BUFFER_BIT | GL_TEXTURE_BIT | GL_LIGHTING_BIT);
        if(viewerEffects) {
            glActiveTexture(GL_TEXTURE0);
            glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
        }
        glDisable(GL_LIGHTING); glDisable(GL_FOG); glDisable(GL_ALPHA_TEST); glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFunc(aero?GL_SRC_ALPHA:GL_ONE,GL_ONE);
        glDepthMask(GL_FALSE);
        const CVector right{float(view[0]), float(view[4]), float(view[8])};
        const CVector upDirection{float(view[1]), float(view[5]), float(view[9])};
        std::array<float,16> coronaView, coronaProjection;
        std::copy(view, view+16, coronaView.begin());
        std::copy(projection, projection+16, coronaProjection.begin());
        glMatrixMode(GL_TEXTURE);glPushMatrix();glLoadIdentity();glMatrixMode(GL_MODELVIEW);
        ForEachC2dCoronaSprite(lightFrame, coronaView.data(), coronaProjection.data(),
            viewerEffects?viewRectangle.height:height,
            [&](const CC2dCoronaSprite& sprite) {
            if(!DrawFlags.effects)return;
            const auto& center = sprite.position;
            if (sprite.depthTest) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
            const GLuint improved=r.sky.improvedLightingTexture(sprite.texture);
            const auto texture=r.particleTextures.find(sprite.texture);
            const GLuint handle=(viewerEffects||sprite.spriteOnly)&&improved?improved:
                (texture==r.particleTextures.end()?0:texture->second);
            if(C2dUseSoftGlow(sprite,handle!=0,viewerEffects)) {
                glShadeModel(GL_SMOOTH);
                const float radius=std::abs(sprite.radius)*1.4f;
                VcsDrawSoftCoronaGlow({center.x,center.y,center.z},
                    {right.x,right.y,right.z},{upDirection.x,upDirection.y,upDirection.z},
                    radius,radius,sprite.color,sprite.alpha*.6f);
                if(viewerEffects&&aero)glBlendFunc(GL_SRC_ALPHA,GL_ONE);
                return;
            }
            if (handle) {glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, handle);}
            else glDisable(GL_TEXTURE_2D);
            glColor4f(sprite.color[0]*sprite.alpha, sprite.color[1]*sprite.alpha, sprite.color[2]*sprite.alpha, 1);
            if (handle) {
                glBegin(GL_QUADS);
                for (const auto& corner : std::array<std::array<float,2>,4>{{{-1,-1},{1,-1},{1,1},{-1,1}}}) {
                    const float x=sprite.radius*(corner[0]*std::cos(sprite.rotation)-corner[1]*std::sin(sprite.rotation));
                    const float y=sprite.radius*(corner[0]*std::sin(sprite.rotation)+corner[1]*std::cos(sprite.rotation));
                    glTexCoord2f((corner[0]+1)*.5f, (1-corner[1])*.5f);
                    glVertex3f(center.x+right.x*x+upDirection.x*y,
                        center.y+right.y*x+upDirection.y*y, center.z+right.z*x+upDirection.z*y);
                }
                glEnd();
            }
        },r.sky.previousNativeWeather()==3u?1.0f:0.0f);
        if (DrawFlags.effects) {
            if(session.active())VcsDrawDotMatrixSigns(env, session.vcs(), coronaView.data(), [&] {
                const auto it = r.particleTextures.find("coronastar");
                return it == r.particleTextures.end() ? GLuint(0) : it->second;
            });
        }
        if(session.active()) {
            UpdateScriptCoronaFrame(r.scriptCoronas,env.scriptCoronas,env.frameScriptCoronas,
                session.vcs(),env.gameMilliseconds,env.nativeScriptTimeStep,coronaView.data(),coronaProjection.data());
            glEnable(GL_DEPTH_TEST);
            ForEachScriptCoronaSprite(r.scriptCoronas,coronaView.data(),coronaProjection.data(),height,
                sky.spriteSize,r.sky.previousNativeWeather()==3u?1.0f:0.0f,[&](const CScriptCoronaSprite& sprite) {
                if(!DrawFlags.effects)return;
                const char* name=CoronaTextureName(sprite.texture);
                if(!name)return;
                const auto texture=r.particleTextures.find(name);
                if(texture==r.particleTextures.end()||!texture->second)return;
                glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,texture->second);
                glColor4f(sprite.color[0],sprite.color[1],sprite.color[2],1);
                const float cosine=std::cos(sprite.rotation),sine=std::sin(sprite.rotation);
                glBegin(GL_QUADS);
                for(const auto& corner:std::array<std::array<float,2>,4>{{{-1,-1},{1,-1},{1,1},{-1,1}}}) {
                    const float x=sprite.halfWidth*(corner[0]*cosine-corner[1]*sine);
                    const float y=sprite.halfHeight*(corner[0]*sine+corner[1]*cosine);
                    glTexCoord2f((corner[0]+1)*.5f,(1-corner[1])*.5f);
                    glVertex3f(sprite.position[0]+right.x*x+upDirection.x*y,
                        sprite.position[1]+right.y*x+upDirection.y*y,
                        sprite.position[2]+right.z*x+upDirection.z*y);
                }
                glEnd();
            });
        }
        glMatrixMode(GL_TEXTURE);glPopMatrix();glMatrixMode(GL_MODELVIEW);
        glPopAttrib();
        if(session.active())drawMissionWorldMarkers(session,eye,r.particleTextures);
    }
    performanceFrame.next(CRenderPerformance::Hud);
    if(session.active() && (!session.paused || session.runtime.pauseMap) &&
        (!DebugRender.enabled || DebugRender.hud || session.runtime.pauseMap)) {
        CImGuiViewport hudViewport(hudRectangle);
        r.worldNames.update(session.archive.unpackedBytes(), session.archive.nativeWorld().zones,
            session.missionGxt, session.runtime, session.environment, session.playerPosition, session.vcs());
        helpBindings.driving=session.runtime.occupiedVehicle>=0||session.environment.remoteVehicle>=0||
            session.environment.remoteControl.vehicle>=0;
        helpBindings.motorcycle=ControlledVehicleIsMotorcycle(session.runtime);
        const int scriptRadarMode=session.environment.radarDisplayMode;
        if(session.archive.isPsp()) {
            if(session.pspPreferences.radar==2)session.environment.radarDisplayMode=3;
            else if(session.pspPreferences.radar==1)
                session.environment.radarDisplayMode=scriptRadarMode==0?1:scriptRadarMode==2?3:scriptRadarMode;
        }
        revcsDrawHud(session.runtime,session.archive.nativeWorld().paths,session.pedestrians,
            session.playerPosition,session.playerHeading,session.camera.yaw,session.vcs(),
            false,session.environment.cutscene.playing,&r.hud,&session.environment,&session.camera,0,
            session.environment.invertedMap,nullptr,&helpBindings,session.program.activeMission(),session.archive.isPsp(),
            weaponIconColor, false);
        session.environment.radarDisplayMode=scriptRadarMode;
        {
            const float opacity=session.runtime.pauseMenu?1.0f:std::min(session.runtime.missionHudCameraFade.current,
                MissionHudFadeOpacity(false,false,true,
                    session.environment.fadeAlpha,eHudFadeDirection::AgainstScreenOverlay));
            CHudFadeVertices fade(ImGui::GetForegroundDrawList(),opacity);
            r.worldNames.draw(ImGui::GetForegroundDrawList(), &r.hud, session.runtime, session.environment, session.vcs());
        }
    }
    performanceFrame.next(CRenderPerformance::Particles);
    if(session.active()&&DrawFlags.effects) {
        GLint viewport[4];glGetIntegerv(GL_VIEWPORT,viewport);
        if(viewport[2]>0&&viewport[3]>0)
            session.runtime.particleViewportSize={float(viewport[2]),float(viewport[3])};
        if(session.environment.rubbishEnabled && session.runtime.visibleArea==0 &&
           !session.runtime.playerWater.active && !session.environment.cutscene.playing) {
            glUseProgram(0);
            constexpr bool fourthTexture = true;
            const auto selectTexture=[](GLenum unit){glActiveTexture(unit);};
            const auto renderState=VcsBeginTransparentPass(true,selectTexture);
            VcsDrawRubbish(session.runtime.rubbish,[&](const char* name) {
                const auto found=r.particleTextures.find(name);
                return found==r.particleTextures.end()?GLuint(0):found->second;
            },fourthTexture);
            VcsEndTransparentPass(renderState,selectTexture);
        }
        const bool aeroFire=aero;
        const auto skidTexture=r.particleTextures.find("skid");
        drawRoadSkids(session.runtime,skidTexture==r.particleTextures.end()?0:skidTexture->second,r.sky.state());
        CNativeParticleRenderContext nativeRenderContext;
        nativeRenderContext.nextRandom=[&session]{return session.environment.nextNativeRandom();};
        nativeRenderContext.milliseconds=env.gameMilliseconds;
        nativeRenderContext.lookDirection=session.runtime.nativeParticleLookDirection;
        nativeRenderContext.windVelocity=session.runtime.windVelocity;
        nativeRenderContext.viewport=session.runtime.particleViewportSize;
        nativeRenderContext.psp=session.archive.isPsp();
        drawParticles(session.runtime.particles,r.particleTextures,session.vcs(),
            aeroFire,session.animationSeconds(),&session.runtime.waterCannons,session.runtime.visibleArea,&session.runtime,
            cameraView.nativeFieldOfView,session.archive.isPsp(),nativeRenderContext);
        glUseProgram(0);
        const bool emission=aero;
        VcsDrawWeaponTraces(session.runtime.shotTraces,emission,false,false);
        if(emission)
            VcsDrawMuzzleEmission(session.runtime,session.archive.nativeWorld(),{eye.x,eye.y,eye.z},
                [&](const char* name) {
                    const auto found=r.particleTextures.find(name);
                    return found==r.particleTextures.end()?GLuint(0):found->second;
                });
        {
            glUseProgram(0);
            VcsDrawVcsPickupVisuals(r.pickupVisuals,session.archive.nativeWorld(),
                {eye.x,eye.y,eye.z},[&](const char* name) {
                    const auto found=r.particleTextures.find(name);
                    return found==r.particleTextures.end()?GLuint(0):found->second;
                },0,false,false,r.sky.improvedCoronaMask());
        }
    }
    performanceFrame.next(CRenderPerformance::PostEffects);
    glUseProgram(0);
#ifndef __ANDROID__
    if(gPortableShaderProfile==2 && r.sky.hasNativeTimecycle()) {
        const auto& sky=r.sky.state();
        const auto effects=Ps2PostEffects(drawTrails?sky.radiosityIntensity:0.0f,
            drawTrails?sky.radiosityLimit:0.0f,sky.frameGlowIntensity,sky.frameGlowRadius,
            {sky.frameFilter.r,sky.frameFilter.g,sky.frameFilter.b},true);
        r.ps2PostEffects.draw(effects,SDL_GL_GetCurrentContext(),&SDL_GL_GetProcAddress);
    }
#endif
    const auto ps2CaptureStarted=std::chrono::steady_clock::now();
    r.capturePs2Environment({target.x-eye.x,target.y-eye.y,target.z-eye.z});
    r.ps2EnvironmentCaptureMilliseconds=std::chrono::duration<double,std::milli>(
        std::chrono::steady_clock::now()-ps2CaptureStarted).count();
    const bool temporalResolved=ultraTemporal&&UltraTemporalGl.finish(UltraFrame);
    if(ultraTemporal) {width=outputWidth;height=outputHeight;}
    r.speedBlur.draw(viewRectangle.width,viewRectangle.height,DebugGraphics.motionBlur&&speedCamera?session.camera.speedEffects.historyOpacity:0,
        viewRectangle.x,viewRectangle.openGlY(height));
#ifndef __ANDROID__
    if(!temporalResolved&&graphicsQuality.fxaa&&graphicsQualityApplies()&&!nativeCutscene)
        r.fxaa.draw(SDL_GL_GetCurrentContext(),&SDL_GL_GetProcAddress);
#endif
    ApplyDebugBrightness();
    // # Draw the world boxes after the blur so the debug outlines stay readable.
    if(showBounds) {
        const auto& world=session.archive.nativeWorld();
        glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT|GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glDisable(GL_TEXTURE_2D);
        for(const auto& instance:world.instances) {
            const auto found=world.collisionModels.find(instance.modelId);
            if(found==world.collisionModels.end()||!world.collisionModelEnabled(found->second))continue;
            const auto& model=found->second;
            const CMeshBounds bounds{{model.minimum.x,model.minimum.y,model.minimum.z},
                {model.maximum.x,model.maximum.y,model.maximum.z},true};
            if(!frustum.visible(bounds,instance.matrix.data()))continue;
            glPushMatrix();glMultMatrixf(instance.matrix.data());
            drawBoundingBox(model.minimum,model.maximum);
            glPopMatrix();
        }
        glPopAttrib();
    }
    VcsDrawVehicleEnvironmentViewer(vehicleEnvironment);
    if(performance.enabled) { performance.placements=r.renderedPlacements; performance.actors=r.renderedActors; }
    statusMessage="Visible: "+std::to_string(r.renderedPlacements)+" map objects, "+std::to_string(r.renderedActors)+" characters and vehicles.";
    if((gPortableShaderProfile==2)&&!r.ps2EnvironmentDiagnostic.empty())
        statusMessage+=" PS2 reflection: "+r.ps2EnvironmentDiagnostic;
}


// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/frontend/PCHelp.h"
#include "src/core/Game.h"
#include "src/textures/Texture.h"
#include "UltraParticleArtwork.h"
#include "src/streaming/DtzArchive.h"
#include <map>
#include <memory>
#include <filesystem>
#include "src/textures/RetailFont.h"
#include <imgui.h>
#include "WeaponIconColor.h"
#include "src/control/RunningScript.h"
struct CCamera;
class CGxtFile;

struct CRetailHudAssets {
    CUltraParticleArtwork ultraParticles;
    std::map<std::string,CRetailFont> fonts;
    std::map<std::string, std::shared_ptr<const RgbaImage>> sprites;
    uint64_t loadedFingerprint=0;
    size_t fontSprites=0,menuSprites=0,splashSprites=0;
    std::string source;
    std::map<int,std::string> radarTiles;
    int radarGrid=8;
    bool radarAtlas=false;
    float radarWorldMinimum=-2000.0f,radarTileSize=500.0f;
    uint64_t generation = 0;
    bool pcMode = false;
    std::vector<std::string> pcSpriteBindings;
    std::vector<std::string> pcFontBindings;
    std::string pcAssetsDiagnostic;
    std::string radioSpriteName(const std::string& station,bool vcs,bool preferRetail=false) const;
    void load(const CDtzArchive& archive, const std::vector<std::wstring>& looseCandidates);
    void loadPcAssets(bool vcs, const std::filesystem::path& artworkDirectory = {});
    void setPcMode(bool enabled);
};

struct CTextLayout {
    float horizontalScale=1.0f,lineSpacing=1.0f,fixedAdvance=0;
    bool rightAligned=false,justify=false;
    float rasterScaleX=1.0f,rasterScaleY=1.0f;
    bool insetTextureCoordinates=true;
    float cursorAdvanceQuantum=0;
    bool breakLongWords=true;
    const CPcHelpBindings* pcHelpBindings=nullptr;
    bool vcsBigMessageRed=false;
};
std::string ExpandRetailControlText(const std::string& text);
ImVec2 revcsMeasureText(const CRetailHudAssets* assets,const char* text,
    float height,float wrapWidth=0,const char* fontName="gametext",const CTextLayout* layout=nullptr);
void revcsDrawText(ImDrawList* draw,const CRetailHudAssets* assets,ImVec2 position,
    ImU32 colour,const char* text,float height,float wrapWidth=0,const char* fontName="gametext",bool centered=false,
    const CTextLayout* layout=nullptr);
// # Native 480 x 272 script text geometry, shared by the renderer and asset checks.
struct CScriptGlyph {
    CRetailFontGlyph glyph;
    uint16_t code=0;
    bool special=false;
    ImVec2 position{},size{};
    ImU32 color=IM_COL32_WHITE;
    bool unicodeFallback=false;
};
struct CScriptTextLayout {
    std::vector<CScriptGlyph> glyphs;
    std::vector<int32_t> lineWidths;
    int32_t lineHeight=0,originX=0,originY=0;
};
struct COpticQuad {
    std::string texture;
    std::array<ImVec2,4> corners,uv; // Clockwise: top left, top right, bottom right, bottom left.
};
std::vector<COpticQuad> ManualAimOverlay(int32_t weapon,int32_t mode,bool widescreen);
ImU32 TargetHealthColor(float health,float maximumHealth);
ImU32 TargetIndicatorColor(bool vcs,bool character,float healthRatio);
std::vector<COpticQuad> TargetIndicatorQuads(ImVec2 center,float depth,float aspect);
struct CTargetIndicator {
    CVector origin{},position{};
    float health=0,maximumHealth=0;
    bool character=false,positionValid=false;
};
bool ResolveTargetIndicator(const CGame& runtime,
    const std::vector<CTrafficActor>& pedestrians,CTargetIndicator& indicator);
void VcsDrawTargetIndicator(ImDrawList* draw,ImTextureID texture,ImTextureID firearmSight,
    const CGame& runtime,const std::vector<CTrafficActor>& pedestrians,
    const CCamera& camera,ImVec2 displaySize,float nearClip=.1f);
std::string OnscreenTimerText(int32_t milliseconds);
std::string OnscreenCounterText(int32_t value,int32_t maximum,bool money);
bool HudObjectVisible(CScriptWorld& mission,int16_t object,float meterValue=0);
std::u16string MissionAreaName(const CScriptWorld& mission);
void VcsDrawVcsAreaCaption(ImDrawList* draw,const CRetailHudAssets* assets,
    const CScriptWorld& mission,ImVec2 displaySize);
void VcsDrawVcsVehicleCaption(ImDrawList* draw,const CRetailHudAssets* assets,
    const CScriptWorld& mission,ImVec2 displaySize);
bool PrepareNativeCredits(const CGxtFile& gxt,const CRetailHudAssets& assets,
    int32_t group,std::vector<CScriptWorld::CreditsLine>& lines,std::string& error,bool vcs=true);
CScriptTextLayout LayoutNativeCreditLine(const CRetailFont& font,
    const CScriptWorld::CreditsLine& line,uint32_t scroll,bool vcs=true);
int CompletionStage(const CScriptWorld& mission);
CScriptTextLayout LayoutScriptText(const CRetailFont& font,
    const std::u16string& text,float scale,bool widescreen,bool proportional,int32_t x,int32_t y,
    const ImVec4& clip,int32_t alignment,ImU32 color,bool correctRightEdge=false,bool wordWrap=true,
    bool preciseGlyphGeometry=false);
void VcsDrawMissionPresentation(ImDrawList* draw,const CRetailHudAssets* assets,
    CScriptWorld& mission,ImVec2 displaySize,const CCamera* camera=nullptr,
    const CGame* runtime=nullptr,bool vcs=true);

enum class eRadarLayer { Areas, Markers };
using RadarOverlay = void (*)(ImDrawList* draw,ImVec2 center,ImVec2 radius,
    const CVector& origin,float cameraYaw,float range,bool invertedMap,eRadarLayer layer);

void VcsDrawPauseMap(ImDrawList* draw,CGame& runtime,
    const CPathFind& paths,
    const CVector& player,float heading,bool vcs,
    const CRetailHudAssets* retailHud,CScriptWorld* mission,bool invertedMap,
    ImVec2 first,ImVec2 last,bool showPlayer,bool allowPointer,bool authorBounds=false);

void VcsDrawRestartTitle(ImDrawList* draw,const CRetailHudAssets* assets,
    ImVec2 display,bool vcs,bool arrested,const std::string& localizedTitle);
void revcsDrawHud(CGame& runtime,const CPathFind& paths,
    const std::vector<CTrafficActor>& pedestrians,
    const CVector& player,float heading,float cameraYaw,bool vcs,bool debugMenuOpen,bool cutsceneActive,
    const CRetailHudAssets* retailHud = nullptr,
    CScriptWorld* mission = nullptr,
    const CCamera* camera = nullptr, float cinematicViewportTop = 0.0f,
    bool invertedMap = false, RadarOverlay radarOverlay = nullptr,
    const CPcHelpBindings* helpBindings = nullptr,int activeMission = -1,bool psp = false,
    eWeaponIconColor weaponIconColor = eWeaponIconColor::Original, bool betaFeatures = false);

ImTextureID RetailSpriteTexture(const CRetailHudAssets* assets,const std::string& name);

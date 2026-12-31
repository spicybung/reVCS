// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

struct CDtz2dfxPreviewLight {
    const CDtz2dfxEffect* effect = nullptr;
    const CDtz2dfxWorldInstance* worldInstance = nullptr;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

static bool dtz2dfxPreviewLightSelected(const CDtz2dfxPreviewLight& preview) {
    if (gSelectedKind == eTreeKind::DtzLeeds2dfxWorld) {
        return preview.worldInstance != nullptr && gSelectedIndex == int(preview.worldInstance->index);
    }
    if (gSelectedKind == eTreeKind::DtzLeeds2dfx) {
        return preview.effect != nullptr && gSelectedIndex == int(preview.effect->index);
    }
    return false;
}

static std::vector<CDtz2dfxPreviewLight> buildDtz2dfxPreviewLights() {
    const auto& effects = gDtzArchive.leeds2dfxEffects();
    const auto& worldInstances = gDtzArchive.leeds2dfxWorldInstances();

    std::vector<CDtz2dfxPreviewLight> worldLights;
    worldLights.reserve(worldInstances.size());
    for (const auto& instance : worldInstances) {
        if (!instance.valid || instance.effectIndex >= effects.size()) continue;
        const auto& effect = effects[instance.effectIndex];
        if (!effect.valid || !effect.isLight) continue;

        CDtz2dfxPreviewLight preview;
        preview.effect = &effect;
        preview.worldInstance = &instance;
        preview.x = instance.worldX;
        preview.y = instance.worldY;
        preview.z = instance.worldZ;
        worldLights.push_back(preview);
    }
    if (!worldLights.empty() || !worldInstances.empty()) return worldLights;

    std::map<int32_t, std::vector<const CDtz2dfxEffect*>> groups;
    for (const auto& effect : effects) {
        if (!effect.valid || !effect.isLight) continue;
        int32_t groupKey = effect.hasModelAssociation ? effect.modelIndex : -1;
        groups[groupKey].push_back(&effect);
    }

    struct GroupLayout {
        int32_t key = -1;
        std::vector<const CDtz2dfxEffect*> effects;
        float centerX = 0.0f;
        float centerY = 0.0f;
        float centerZ = 0.0f;
        float span = 1.0f;
    };

    std::vector<GroupLayout> layouts;
    layouts.reserve(groups.size());
    float maximumGroupSpan = 1.0f;
    for (const auto& pair : groups) {
        GroupLayout layout;
        layout.key = pair.first;
        layout.effects = pair.second;

        bool haveBounds = false;
        float minX = 0.0f, minY = 0.0f, minZ = 0.0f;
        float maxX = 0.0f, maxY = 0.0f, maxZ = 0.0f;
        for (const CDtz2dfxEffect* effect : layout.effects) {
            if (!haveBounds) {
                minX = maxX = effect->localX;
                minY = maxY = effect->localY;
                minZ = maxZ = effect->localZ;
                haveBounds = true;
            } else {
                minX = std::min(minX, effect->localX);
                minY = std::min(minY, effect->localY);
                minZ = std::min(minZ, effect->localZ);
                maxX = std::max(maxX, effect->localX);
                maxY = std::max(maxY, effect->localY);
                maxZ = std::max(maxZ, effect->localZ);
            }
        }
        layout.centerX = (minX + maxX) * 0.5f;
        layout.centerY = (minY + maxY) * 0.5f;
        layout.centerZ = (minZ + maxZ) * 0.5f;
        layout.span = std::max(1.0f, std::max(maxX - minX, std::max(maxY - minY, maxZ - minZ)));
        maximumGroupSpan = std::max(maximumGroupSpan, layout.span);
        layouts.push_back(std::move(layout));
    }

    std::vector<CDtz2dfxPreviewLight> previewLights;
    size_t totalLights = 0;
    for (const GroupLayout& layout : layouts) totalLights += layout.effects.size();
    previewLights.reserve(totalLights);
    if (layouts.empty()) return previewLights;

    int columns = std::max(1, int(std::ceil(std::sqrt(double(layouts.size())))));
    int rows = std::max(1, int((layouts.size() + size_t(columns) - 1u) / size_t(columns)));
    float spacing = std::max(6.0f, maximumGroupSpan * 1.55f + 2.0f);

    for (size_t groupIndex = 0; groupIndex < layouts.size(); ++groupIndex) {
        const GroupLayout& layout = layouts[groupIndex];
        int column = int(groupIndex % size_t(columns));
        int row = int(groupIndex / size_t(columns));
        float groupX = (float(column) - float(columns - 1) * 0.5f) * spacing;
        float groupY = (float(rows - 1) * 0.5f - float(row)) * spacing;

        for (const CDtz2dfxEffect* effect : layout.effects) {
            CDtz2dfxPreviewLight preview;
            preview.effect = effect;
            preview.x = effect->localX - layout.centerX + groupX;
            preview.y = effect->localY - layout.centerY + groupY;
            preview.z = effect->localZ - layout.centerZ;
            previewLights.push_back(preview);
        }
    }

    return previewLights;
}

static bool LampCamera(float* view,float* projection) {
    const float scale=std::hypot(view[0],view[1],view[2]);
    if(!std::isfinite(scale)||scale<1.e-8f)return false;
    for(int column=0;column<4;++column)
        for(int row=0;row<3;++row)view[4*column+row]/=scale;
    projection[14]/=scale;
    return true;
}

// # At city scale the native lamp ranges are shorter than the camera height. # Draw their active positions in one depth-tested batch on the overview.
static void drawVcsMapLamps(const CMapLights& lights,const CC2dLightClock& clock,
        const CViewFrustum& frustum,const float* view,float pixelsPerUnit) {
    if(!(pixelsPerUnit>0))return;
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_TEXTURE_2D);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE);
    glShadeModel(GL_SMOOTH);
    glBegin(GL_TRIANGLES);
    for(const auto& source:lights.sources) {
        if(!source.valid||!source.nativeProcessLights||source.effectIndex>=lights.leeds2dfxEffects().size())continue;
        const auto& effect=lights.leeds2dfxEffects()[source.effectIndex];
        if(!effect.valid||!effect.isLight||effect.coronaSize<=0||effect.coronaFarClip<=0)continue;
        const auto active=C2dLightActivation(effect,source.lightPhase,clock);
        if(!active.lit||active.controlsEntityVisibility||!C2dSourceVisible(source,lights.nativeWorld()))continue;
        CVector point;
        if(!C2dResolveLightPosition(effect,source,lights.nativeWorld(),point,clock))continue;
        const float depth=-(view[2]*point.x+view[6]*point.y+view[10]*point.z+view[14]);
        const float fade=std::clamp((depth/effect.coronaFarClip-.75f)*4.f,0.f,1.f);
        if(!(fade>0))continue;
        const float radius=1.65f*depth/pixelsPerUnit;
        const std::array<double,3> center{point.x,point.y,point.z};
        if(!frustum.visibleWorld({center,center,true},radius))continue;
        constexpr float corners[5][2]={{1,0},{0,1},{-1,0},{0,-1},{1,0}};
        for(int edge=0;edge<4;++edge) {
            glColor4ub(effect.red,effect.green,effect.blue,uint8_t(210*fade));
            glVertex3f(point.x,point.y,point.z);
            glColor4ub(effect.red,effect.green,effect.blue,0);
            for(int i=edge;i<=edge+1;++i) {
                const float x=corners[i][0]*radius,y=corners[i][1]*radius;
                glVertex3f(point.x+view[0]*x+view[1]*y,point.y+view[4]*x+view[5]*y,
                    point.z+view[8]*x+view[9]*y);
            }
        }
    }
    glEnd();
}

static void drawVcsNativeC2dCoronas(const CMapLights& lights,const CC2dLightClock& clock,
        const CViewFrustum& frustum,bool onlyPropSprites) {
    const bool softWorldGlow=AeroUltraLowWorldGlow(gAeroEnabled,gAeroQuality,false);
    if(!DrawFlags.effects||(!gActive&&!lights.viewer))return;
    static CC2dLightFrame frame;
    static std::map<std::string,GLuint> textures;
    static std::map<std::string,RgbaImage> mapSprites;
    static HGLRC textureContext=nullptr;
    static uint64_t generation=UINT64_MAX,revision=UINT64_MAX;
    static uint32_t lastLevel=UINT32_MAX;
    static bool viewer=false;
    const auto context=wglGetCurrentContext();
    if(!context)return;
    const uint64_t assets=lights.viewer?gDtzWorldTextureGeneration:gHudAssets.generation;
    const uint64_t currentRevision=lights.viewer?gDtzArchive.contentRevision():0;
    if(textureContext!=context||generation!=assets||revision!=currentRevision||viewer!=lights.viewer||
       lastLevel!=lights.level) {
        if(textureContext==context)
            for(const auto& texture:textures)glDeleteTextures(1,&texture.second);
        textures.clear();
        mapSprites.clear();
        frame={};
        textureContext=context;
        generation=assets;
        revision=currentRevision;
        viewer=lights.viewer;
        lastLevel=lights.level;
        if(viewer) {
            std::set<std::string> names{"walk_dont"};
            for(int type=0;type<9;++type)names.insert(CoronaTextureName(type));
            for(const auto& effect:lights.leeds2dfxEffects())
                if(effect.valid&&effect.isLight&&!effect.coronaTextureName.empty())names.insert(effect.coronaTextureName);
            for(auto& sprite:VcsFindNativeTextures(gDtzArchive.unpackedBytes(),clock.vcs,names))
                mapSprites.emplace(sprite.name,std::move(sprite.image));
        }
    }
    GLfloat view[16],projection[16];GLint viewport[4];
    glGetFloatv(GL_MODELVIEW_MATRIX,view);glGetFloatv(GL_PROJECTION_MATRIX,projection);
    glGetIntegerv(GL_VIEWPORT,viewport);
    if(viewer&&!LampCamera(view,projection))return;
    const CVector eye{
        -(view[0]*view[12]+view[1]*view[13]+view[2]*view[14]),
        -(view[4]*view[12]+view[5]*view[13]+view[6]*view[14]),
        -(view[8]*view[12]+view[9]*view[13]+view[10]*view[14])};
    const auto& world = gMissionEnvironment;
    if(viewer&&!frame.initialized)frame.initialized=true;
    if (!onlyPropSprites) VcsUpdateC2dLights(frame, lights.leeds2dfxEffects(), lights.sources,
        gDtzArchive.nativeWorld(), eye, clock, gStoriesSky.state().spriteSize,
        [&](const CVector& point, float radius) {
            if(viewer) {
                const std::array<double,3> center{point.x,point.y,point.z};
                return frustum.visibleWorld({center,center,true},radius);
            }
            return !world.sphereOnScreen || world.sphereOnScreen({point.x, point.y, point.z}, radius);
        }, [&](const CVector& point, const CVector& camera) {
            return TraceNativeBuildings(gDtzArchive.nativeWorld(), point, camera) >= .999f;
        }, gActive&&gAeroEnabled&&gAeroQuality>=2&&!gAeroSceneLights.empty()?&gAeroSceneLights:nullptr);
    frame.vcs = clock.vcs;
    frame.propSprites.clear();
    if(!gActive) {
        ForEachAeroTrafficLight(lights,clock,eye,gStoriesSky.state().windStrength,false,
            [&](const CC2dPointLight& signal) {
                CC2dCorona bulb;
                bulb.identity=frame.propSprites.size()+1;
                bulb.position=signal.position;
                bulb.radius=.20f;
                bulb.farClip=88.f;
                bulb.texture="coronastar";
                bulb.alpha=255;
                for(size_t i=0;i<3;++i)bulb.color[i]=uint8_t(255*signal.color[i]);
                frame.propSprites.push_back(std::move(bulb));
            });
    }
    stopStoriesShaderProgram();
    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT | GL_DEPTH_BUFFER_BIT | GL_TEXTURE_BIT | GL_LIGHTING_BIT);
    glDisable(GL_LIGHTING); glDisable(GL_ALPHA_TEST); glDisable(GL_FOG); glDisable(GL_CULL_FACE);
    if(viewer&&pglActiveTexture)pglActiveTexture(GL_TEXTURE0);
    if(softWorldGlow||viewer)glShadeModel(GL_SMOOTH);
    glDepthMask(GL_FALSE); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE);
    glMatrixMode(GL_TEXTURE);glPushMatrix();glLoadIdentity();glMatrixMode(GL_MODELVIEW);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    const auto textureFor = [&](const std::string& name) -> GLuint {
        if(const auto enhanced=gStoriesSky.improvedLightingTexture(name))return enhanced;
        const auto existing = textures.find(name);
        if (existing != textures.end()) return existing->second;
        const RgbaImage* raster=nullptr;
        if(viewer) {
            const auto sprite=mapSprites.find(name);
            if(sprite==mapSprites.end())return 0;
            raster=&sprite->second;
        } else {
            const auto sprite=gHudAssets.sprites.find(name);
            if(sprite==gHudAssets.sprites.end()||!sprite->second)return 0;
            raster=sprite->second.get();
        }
        const auto& image=*raster;
        if (image.width <= 0 || image.height <= 0 || image.rgba.size() != size_t(image.width)*image.height*4) return 0;
        GLuint texture = 0; glGenTextures(1, &texture);
        if (!texture) return 0;
        GLint alignment = 4; glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
        UploadRgbaTexture(image);
        glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
        textures.emplace(name, texture);
        return texture;
    };
    if(viewer&&!gPlayerCameraEnabled)
        drawVcsMapLamps(lights,clock,frustum,view,.5f*viewport[3]*std::abs(projection[5]));
    ForEachC2dCoronaSprite(frame, view, projection, viewport[3], [&](const CC2dCoronaSprite& sprite) {
        const auto& sky=gStoriesSky.state();
        const float depth=-(view[2]*sprite.position.x+view[6]*sprite.position.y+view[10]*sprite.position.z+view[14]);
        const float haze=std::clamp((depth-sky.worldFogStart)/std::max(1.f,sky.worldFarClip-sky.worldFogStart),0.f,1.f);
        const float brightness=std::clamp(sky.spriteBrightness,.15f,1.8f);
        const float alpha=sprite.alpha*(1.f);
        if(alpha<=0||!(sprite.color[0]>0||sprite.color[1]>0||sprite.color[2]>0))return;
        if (sprite.depthTest) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
        const bool improvedTexture=gStoriesSky.improvedLightingTexture(sprite.texture)!=0;
        const GLuint texture=(!softWorldGlow||improvedTexture)?textureFor(sprite.texture):0;
        if(C2dUseSoftGlow(sprite,texture!=0,softWorldGlow||viewer)) {
            glShadeModel(GL_SMOOTH);
            const float radius=std::abs(sprite.radius)*1.4f;
            VcsDrawSoftCoronaGlow({sprite.position.x,sprite.position.y,sprite.position.z},
                {view[0],view[4],view[8]},{view[1],view[5],view[9]},
                radius,radius,sprite.color,alpha*.6f);
            return;
        }
        if(softWorldGlow&&!texture&&sprite.flareGhost)return;
        if (texture) {glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, texture);}
        else glDisable(GL_TEXTURE_2D);
        if(gAeroEnabled&&texture) {
            glBlendFunc(GL_SRC_ALPHA,GL_ONE);
            glColor4f(sprite.color[0],sprite.color[1],sprite.color[2],std::min(1.f,alpha));
        } else {
            glBlendFunc(GL_ONE,GL_ONE);
            glColor4f(sprite.color[0]*alpha,sprite.color[1]*alpha,sprite.color[2]*alpha,1);
        }
        if (texture) {
            glBegin(GL_QUADS);
            for (const auto& corner : std::array<std::array<float,2>,4>{{{-1,-1},{1,-1},{1,1},{-1,1}}}) {
                const float x=sprite.radius*(corner[0]*std::cos(sprite.rotation)-corner[1]*std::sin(sprite.rotation));
                const float y=sprite.radius*(corner[0]*std::sin(sprite.rotation)+corner[1]*std::cos(sprite.rotation));
                glTexCoord2f((corner[0]+1)*.5f, (1-corner[1])*.5f);
                glVertex3f(sprite.position.x+view[0]*x+view[1]*y,
                    sprite.position.y+view[4]*x+view[5]*y, sprite.position.z+view[8]*x+view[9]*y);
            }
            glEnd();
        }
    },gStoriesSky.previousNativeWeather()==3u?1.0f:0.0f,onlyPropSprites);
    glMatrixMode(GL_TEXTURE);glPopMatrix();glMatrixMode(GL_MODELVIEW);
    glPopAttrib();
}


static bool ShowMapModel(const CArchiveBrowser& area, const CWorldPlacement& placement, const CWorldMesh* mesh) {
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

static void drawDtzLeeds2dfxPreviewOpenGl(HWND hwnd, HDC dc, RECT rc) {
    gCrashStage.store("Rendering DTZ world", std::memory_order_relaxed);
    synchronizeVcsNativeScenery();
    std::vector<const CArchiveBrowser*> areaBrowsers(gAreaArchives.size(),nullptr);
    size_t loadedAreas = 0;
    for (size_t i = 0; i < areaBrowsers.size(); ++i) {
        areaBrowsers[i] = loadedDtzAreaBrowser(i);
        if (areaBrowsers[i]) ++loadedAreas;
    }
    const bool nativeView = gCollisionWireframeEnabled || gOpenGlShowBounds || gNativePathsVisible ||
        gDebugBoundingSpheres || gDebugRoadProbes || gActive;
    const bool showEffects=gOpenGlShow2dfxLights&&DrawFlags.effects;
    if (!showEffects && loadedAreas == 0 && !nativeView) {
        HBRUSH brush = CreateSolidBrush(RGB(181, 221, 242));
        FillRect(dc, &rc, brush);
        DeleteObject(brush);
        std::wstring text = L"Enable 2D Effects in View > View options.";
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(18, 34, 50));
        TextOutW(dc, rc.left + 12, rc.top + 12, text.c_str(), int(text.size()));
        return;
    }
    const auto renderFocus=WorldRenderFocus();
    std::vector<CDtz2dfxPreviewLight> lights;
    if (showEffects && !gActive)
        lights = buildDtz2dfxPreviewLights();
    if (nativeView && !lights.empty() && lights.front().worldInstance == nullptr) lights.clear();
    const auto previewEmitters=showEffects&&!gActive?
        buildVcsWorldParticleEmitters():std::vector<CEffect>{};
    const bool hasParticleEmitters=showEffects&&
        (gActive?!gRuntime.worldEffects.empty():!previewEmitters.empty());
    if (lights.empty() && !hasParticleEmitters && loadedAreas == 0 && !nativeView) {
        HBRUSH brush = CreateSolidBrush(RGB(181, 221, 242));
        FillRect(dc, &rc, brush);
        DeleteObject(brush);
        std::wstring text = L"No effect lights were found in GAME.DTZ.";
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(18, 34, 50));
        TextOutW(dc, rc.left + 12, rc.top + 12, text.c_str(), int(text.size()));
        return;
    }

    if (!gOpenGlReady && !initializeOpenGlPreview(hwnd)) {
        FillRect(dc, &rc, reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1));
        std::wstring title = L"Could not start the world-effects preview.";
        TextOutW(dc, rc.left + 8, rc.top + 8, title.c_str(), int(title.size()));
        return;
    }
    if (!wglMakeCurrent(dc, gOpenGlContext)) {
        FillRect(dc, &rc, reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1));
        std::wstring title = L"Could not activate the world-effects preview.";
        TextOutW(dc, rc.left + 8, rc.top + 8, title.c_str(), int(title.size()));
        return;
    }

    int width = std::max<int>(1, int(rc.right - rc.left));
    int height = std::max<int>(1, int(rc.bottom - rc.top));
    if(DebugFreeCamera())UpdateDebugCamera(gCamera);
    else syncVcsCutsceneView();
    restoreVcsDx11WorldState();
    glViewport(0, 0, width, height);
    setStoriesViewportClearColor();
    glDisable(GL_SCISSOR_TEST);
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    const auto gameView=GameView(width,height);
    glViewport(gameView.x,gameView.openGlY(height),gameView.width,gameView.height);
    if(gFrameStageTraceEnabled) {
        gFrameTraceStages.graphicsAvailable=true;
        gFrameTraceStages.backend=VcsDx::direct3D11() ? "d3d11" : VcsDx::active() ? "d3d9" : "opengl";
        gFrameTraceStages.consoleProfile=gStoriesConsoleProfile;
        gFrameTraceStages.renderMode=int(gOpenGlRenderMode);
        gFrameTraceStages.aeroEnabled=gAeroEnabled;
        gFrameTraceStages.frameBudgetMilliseconds=ViewportFrameSeconds()*1000.0;
        gFrameTraceStages.shaderMode=gNeoEnabled?"neo":gAeroEnabled?"aero":
            gStoriesConsoleProfile==3?"psp":"ps2";
        gFrameTraceStages.viewportWidth=gameView.width;
        gFrameTraceStages.viewportHeight=gameView.height;
        if(!VcsDx::active()&&wglGetCurrentContext()) {
            const auto glText=[](GLenum name) {
                const auto* value=glGetString(name);
                return value?std::string(reinterpret_cast<const char*>(value)):std::string();
            };
            gFrameTraceStages.glVendor=glText(GL_VENDOR);
            gFrameTraceStages.glRenderer=glText(GL_RENDERER);
            gFrameTraceStages.glVersion=glText(GL_VERSION);
        }
    }
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);

    double aspect = gameView.aspect();
    double projectionFieldOfView = 0;
    if (!GameProjectionFieldOfView(aspect,projectionFieldOfView)) return;
    const double farClip=gStoriesSky.liveOverrides().enabled?
        double(gStoriesSky.state().worldFarClip):1000.0;
    setPerspectiveProjection(projectionFieldOfView, aspect,
        GameProjectionNearClip(.03),farClip);

    bool haveBounds = false;
    float minX = 0.0f, minY = 0.0f, minZ = 0.0f;
    float maxX = 0.0f, maxY = 0.0f, maxZ = 0.0f;
    const bool needArchiveBounds=!gPlayerCameraEnabled&&!gArchiveViewFocusActive;
    // # The decoded placements define the world preview's camera framing.
    for (const CArchiveBrowser* browser : areaBrowsers) {
        if (!needArchiveBounds) break;
        if (!browser) continue;
        for (const auto& placement : browser->placements()) {
            const float radius = std::isfinite(placement.boundRadius)
                ? std::clamp(placement.boundRadius, 0.0f, 500.0f) : 0.0f;
            if (!std::isfinite(placement.x) || !std::isfinite(placement.y) ||
                !std::isfinite(placement.z)) continue;
            if (!haveBounds) {
                minX = maxX = placement.x;
                minY = maxY = placement.y;
                minZ = maxZ = placement.z;
                haveBounds = true;
            }
            minX = std::min(minX, placement.x - radius); maxX = std::max(maxX, placement.x + radius);
            minY = std::min(minY, placement.y - radius); maxY = std::max(maxY, placement.y + radius);
            minZ = std::min(minZ, placement.z - radius); maxZ = std::max(maxZ, placement.z + radius);
        }
    }

    // # Lights can extend far beyond the actual map. Use them only when there are no placed meshes to frame.
    if (!haveBounds && needArchiveBounds) for (const auto& light : lights) {
        if (!std::isfinite(light.x) || !std::isfinite(light.y) || !std::isfinite(light.z)) continue;
        if (!haveBounds) {
            minX = maxX = light.x;
            minY = maxY = light.y;
            minZ = maxZ = light.z;
            haveBounds = true;
        } else {
            minX = std::min(minX, light.x); maxX = std::max(maxX, light.x);
            minY = std::min(minY, light.y); maxY = std::max(maxY, light.y);
            minZ = std::min(minZ, light.z); maxZ = std::max(maxZ, light.z);
        }
    }

    if (nativeView && needArchiveBounds && !haveBounds) {
        for (const auto& node : gDtzArchive.nativeWorld().paths.nodes) {
            const auto& point = node.position;
            if (!haveBounds) {
                minX = maxX = point.x; minY = maxY = point.y; minZ = maxZ = point.z;
                haveBounds = true;
            } else {
                minX = std::min(minX, point.x); maxX = std::max(maxX, point.x);
                minY = std::min(minY, point.y); maxY = std::max(maxY, point.y);
                minZ = std::min(minZ, point.z); maxZ = std::max(maxZ, point.z);
            }
        }
    }

    if (gPlayerCameraEnabled) {
        minX=gPlayerWorldX-200.0f;maxX=gPlayerWorldX+200.0f;
        minY=gPlayerWorldY-200.0f;maxY=gPlayerWorldY+200.0f;
        minZ=gPlayerWorldZ-25.0f;maxZ=gPlayerWorldZ+25.0f;
        haveBounds=true;
    }

    float centerX = (minX + maxX) * 0.5f;
    float centerY = (minY + maxY) * 0.5f;
    float centerZ = (minZ + maxZ) * 0.5f;
    float spanX = std::max(0.001f, maxX - minX);
    float spanY = std::max(0.001f, maxY - minY);
    float spanZ = std::max(0.001f, maxZ - minZ);
    float largestSpan = std::max(spanX, std::max(spanY, spanZ));
    if(gArchiveViewFocusActive&&!gPlayerCameraEnabled) {
        centerX=gArchiveViewFocusX;centerY=gArchiveViewFocusY;centerZ=gArchiveViewFocusZ;
        largestSpan=std::max(1.0f,gArchiveViewFocusSpan);
    }
    float modelScale = 3.6f / std::max(1.0f, largestSpan);
    const bool worldPositioned = !lights.empty() && lights.front().worldInstance != nullptr;
    const float minimumVisibleRadius = gActive ? 0.025f : 0.06f;
    const int coronaSegments = lights.size() > 1500u ? 12 : (lights.size() > 500u ? 16 : 24);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    if (gPlayerCameraEnabled) {
        applyVcsPlayerView();
    } else {
        glTranslatef(gModelPanX, gModelPanY, -gModelDistance);
        glMultModelQuat(gModelViewRotation);
        glScalef(modelScale, modelScale, modelScale);
        glTranslatef(-centerX, -centerY, -centerZ);
    }

    glGetFloatv(GL_MODELVIEW_MATRIX,gStoriesView);
    const CDirectSceneCamera sceneCamera;
    drawStoriesViewportSky(100.0f);
    sceneCamera.restore();
    prepareVcsUnderwaterFrame();
    PoolSurface pools;
    const bool drawPools=DrawPoolsWithSea();

    const auto& fogState=gStoriesSky.state();
    gOpenGlRenderer.ConfigureWorldFog(gPlayerCameraEnabled&&gStoriesSky.hasNativeTimecycle()&&
        gOpenGlRenderMode==eOpenGlRenderMode::Stories,{fogState.fog.r,fogState.fog.g,fogState.fog.b},
        fogState.worldFogStart,fogState.worldFarClip);
    stopStoriesShaderProgram();
    setupFixedPipelineStoriesLighting(false);

    GLdouble areaModelView[16] = {}, areaProjection[16] = {};
    glGetDoublev(GL_MODELVIEW_MATRIX, areaModelView);
    glGetDoublev(GL_PROJECTION_MATRIX, areaProjection);
    GLint mapViewport[4]{};glGetIntegerv(GL_VIEWPORT,mapViewport);
    CViewFrustum areaFrustum;
    areaFrustum.set(areaProjection, areaModelView);
    const CViewerDetail mapDetail(areaProjection,areaModelView,mapViewport[2],mapViewport[3]);
    const bool mapOverview = !gFullMapDetail && !gActive &&
        !gPlayerCameraEnabled && !gArchiveViewFocusActive;
    const bool leanViewer = !gActive && !gFullMapDetail;
    const auto viewerEye = leanViewer ? ViewerEye(areaModelView) : std::array<double,3>{};
    if (leanViewer) areaViewerPlacements.resize(areaBrowsers.size());

    resetVcsWorldRenderResources();

    residentWorldTextures.beginFrame(gStoriesConsoleProfile==2,WorldAnisotropy());
    residentWorldIndexStore.beginFrame();
    bool rebuildWorldDetails = residentWorldDetailSources != areaBrowsers;
    if (!rebuildWorldDetails && residentWorldDetailPlan.sourceOffsets.size() == areaBrowsers.size() + 1u) {
        for (size_t index = 0; index < areaBrowsers.size(); ++index) {
            const size_t expected = areaBrowsers[index] ? areaBrowsers[index]->placements().size() : 0u;
            if (residentWorldDetailPlan.sourceOffsets[index + 1u] -
                residentWorldDetailPlan.sourceOffsets[index] != expected) {
                rebuildWorldDetails = true;
                break;
            }
        }
    } else rebuildWorldDetails = true;
    if (rebuildWorldDetails) {
        std::vector<CWorldDetailSource> detailSources;
        detailSources.reserve(areaBrowsers.size());
        for (const CArchiveBrowser* browser : areaBrowsers) {
            if (browser) detailSources.push_back({&browser->placements(), &browser->worldMeshes(),browser->hasAuthoredSectorLod()||browser->hasNativeScenery()});
            else detailSources.push_back({});
        }
        residentWorldDetailPlan.build(detailSources, gDtzArchive.unpackedBytes());
        residentWorldDetailSources = areaBrowsers;
    }
    const double retailWorldFarClip = (gStoriesSky.hasNativeTimecycle()||gStoriesSky.liveOverrides().enabled) &&
        std::isfinite(fogState.worldFarClip) ?
        std::clamp(double(fogState.worldFarClip), 100.0, farClip) : farClip;
    const double detailNearDistance = std::min(300.0, retailWorldFarClip * 0.45);
    const auto cameraEye=MapEye(areaModelView);
    const auto worldLightClock=WorldLightClock();
    const auto mapLights=MapLights(true);
    updateVcsPspLamps(mapLights,worldLightClock,cameraEye);
    auto aeroWorldMotion=WorldMotion(cameraEye);
    const auto heatHaze=WorldHeatHaze(aeroWorldMotion);
    const float nativeLodMultiplier = WorldModelLodMultiplier(cameraEye);
    if(gActive)gWorldLevel=IntroWorldLevel(gDtzArchive.nativeWorld().zones,cameraEye,
        IntroSceneAnchor(gDtzArchive.nativeWorld().zones,
                {gMissionEnvironment.x,gMissionEnvironment.y,gMissionEnvironment.z},gMissionEnvironment.introMissionProtected),
        gMissionEnvironment.introMissionProtected,gWorldLevel);
    const std::array<double,3> detailFocus{cameraEye.x,cameraEye.y,cameraEye.z};
    std::vector<uint8_t> areaVisibility(residentWorldDetailPlan.objects.size());
    std::vector<uint8_t> detailInCamera;
    if(gActive&&std::any_of(residentWorldDetailPlan.objects.begin(),residentWorldDetailPlan.objects.end(),
        [](const auto& object){return object.available&&!object.authoredSectorLod;}))
        detailInCamera.resize(areaVisibility.size(),1);
    std::vector<CWorldPlacementRange> drawRanges(areaBrowsers.size());
    for(size_t areaIndex = 0; areaIndex < areaBrowsers.size(); ++areaIndex) {
        const auto* browser = areaBrowsers[areaIndex];
        if (!browser || (gActive && !WorldSectorOwnerVisible(*browser,gWorldLevel))) continue;
        const auto sectors=gActive?IntroVisibleSectors(*browser,cameraEye,
                IntroSceneAnchor(gDtzArchive.nativeWorld().zones,
                {gMissionEnvironment.x,gMissionEnvironment.y,gMissionEnvironment.z},gMissionEnvironment.introMissionProtected),
                gMissionEnvironment.introMissionProtected,
                gMissionEnvironment.camera.active||gMissionEnvironment.cutscene.playing):
            browser->visibleSectors(false);
        auto range = browser->placementRange(sectors);
        if (leanViewer) {
            auto& index=areaViewerPlacements[areaIndex];
            index.update(*browser,gDtzWorldTextureGeneration);
            range=index.select(viewerEye,SIZE_MAX,gViewerCoarseLayers);
        }
        drawRanges[areaIndex] = range;
        const size_t offset = residentWorldDetailPlan.sourceOffsets[areaIndex];
        for(size_t position = 0; position < range.count; ++position) {
            const size_t index = range[position];
            const auto& placement = browser->placements()[index];
            areaVisibility[offset + index] = browser->placementVisible(placement,sectors,gActive?gRuntime.clockHour:gStoriesSky.time())&&
                (!gActive||browser->placementEnabled(placement,gRuntime.clockHour))&&
                (placement.nativeInstanceIndex==UINT32_MAX ||
                 (gActive ? CArchiveBrowser::nativePlacementVisible(placement,
                    std::hypot(placement.x-cameraEye.x,placement.y-cameraEye.y,placement.z-cameraEye.z),
                    uint8_t(gRuntime.visibleArea),nativeLodMultiplier) :
                    ViewerNativePlacementVisible(placement)));
            if(!detailInCamera.empty()&&areaVisibility[offset+index]) {
                const auto& object=residentWorldDetailPlan.objects[offset+index];
                if(object.available&&!object.authoredSectorLod) {
                    const auto* replacement=browser->placementModelSwap(index);
                    std::array<float,16> garageMatrix{};
                    const bool liveGarage=placement.nativeInstanceIndex==UINT32_MAX&&
                        revcsGarageMatrix(replacement?replacement->nativeModelInfoId:
                            object.nativeModelInfoId,placement.matrix,garageMatrix);
                    if(replacement||liveGarage) {
                        // # A live model swap or garage transform is checked using its actual draw geometry below, not a stale resident box.
                        detailInCamera[offset+index]=!liveGarage?
                            areaFrustum.visible(replacement->bounds,placement.matrix):true;
                    } else detailInCamera[offset+index]=areaFrustum.visibleWorld(object.bounds);
                }
            }
        }
    }
    const auto areaDetailSelection = leanViewer ? areaVisibility : residentWorldDetailPlan.select(
        detailFocus,
        detailNearDistance, retailWorldFarClip, areaVisibility);
    // # Reflections and shadows still need objects outside the main camera.
    const auto cameraDetailSelection=detailInCamera.empty()?std::vector<uint8_t>{}:
        residentWorldDetailPlan.select(detailFocus,detailNearDistance,retailWorldFarClip,
            areaVisibility,detailInCamera);
    const auto& drawDetailSelection=detailInCamera.empty()?areaDetailSelection:cameraDetailSelection;
    const CC2dWorldLightState worldLightState(gDtzArchive.leeds2dfxEffects(),mapLights.sources,worldLightClock);
    HdPalmGraphics::Frame palms(gHdPalms,gDtzArchive,areaFrustum,
        false,false,
        false,UltraVegetation());
    auto neon=WorldNeon(cameraEye);
    std::vector<std::array<std::vector<size_t>,4>> areaPasses(areaBrowsers.size());
    for (size_t areaIndex = 0; areaIndex < areaBrowsers.size(); ++areaIndex) {
        const auto* browser = areaBrowsers[areaIndex];
        if (!browser) continue;
        const size_t offset = residentWorldDetailPlan.sourceOffsets[areaIndex];
        const auto range = drawRanges[areaIndex];
        if(!range.count)continue;
        const auto* meshes=neon?&ResidentMeshes(browser):nullptr;
        const auto* materials=neon?&ResidentMaterials(browser):nullptr;
        for (size_t position = 0; position < range.count; ++position) {
            const size_t placementIndex = range[position];
            const size_t index = offset + placementIndex;
            if (index >= areaVisibility.size() || !areaVisibility[index] ||
                (gActive && (index >= drawDetailSelection.size() || !drawDetailSelection[index]))) continue;
            const auto& placement = browser->placements()[placementIndex];
            const auto* replacement=gActive?browser->placementModelSwap(placementIndex):nullptr;
            const int32_t lightModel=replacement?replacement->nativeModelInfoId:
                index<residentWorldDetailPlan.objects.size()?residentWorldDetailPlan.objects[index].nativeModelInfoId:-1;
            const auto lightState=worldLightState.object(lightModel,
                placement.nativePoolHeader,placement.nativePoolIndex);
            if(!gActive&&!mapLights.viewer&&placement.passName=="LIGHTS")continue;
            if(!lightState.placementVisible(placement.passName=="LIGHTS"))continue;
            if(DrawFlags.worldGeometry&&!replacement&&palms.replace(placement,lightModel))continue;
            // # A sign just outside the frustum can still light a visible wall.
            if(neon&&lightState.emissionEnabled()&&neon->nearby(placement)) {
                const auto found=meshes->find(CWorldFrameResources::meshKey(placement.sectorIndex,placement.resourceIndex));
                if(found!=meshes->end()&&found->second) {
                    const auto& mesh=replacement?*replacement:*found->second;
                    neon->add(placement,mesh,[&](uint32_t id)->const CDirectTextureResource* {
                        if(id==UINT32_MAX)return nullptr;
                        return NeonTexture(ResidentMaterial(*materials,id,placement,mesh));
                    });
                }
            }
            if (!gActive && index < residentWorldDetailPlan.objects.size()) {
                const auto& bounds = residentWorldDetailPlan.objects[index].bounds;
                if (!areaFrustum.visibleWorld(bounds)) continue;
                if (mapOverview && !mapDetail.visible(bounds,placement.passName)) continue;
            } else if (gActive && index < residentWorldDetailPlan.objects.size()) {
                const auto& object = residentWorldDetailPlan.objects[index];
                bool liveGarage = false;
                if (gActive && placement.nativeInstanceIndex == UINT32_MAX && object.available) {
                    std::array<float,16> garageMatrix{};
                    liveGarage = revcsGarageMatrix(
                        object.nativeModelInfoId, placement.matrix, garageMatrix);
                }
                if (!replacement && !liveGarage && object.available &&
                    !areaFrustum.visibleWorld(object.bounds, 2.0)) continue;
            }
            areaPasses[areaIndex][size_t(WorldPlacementPhase(placement))].push_back(placementIndex);
        }
    }
    updateVcsAeroLamps((gPlayerCameraEnabled||mapLights.viewer)?cameraEye:renderFocus,neon,mapLights,worldLightClock);
    if((!VcsDx::direct3D11()||gActive||gVehicleEnvironment.viewerOpen)&&
        ((gAeroEnabled&&gAeroQuality==4)||(gStoriesConsoleProfile!=0&&gStoriesConsoleProfile!=3)||gVehicleEnvironment.viewerOpen))
        captureVcsVehicleEnvironment(areaBrowsers,cameraEye,float(retailWorldFarClip),
            &residentWorldDetailPlan,&areaDetailSelection,false,&worldLightState);
    captureVcsSideMirrors(areaBrowsers,cameraEye,worldLightState);
    captureVcsWaterReflection(areaBrowsers,cameraEye,float(retailWorldFarClip),
        &residentWorldDetailPlan,&areaDetailSelection,&worldLightState);
    const auto shadowFocus=gPlayerCameraEnabled?renderFocus:CVector{centerX,centerY,centerZ};
    const float shadowRadius=gPlayerCameraEnabled?VcsAeroQuality(gAeroQuality).worldShadowRadius:largestSpan*.75f;
    prepareAero(shadowFocus.x,shadowFocus.y,shadowFocus.z,shadowRadius,[&]{
        drawAeroWorldCasters(areaBrowsers,(gActive||leanViewer)?&residentWorldDetailPlan:nullptr,
            (gActive||leanViewer)?&areaDetailSelection:nullptr,-1,&worldLightState,
            (gAeroQuality==4)?&aeroWorldMotion:nullptr,
            leanViewer?&drawRanges:nullptr);
    });
    if(VcsDx::direct3D11()) {
        sceneCamera.restore();
        restoreVcsDx11WorldState();
        glClear(GL_DEPTH_BUFFER_BIT|GL_STENCIL_BUFFER_BIT);
    }
    prepareVcsRayShadows(areaBrowsers,areaVisibility,areaDetailSelection,cameraEye,worldLightState);
    prepareVcsWindowsGeometryAo(areaBrowsers,areaVisibility,areaDetailSelection,
        cameraEye,worldLightState);
    size_t drawnAreaInstances = palms.visibleCount();
    size_t drawnAreaTriangles = palms.triangleCount();
    size_t drawnTexturedTriangles = drawnAreaTriangles;
    glDisable(GL_BLEND);
    // # Use the same no-cull policy as the standalone LVZ+IMG preview so mixed-winding retail strips do not disappear when you orbit the map.
    glDisable(GL_CULL_FACE);

    CWorldDrawVertices drawVertices;
    CWorldIndexBatches transientWorldIndices;
    CNativeUvCoordinates animatedCoordinates;
    const double uvSeconds = WorldUvSeconds();
    const auto drawAreaPass=[&](size_t areaIndex,int renderPhase) {
        const CArchiveBrowser* browser = areaBrowsers[areaIndex];
        if (!browser) return;

        const auto& meshByKey=ResidentMeshes(browser);
        const auto& boundTexturesByMaterial=ResidentMaterials(browser);
        const auto textureResourceForMaterial=[&](uint32_t materialId,
            const CWorldPlacement& placement,const CWorldMesh& mesh) {
            return ResidentMaterial(boundTexturesByMaterial,materialId,placement,mesh);
        };

        auto& fractionalAlphaByTexture = residentFractionalAlpha;
        auto materialNeedsFractionalAlpha = [&](const CDirectTextureResource* texture) -> bool {
            if (texture == nullptr) return false;
            const auto classified = fractionalAlphaByTexture.find(texture);
            if (classified != fractionalAlphaByTexture.end()) return classified->second;
            const auto& rgba = texture->rgba;
            return fractionalAlphaByTexture[texture] =
                WorldTextureUsesFractionalAlpha(rgba.data(),rgba.size());
        };

        // # Area/pass membership was resolved once for this frame, prior to environment capture and the shadow pass.

        if (renderPhase == 0) {
            glDisable(GL_BLEND);
            glDepthMask(GL_TRUE);
        } else if (renderPhase == 1) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);
        } else if (renderPhase == 2) {
            glDisable(GL_BLEND);
            glDisable(GL_ALPHA_TEST);
            glDepthMask(GL_TRUE);
        } else {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE);
            glDepthMask(GL_FALSE);
        }

        GLuint activeTexture = GLuint(-1);
        const CDirectTextureResource* activeTextureResource = nullptr;
        uint32_t activeMaterial = 0xFFFFFFFEu;
        uint32_t activePspStrip = UINT32_MAX;
        const float pspCameraFactor=gStoriesConsoleProfile==3?PspCameraLodFactor():0.0f;
        CWorldPassShader worldShader;
        glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);

        for (const size_t placementIndex : areaPasses[areaIndex][size_t(renderPhase)]) {
            const auto& placement=browser->placements()[placementIndex];
            const uint64_t key = (uint64_t(placement.sectorIndex) << 32) | placement.resourceIndex;
            const auto found = meshByKey.find(key);
            if (found == meshByKey.end() || found->second == nullptr) continue;

            const auto* replacement=gActive?browser->placementModelSwap(placementIndex):nullptr;
            const auto& sourceMesh = replacement?*replacement:*found->second;
            if (sourceMesh.vertices.empty() || sourceMesh.triangles.empty()) continue;
            if(!ShowMapModel(*browser,placement,&sourceMesh))continue;
            const auto objectLights=worldLightState.object(sourceMesh.nativeModelInfoId,
                placement.nativePoolHeader,placement.nativePoolIndex);
            std::array<float,16> garageMatrix{};
            const float* instanceMatrix=placement.matrix;
            if(gActive&&placement.nativeInstanceIndex==UINT32_MAX&&
                revcsGarageMatrix(sourceMesh.nativeModelInfoId,placement.matrix,garageMatrix))
                instanceMatrix=garageMatrix.data();
            if (!areaFrustum.visible(sourceMesh.bounds, instanceMatrix)) continue;
            float grassWeight=1.f;
            const auto& mesh=sourceMesh.forVegetationDraw(UltraVegetation(),placement,cameraEye,UltraVegetation()&&gAeroQuality==4,&grassWeight);
            const auto modelName=UltraVegetation()?browser->resourceDisplayName(sourceMesh.resourceIndex):std::string{};
            const auto surfaceOwner=SurfaceModelName(modelName);
            if(!DrawFlags.worldGeometry)continue;

            glPushMatrix();
            glMultMatrixf(instanceMatrix);
            const bool transformed=applyVcsWorldMeshEffect(mesh,instanceMatrix);
            CFrameTraceScope<> grassTimer(gFrameStageTraceEnabled&&mesh.grassTessellated,gFrameTraceStages.grassPreparation);
            drawVertices.prepare(mesh,&gMeshEffects,gAnimationTime,instanceMatrix,true,&aeroWorldMotion,grassWeight);
            grassTimer.finish();
            const bool canopyPass=VcsDx::direct3D11()&&UltraVegetation()&&gAeroQuality==4&&renderPhase!=3;
            const auto mask=canopyPass?WorldMask(mesh,modelName,palms.knownTree(mesh.nativeModelInfoId)||
                sourceMesh.roundedTrunk||surfaceOwner==eSurfaceOwner::Vegetation):eSolidModel::Other;
            const bool solidModel=mask!=eSolidModel::Other;
            if(solidModel)drawVertices.useTreeCutout(MaskReference(mask,placement,cameraEye));
            const bool movingWorldTransform=transformed||instanceMatrix!=placement.matrix;
            GLfloat temporalWorldView[16]{};
            if(UltraTemporalRecording&&(drawVertices.temporalMotion||movingWorldTransform))
                glGetFloatv(GL_MODELVIEW_MATRIX,temporalWorldView);
            CWorldTemporalDraw temporalWorld(drawVertices,
                TemporalObjectIdentity(&sourceMesh,&placement,0,false),temporalWorldView,movingWorldTransform);
            bindVcsWorldVertices(drawVertices);
            const bool pspMaterialStrips = gStoriesConsoleProfile == 3;
            const CWorldIndexBatches& batches = !replacement ?
                residentWorldIndexStore.get(mesh,pspMaterialStrips,transientWorldIndices) :
                (transientWorldIndices.build(mesh,pspMaterialStrips),transientWorldIndices);
            if (batches.indices.empty()) {
                glPopMatrix();
                continue;
            }
            const CGeometryAoWorker::Result* geometryAo=nullptr;
            if(renderPhase==0&&gWindowsGeometryAo.enabled&&pglClientActiveTexture) {
                const size_t global=residentWorldDetailPlan.sourceOffsets[areaIndex]+placementIndex;
                if(global<UINT32_MAX) {
                    const auto patch=gWindowsGeometryAo.patches.find(uint32_t(global));
                    const auto expected=gWindowsGeometryAo.targetKeys.find(uint32_t(global));
                    if(patch!=gWindowsGeometryAo.patches.end()&&expected!=gWindowsGeometryAo.targetKeys.end()&&
                        patch->second->generation==gWindowsGeometryAo.generation&&
                        patch->second->visibility.size()==mesh.vertices.size()&&
                        expected->second==GeometryAoPlacementKey(mesh,instanceMatrix,uint32_t(global)))
                        geometryAo=patch->second.get();
                }
            }
            if(geometryAo) {
                pglClientActiveTexture(GL_TEXTURE0+2);
                if(geometryAo) {
                    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
                    glTexCoordPointer(1,GL_FLOAT,0,geometryAo->visibility.data());
                } else glDisableClientState(GL_TEXTURE_COORD_ARRAY);
                pglClientActiveTexture(GL_TEXTURE0);
            }
            ++drawnAreaInstances;
            const bool nativeScenery=placement.nativeInstanceIndex!=UINT32_MAX;
            const bool compiledPs2=VcsPs2CompiledWorld(gStoriesConsoleProfile,nativeScenery,
                WorldUsesNativeAlpha());
            bool materialCutout=false;
            const bool originalDepth=drawVertices.temporalDepth;
            auto finishCanopy=[&]() {
                if(!materialCutout)return;
                glPopAttrib();
                drawVertices.treeCutout=false;
                drawVertices.temporalDepth=originalDepth;
                drawVertices.temporalAlphaReference=.08f;
                materialCutout=false;
            };
            if(solidModel)glPushAttrib(GL_POLYGON_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
            const unsigned alphaPassCount=solidModel||DebugAlphaDisabled()?1u:WorldAlphaPassCount(gStoriesConsoleProfile,
                unsigned(renderPhase),nativeScenery,WorldUsesNativeAlpha());
            bool ps2WorldMaterialBound = false;
            GLuint ps2WorldMaterialProgram = 0;
            for(unsigned alphaPass=0;alphaPass<alphaPassCount;++alphaPass) {
                bool alphaBound=false;
                bool poolMaterial=false;
                activeMaterial = 0xFFFFFFFEu;
                activeTexture = GLuint(-1);
                activeTextureResource = nullptr;
                activePspStrip = UINT32_MAX;

                for (const auto& range : batches.ranges) {
                    const uint32_t desiredMaterial = range.materialId;
                    GLuint textureHandle = activeTexture == GLuint(-1) ? 0 : activeTexture;
                    if (desiredMaterial != activeMaterial ||
                        (gStoriesConsoleProfile==3&&activePspStrip!=range.pspStripIndex)) {
                        finishCanopy();
                        activeMaterial = desiredMaterial;
                        activePspStrip=range.pspStripIndex;
                        activeTextureResource = desiredMaterial == 0xFFFFFFFFu
                            ? nullptr : textureResourceForMaterial(desiredMaterial, placement, mesh);
                        const auto materialMask=canopyPass&&!solidModel?
                            MaterialMask(*browser,activeTextureResource):mask;
                        const bool solid=materialMask!=eSolidModel::Other;
                        const int reference=solid?MaskReference(materialMask,placement,cameraEye):0;
                        if(solid&&!solidModel) {
                            if(alphaPass!=0) {
                                activeMaterial=0xFFFFFFFEu;
                                continue;
                            }
                            glPushAttrib(GL_POLYGON_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
                            drawVertices.useTreeCutout(reference);
                            materialCutout=true;
                        }
                        const bool treeMaterial=materialMask==eSolidModel::Tree||mesh.nativeVegetation||
                            palms.winterTree(mesh.nativeModelInfoId);
                        const auto* nativeMaterialTexture=activeTextureResource;
                        poolMaterial=drawPools&&!transformed&&nativeMaterialTexture&&
                            DecorativeWaterTexture(*nativeMaterialTexture,
                                WorldRasterHint(*browser,*nativeMaterialTexture));
                        textureHandle=uploadVcsWorldTexture(residentWorldTextures,*browser,activeTextureResource,false,&activeTextureResource);
                        activeTexture = textureHandle;
                        bindVcsWorldUvCoordinates(animatedCoordinates, &drawVertices.vertices->u,
                            drawVertices.count, sizeof(CWorldMeshVertex),
                            textureHandle ? activeTextureResource : nullptr, uvSeconds);
                        if (textureHandle != 0) {
                            glEnable(GL_TEXTURE_2D);
                            glBindTexture(GL_TEXTURE_2D, textureHandle);
                            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
                        } else {
                            glDisable(GL_TEXTURE_2D);
                        }
                        if(!compiledPs2) {
                            if(textureHandle!=0) {glEnable(GL_ALPHA_TEST);StoriesAlphaFunction(0.08f);}
                            else glDisable(GL_ALPHA_TEST);
                        }
                        const bool fractionalAlpha=nativeScenery?mesh.nativeAlphaBlend:
                            renderPhase==2&&textureHandle!=0&&materialNeedsFractionalAlpha(nativeMaterialTexture);
                        const bool vegetation=nativeScenery?mesh.nativeVegetation:
                            renderPhase==2&&textureHandle!=0&&!fractionalAlpha;
                        const bool normalScenery=(gStoriesConsoleProfile==2||
                            gStoriesConsoleProfile==3)&&nativeScenery&&mesh.nativeHasNormals;
                        worldShader.bind(textureHandle!=0,normalScenery?eShaderKind::Generic:
                            vegetation?eShaderKind::Vegetation:eShaderKind::World);
                        bindVcsPspTextureUniforms(textureHandle!=0);
                        bindVcsPspWorldStrip(mesh,activePspStrip,nativeScenery,pspCameraFactor);
                        if (!ps2WorldMaterialBound || ps2WorldMaterialProgram != gStoriesShaderProgram) {
                            worldShader.bindPs2Material(mesh,nativeScenery);
                            ps2WorldMaterialBound = true;
                            ps2WorldMaterialProgram = gStoriesShaderProgram;
                        }
                        if(VcsDx::active())
                            VcsDx::setPrelightScale(nativeScenery?255.0f/128.0f:1.0f);
                        if(gOpenGlRenderMode==eOpenGlRenderMode::Stories&&!VcsDx::active()&&
                            gStoriesShaderProgram&&pglGetUniformLocation&&pglUniform1f) {
                            const GLint scale=pglGetUniformLocation(gStoriesShaderProgram,"uPs2ColorScale");
                            if(scale>=0)pglUniform1f(scale,textureHandle!=0||nativeScenery?255.0f/128.0f:1.0f);
                        }
                        bindVcsAeroWorldMaterial(textureHandle,activeTextureResource,
                            objectLights.emissionEnabled(),renderPhase==0&&!vegetation&&!fractionalAlpha&&
                                (!nativeScenery||(!mesh.nativeAlphaTest&&!mesh.nativeAlphaBlend)),
                            nativeScenery||vegetation||sourceMesh.roundedTrunk||surfaceOwner!=eSurfaceOwner::Other,*browser,
                            (mesh.nativeVegetation||sourceMesh.roundedTrunk||surfaceOwner==eSurfaceOwner::Vegetation)&&!fractionalAlpha,mesh.hasPreparedGrass(desiredMaterial)||sourceMesh.roundedTrunk.get()==&mesh||
                                (sourceMesh.grassTerrain&&sourceMesh.grassTerrain->hasPreparedGrass(desiredMaterial)),
                            mesh.hasPreparedGrass(desiredMaterial),nativeMaterialTexture);
                        if(gAeroEnabled&&gStoriesShaderProgram&&pglGetUniformLocation&&pglUniform1i)
                            pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uGeometryAoEnabled"),geometryAo?1:0);
                        if(solid)bindVcsTreeCutout(textureHandle!=0,reference);
                        else if (compiledPs2) {
                            if (!alphaBound || VcsDx::active())
                                BindWorldAlphaPass(gStoriesConsoleProfile,unsigned(renderPhase),alphaPass);
                            alphaBound=true;
                        } else if (renderPhase == 2) {
                            if(alphaPassCount==2)bindVcsPspWorldAlphaPass(alphaPass);
                            else if (fractionalAlpha) {
                                if(nativeScenery&&mesh.nativeAlphaTest) {
                                    glEnable(GL_ALPHA_TEST);StoriesAlphaFunction(0.08f);
                                } else glDisable(GL_ALPHA_TEST);
                                glEnable(GL_BLEND);
                                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                                glDepthMask(nativeScenery&&mesh.nativeAlphaTest?GL_TRUE:GL_FALSE);
                            } else {
                                glDisable(GL_BLEND);
                                glDepthMask(GL_TRUE);
                                if (textureHandle != 0) {
                                    glEnable(GL_ALPHA_TEST);
                                    StoriesAlphaFunction(0.08f);
                                } else {
                                    glDisable(GL_ALPHA_TEST);
                                }
                            }
                        }

                        std::array<float,4> color{1.0f,1.0f,1.0f,1.0f};
                        if(textureHandle==0) {
                            const uint32_t seed=range.materialId==0xFFFFFFFFu?placement.resourceIndex:range.materialId;
                            const float tint=areaIndex==0?.07f:areaIndex==1?0.0f:.12f;
                            color={.32f+float((seed*37u+31u)&0x7Fu)/255.0f+tint,
                                .32f+float((seed*67u+91u)&0x7Fu)/255.0f+tint,
                                .32f+float((seed*97u+17u)&0x7Fu)/255.0f,1.0f};
                        }
                        bindVcsWorldColors(drawVertices,color,
                            gPrelightViewMode!=ePrelightViewMode::Off,
                            placement.nativeInstanceIndex!=UINT32_MAX);
                    }
                    if(textureHandle!=0)drawnTexturedTriangles+=range.triangleCount;
                    if(gFrameStageTraceEnabled&&range.indexCount)
                        gFrameTraceStages.worldDrawCommands+=1u+(range.indexCount-1u)/1048575u;
                    if(DebugRender.enabled&&DebugRender.cullingChanged)ApplyDebugCulling();
                    if(DebugAlphaDisabled())glDisable(GL_ALPHA_TEST);
                    if(poolMaterial&&DebugRender.enabled&&!DebugRender.water)continue;
                    if(poolMaterial)DrawPoolRange(pools,mesh,drawVertices.vertices,
                        instanceMatrix,alphaPass,batches,range);
                    else DrawPreparedWorldRange(batches,range);
                    drawnAreaTriangles+=range.triangleCount;
                }
            }
            finishCanopy();
            if(solidModel)glPopAttrib();
            if(gAeroEnabled&&gStoriesShaderProgram&&pglGetUniformLocation&&pglUniform1i)
                pglUniform1i(pglGetUniformLocation(gStoriesShaderProgram,"uGeometryAoEnabled"),0);
            if(geometryAo) {
                pglClientActiveTexture(GL_TEXTURE0+2);
                glDisableClientState(GL_TEXTURE_COORD_ARRAY);
                pglClientActiveTexture(GL_TEXTURE0);
            }
            glPopMatrix();
        }
        glPopClientAttrib();
        stopStoriesShaderProgram();
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glDisable(GL_ALPHA_TEST);
        glDisable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, 0);

    };
    {
        CFrameTraceScope<> worldTiming(gFrameStageTraceEnabled,gFrameTraceStages.worldDraw);
        const bool measureGpu=gFrameStageTraceEnabled&&!VcsDx::active();
        if(measureGpu)gWorldGpuTimer.begin(getOpenGlProcAddress,gFrameTraceStages.worldGpu);
        {
            CFrameTraceScope<> opaqueTiming(gFrameStageTraceEnabled,gFrameTraceStages.worldOpaque);
            if(gAeroEnabled&&loadedAreas)beginAeroDeferred(gPlayerCameraEnabled);
            for(size_t area=0;area<areaBrowsers.size();++area)drawAreaPass(area,0);
        }
        if(measureGpu)gWorldGpuTimer.mark(CWorldGpuTimer::OpaqueEnd);
        {
            CFrameTraceScope<> resolveTiming(gFrameStageTraceEnabled,gFrameTraceStages.worldResolve);
            if(gAeroEnabled)endAeroDeferred();
        }
        if(measureGpu)gWorldGpuTimer.mark(CWorldGpuTimer::ResolveEnd);
        {
            CFrameTraceScope<> forwardTiming(gFrameStageTraceEnabled,gFrameTraceStages.worldForward);
            if(!palms.empty()){stopStoriesShaderProgram();palms.draw(gStoriesSky.state(),gStoriesConsoleProfile,UltraVegetation()&&gAeroQuality==4,&aeroWorldMotion);}
            for(int pass=1;pass<4;++pass)
                for(size_t area=0;area<areaBrowsers.size();++area)drawAreaPass(area,pass);
        }
        if(measureGpu)gWorldGpuTimer.mark(CWorldGpuTimer::WorldEnd);
    }

    if(gFrameStageTraceEnabled) {
        gFrameTraceStages.worldInstances=drawnAreaInstances;
        gFrameTraceStages.worldTriangles=drawnAreaTriangles;
        gFrameTraceStages.worldTexturedTriangles=drawnTexturedTriangles;
    }
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);

    endAeroDeferred();
    drawVcsClusteredLights();
    if (gOpenGlShowGrid) {
        float gridExtent = std::max(2.0f, largestSpan * 0.6f);
        float step = gridExtent / 10.0f;
        glLineWidth(1.0f);
        glColor4f(0.18f, 0.23f, 0.28f, 0.55f);
        glBegin(GL_LINES);
        for (int index = -10; index <= 10; ++index) {
            float d = float(index) * step;
            glVertex3f(centerX - gridExtent, centerY + d, centerZ);
            glVertex3f(centerX + gridExtent, centerY + d, centerZ);
            glVertex3f(centerX + d, centerY - gridExtent, centerZ);
            glVertex3f(centerX + d, centerY + gridExtent, centerZ);
        }
        glEnd();
    }

    GLfloat modelView[16] = {};
    glGetFloatv(GL_MODELVIEW_MATRIX, modelView);
    CModelPoint cameraRight{modelView[0], modelView[4], modelView[8]};
    CModelPoint cameraUp{modelView[1], modelView[5], modelView[9]};
    float rightLength = std::sqrt(cameraRight.x * cameraRight.x + cameraRight.y * cameraRight.y + cameraRight.z * cameraRight.z);
    float upLength = std::sqrt(cameraUp.x * cameraUp.x + cameraUp.y * cameraUp.y + cameraUp.z * cameraUp.z);
    if (rightLength > 0.000001f) {
        cameraRight.x /= rightLength; cameraRight.y /= rightLength; cameraRight.z /= rightLength;
    }
    if (upLength > 0.000001f) {
        cameraUp.x /= upLength; cameraUp.y /= upLength; cameraUp.z /= upLength;
    }

    glDisable(GL_CULL_FACE);glDisable(GL_TEXTURE_2D);glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glDepthMask(GL_FALSE);

    std::array<std::array<float,2>,25> coronaCircle;
    if(!lights.empty())for(int segment=0;segment<=coronaSegments;++segment) {
        const float angle=float(segment)*6.28318530718f/float(coronaSegments);
        coronaCircle[size_t(segment)]={std::cos(angle),std::sin(angle)};
    }
    auto drawCorona = [&](const CDtz2dfxPreviewLight& preview, float radius, float alphaScale) {
        const auto& effect = *preview.effect;
        const int segments = coronaSegments;
        glBegin(GL_TRIANGLE_FAN);
        glColor4ub(effect.red, effect.green, effect.blue,
                   uint8_t(std::clamp(float(effect.alpha) * alphaScale, 0.0f, 255.0f)));
        glVertex3f(preview.x, preview.y, preview.z);
        glColor4ub(effect.red, effect.green, effect.blue, 0u);
        for (int segment = 0; segment <= segments; ++segment) {
            const float cs=coronaCircle[size_t(segment)][0];
            const float sn=coronaCircle[size_t(segment)][1];
            glVertex3f(
                preview.x + cameraRight.x * cs * radius + cameraUp.x * sn * radius,
                preview.y + cameraRight.y * cs * radius + cameraUp.y * sn * radius,
                preview.z + cameraRight.z * cs * radius + cameraUp.z * sn * radius);
        }
        glEnd();
    };

    if (!gActive) for (const auto& preview : lights) {
        const auto& effect = *preview.effect;
        const bool selected=dtz2dfxPreviewLightSelected(preview);
        if(preview.worldInstance&&!selected)continue;
        const float pulse=C2dLightActivation(effect,
            preview.worldInstance?preview.worldInstance->lightPhase:0,worldLightClock).lit?1.0f:0.0f;
        float range = std::fabs(effect.pointLightRange);
        if (range > 0.0001f && selected) {
            float ringRadius = std::max(minimumVisibleRadius, range);
            glLineWidth(selected ? 2.5f : 1.0f);
            glColor4ub(effect.red, effect.green, effect.blue, uint8_t(45.0f + 95.0f * pulse));
            glBegin(GL_LINE_LOOP);
            const int ringSegments = lights.size() > 1000u ? 16 : 36;
            for (int segment = 0; segment < ringSegments; ++segment) {
                float angle = float(segment) * 6.28318530718f / float(ringSegments);
                glVertex3f(preview.x + std::cos(angle) * ringRadius,
                           preview.y + std::sin(angle) * ringRadius,
                           preview.z);
            }
            glEnd();
        }

        float radius = std::clamp(std::fabs(effect.coronaSize) * 0.045f,
            minimumVisibleRadius, gActive ? 0.65f : 1.5f);
        if ((effect.flags & 0x10u) != 0u) radius *= 1.35f;
        if(!preview.worldInstance&&pulse>0) {
            drawCorona(preview,radius*2.3f,.12f);
            drawCorona(preview,radius*1.45f,.30f);
            drawCorona(preview,radius,.88f);
        }

        if (selected) {
            float marker = std::max(minimumVisibleRadius * 2.0f, radius * 1.8f);
            glLineWidth(2.5f);
            glColor4ub(255u, 255u, 255u, 220u);
            glBegin(GL_LINES);
            glVertex3f(preview.x - marker, preview.y, preview.z);
            glVertex3f(preview.x + marker, preview.y, preview.z);
            glVertex3f(preview.x, preview.y - marker, preview.z);
            glVertex3f(preview.x, preview.y + marker, preview.z);
            glVertex3f(preview.x, preview.y, preview.z - marker);
            glVertex3f(preview.x, preview.y, preview.z + marker);
            glEnd();
        }
    }

    glDepthMask(GL_TRUE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_BLEND);

    if(showEffects && !gActive) {
        std::vector<CParticle> previewParticles;
        for(const auto& emitter:previewEmitters) {
            for(int index=0;index<10;++index) {
                const float age=std::fmod(float(GetTickCount()%60000)*0.001f+index*0.173f,1.8f);
                const float angle=index*2.39996323f;
                const CVector position{emitter.position.x+emitter.direction.x*age+std::cos(angle)*emitter.radius,
                    emitter.position.y+emitter.direction.y*age+std::sin(angle)*emitter.radius,
                    emitter.position.z+(emitter.direction.z+0.5f)*age};
                previewParticles.push_back({position,{},emitter.kind,1.8f-age,1.8f,std::max(0.12f,emitter.radius)});
            }
        }
        drawVcsParticleSprites(previewParticles);
    }
    const bool earlyCutscene=PspCutsceneBeforeWater();
    const bool waterAfterActors=!VcsDx::directGameplayRendering()&&gActive&&gAeroEnabled&&gAeroQuality==4;
    if(earlyCutscene) {
        gPspEnvironmentStrength=PspEarlyEnvironmentStrength(gStoriesSky.time());
        sceneCamera.restore();
        drawVcsPlayTestActors(16u,waterAfterActors,pools);
    }
    if(gStoriesConsoleProfile==3&&!waterAfterActors)drawVcsRetailWater();
    captureVcsPspEnvironment();
    if(gStoriesConsoleProfile!=3&&!waterAfterActors)drawVcsRetailWater();
    if(gActive&&!earlyCutscene){sceneCamera.restore();drawVcsPlayTestActors(8u,waterAfterActors,pools);}
    float distantBoatCameraWaterHeight = 0.0f;
    const bool distantBoatCameraUnderwater = NativeWaterHeight(gDtzArchive.nativeWorld(),
        cameraEye.x, cameraEye.y, distantBoatCameraWaterHeight) && cameraEye.z < distantBoatCameraWaterHeight;
    if (gActive && gRuntime.extendedAndSaFeatures &&
        gRuntime.visibleArea == 0 && !gMissionEnvironment.cutscene.playing &&
        !gMissionEnvironment.camera.active && gDisplaySettings.showWater &&
        gDtzArchive.nativeWorld().waterEnabled && !gRuntime.waterIsLava &&
        !distantBoatCameraUnderwater&&(!DebugRender.enabled||(DebugRender.water&&DebugRender.boats&&DebugRender.vehicles))) {
        GLint previousProgram = 0;
        GLint previousTextureUnit = GL_TEXTURE0;
        if (pglUseProgram) {
            glGetIntegerv(GL_CURRENT_PROGRAM, &previousProgram);
            pglUseProgram(0);
        }
        if (pglActiveTexture) {
            glGetIntegerv(GL_ACTIVE_TEXTURE, &previousTextureUnit);
            pglActiveTexture(GL_TEXTURE0);
        }
        VcsDrawDistantBoats(gDtzArchive.nativeWorld(), cameraEye, float(retailWorldFarClip),
            gRuntime.clockHour, gRuntime.elapsed, std::filesystem::path(executableDirectory()));
        if (pglActiveTexture) pglActiveTexture(GLenum(previousTextureUnit));
        if (pglUseProgram) pglUseProgram(GLuint(previousProgram));
    }
    drawVcsWorldLightVolumes(areaBrowsers,&residentWorldDetailPlan,&areaDetailSelection,cameraEye,worldLightState);
    drawVcsHeatHaze(heatHaze);
    if(mapLights.viewer)sceneCamera.restore();
    if(gActive||mapLights.viewer)drawVcsNativeC2dCoronas(mapLights,worldLightClock,areaFrustum);
    drawVcsIvRainScene();
    drawVcsNativeWorldOverlays();

    std::wstringstream overlay;
    if (loadedAreas) {
        overlay << L"GAME.DTZ  |  " << loadedAreas << L" areas (";
        bool first = true;
        for (size_t index = 0; index < areaBrowsers.size(); ++index) {
            if (!areaBrowsers[index]) continue;
            if (!first) overlay << L", ";
            overlay << gAreaArchives[index].name;
            first = false;
        }
        overlay << L")  |  " << drawnAreaInstances << L" models  |  "
                << drawnAreaTriangles << L" triangles  |  "
                << lights.size() << L" lights";
    } else if (worldPositioned) {
        overlay << L"GAME.DTZ world preview  |  " << lights.size()
                << L" lights  |  building / treadable / dummy placements";
    } else {
        overlay << L"GAME.DTZ  |  " << lights.size()
                << L" lights  |  model preview";
    }

    glFlush();
    glDisable(GL_FOG);
    renderVcsDearImGui(dc,drawnAreaTriangles>0,residentWorldTextures.hasDeferredUpload());
    wglMakeCurrent(nullptr, nullptr);
}

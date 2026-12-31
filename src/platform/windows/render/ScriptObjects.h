// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static double WorldUvSeconds() {
    return gActive ? double(gMissionEnvironment.gameMilliseconds) * 0.001 :
        double(GetTickCount64()) * 0.001;
}

static void bindVcsWorldUvCoordinates(CNativeUvCoordinates& coordinates,
    const float* source, size_t count, size_t stride,
    const CDirectTextureResource* texture, double seconds) {
    const auto offset=WorldUvOffset(texture,seconds);
    coordinates.prepare(source,count,stride,offset);
    CWorldTemporalDraw::setTextureCoordinates(texture!=nullptr,offset);
    glTexCoordPointer(2, GL_FLOAT, GLsizei(coordinates.stride), coordinates.data);
}

static bool WindowsObjectTimeAllowsDraw(int32_t model) {
    return NativeObjectTimeAllowsDraw(gDtzArchive.unpackedBytes(), model, gMissionVm.vcs,
        gRuntime.clockHour, [](int32_t id) {
            return gMissionCharacterAssets.count(id) || gCompiledScriptModels.count(uint32_t(id));
        });
}

static int PropCutoutReference(int32_t model,const std::array<float,16>& placement,
        const std::string& name,bool nativeVegetation=false) {
    if(!VcsDx::direct3D11()||!UltraVegetation()||gAeroQuality!=4)return 0;
    if(model<0&&gMissionEnvironment.resolveObjectModel)
        model=gMissionEnvironment.resolveObjectModel(model);
    if(SolidFixtureModel(model)||StreetFixture(name))return 1;
    if(!nativeVegetation&&!TreeModel(model)&&
        SurfaceModelName(name)!=eSurfaceOwner::Vegetation)return 0;
    const auto eye=WorldCameraEye();
    const float x=placement[12]-eye.x,y=placement[13]-eye.y,z=placement[14]-eye.z;
    return CanopyReference(x*x+y*y+z*z);
}

static void drawVcsCompiledScriptObjects(
    const std::vector<std::pair<uint32_t,std::array<float,16>>>& objects) {
    struct CachedModel {
        CDynamicGeometry geometry;
        std::string modelName;
        bool nativeVegetation=false;
        std::vector<CCompiledScriptPart> batches;
        std::map<uint32_t,const CDirectTextureResource*> textures;
    };
    static std::map<uint32_t,CachedModel> models;
    static std::map<const CDirectTextureResource*,bool> fractionalAlpha;
    static std::vector<const CArchiveBrowser*> previousSources;
    static CGpuTextureCache textures;
    static uint64_t generation=UINT64_MAX,revision=UINT64_MAX,dtzRevision=UINT64_MAX;
    static HGLRC context=nullptr;
    std::vector<const CArchiveBrowser*> sources;
    if(gArchiveBrowser.hasLvzContext())sources.push_back(&gArchiveBrowser);
    for(size_t index=0;index<gAreaArchives.size();++index) {
        const auto* browser=loadedDtzAreaBrowser(index);
        if(browser&&std::find(sources.begin(),sources.end(),browser)==sources.end())sources.push_back(browser);
    }
    if(generation!=gDtzWorldTextureGeneration||revision!=gGraphicsRevision||dtzRevision!=gDtzArchive.contentRevision()||
        context!=gOpenGlContext||sources!=previousSources) {
        models.clear();fractionalAlpha.clear();textures.reset();previousSources=sources;
        generation=gDtzWorldTextureGeneration;revision=gGraphicsRevision;context=gOpenGlContext;
        dtzRevision=gDtzArchive.contentRevision();
    }
    if(objects.empty())return;
    textures.beginFrame();
    for(const auto& object:objects)if(!models.count(object.first)) {
        CachedModel cached;std::string error;
        for(const auto* browser:sources) {
            if(!browser->decodeDynamicModel(object.first,cached.geometry,error))continue;
            for(const auto& part:cached.geometry.parts) {
                if(cached.modelName.empty())cached.modelName=browser->resourceDisplayName(part.mesh.resourceIndex);
                cached.nativeVegetation|=part.mesh.nativeVegetation;
            }
            std::map<uint32_t,std::vector<const CDirectTextureResource*>> candidates;
            for(const auto& texture:browser->directTextures())
                if(texture.materialId>=0&&texture.width>0&&texture.height>0&&!texture.rgba.empty())
                    candidates[uint32_t(texture.materialId)].push_back(&texture);
            CWorldPlacement owner;owner.sectorIndex=UINT32_MAX;
            for(const auto& part:cached.geometry.parts)for(const auto& triangle:part.mesh.triangles) {
                if(triangle.textureId==UINT32_MAX||cached.textures.count(triangle.textureId))continue;
                const auto material=candidates.find(triangle.textureId);
                const auto* texture=material==candidates.end()?nullptr:
                    ResolveWorldTexture(material->second,part.mesh,owner);
                cached.textures[triangle.textureId]=texture;
            }
            break;
        }
        cached.batches=BuildCompiledScriptBatches(cached.geometry);
        if(cached.geometry.parts.empty())gStatus="Script object "+std::to_string(object.first)+": "+
            (error.empty()?"No model data is loaded.":error);
        models.emplace(object.first,std::move(cached));
    }
    const auto needsBlend=[&](const CDirectTextureResource* texture) {
        if(!texture)return false;
        const auto known=fractionalAlpha.find(texture);if(known!=fractionalAlpha.end())return known->second;
        const size_t pixels=texture->rgba.size()/4;size_t count=0;
        for(size_t pixel=0;pixel<pixels;++pixel) {
            const uint8_t alpha=texture->rgba[pixel*4+3];if(alpha>8&&alpha<247)++count;
        }
        return fractionalAlpha[texture]=count>=std::max<size_t>(32,pixels/5);
    };
    // # These props are drawn directly from immutable master resources. They do not enter the archive's placement list or outlive their script handles.
    stopStoriesShaderProgram();
    glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_TEXTURE_BIT|GL_CURRENT_BIT);
    glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT|GL_CLIENT_PIXEL_STORE_BIT);
    glDisable(GL_CULL_FACE);glEnable(GL_DEPTH_TEST);
    GLdouble view[16]{},projection[16]{};
    glGetDoublev(GL_MODELVIEW_MATRIX,view);
    glGetDoublev(GL_PROJECTION_MATRIX,projection);
    CViewFrustum visibility;
    visibility.set(projection,view);
    // # The current view and projection already include scripted camera shots. Test static prop bounds against that view during cinematics as well.
    const bool canCull=gActive&&
        !gMeshEffects.spatial(eMeshCategory::World);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    const bool drawPrelight=gPrelightViewMode!=ePrelightViewMode::Off;
    if(drawPrelight)glEnableClientState(GL_COLOR_ARRAY);
    else {glDisableClientState(GL_COLOR_ARRAY);glColor4f(1,1,1,1);}
    glDisableClientState(GL_NORMAL_ARRAY);
    CNativeUvCoordinates animatedCoordinates;
    const double uvSeconds = WorldUvSeconds();
    for(unsigned pass=0;pass<2;++pass)for(const auto& object:objects) {
        const auto& cached=models.at(object.first);
        if(cached.batches.empty())continue;
        const auto frame=NormalizedPlacement(object.second,cached.geometry.scale,cached.geometry.offset);
        bool hasVisiblePart=false;
        for(const auto& part:cached.batches)
            if(part.transparent==(pass!=0)&&!part.batches.empty()&&
                (!canCull||visibility.visible(part.bounds,frame.data()))) {
                hasVisiblePart=true;break;
            }
        if(!hasVisiblePart)continue;
        const int cutoutReference=PropCutoutReference(int32_t(object.first),object.second,
            cached.modelName,cached.nativeVegetation);
        if(cutoutReference)glPushAttrib(GL_POLYGON_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        glPushMatrix();glMultMatrixf(frame.data());
        for(size_t index=0;index<cached.batches.size();++index) {
            const auto& prepared=cached.batches[index];
            if(prepared.transparent!=(pass!=0)||prepared.batches.empty()||
                (canCull&&!visibility.visible(prepared.bounds,frame.data())))continue;
            const auto& mesh=cached.geometry.parts[index].mesh;
            glPushMatrix();applyVcsWorldMeshEffect(mesh,frame.data());
            for(const auto& batch:prepared.batches) {
                if(batch.vertices.empty())continue;
                const auto bound=cached.textures.find(batch.materialId);
                const auto* original=bound==cached.textures.end()?nullptr:bound->second;
                const auto* texture=HdWorldTexture(original);
                GLuint handle=textures.get(texture);
                if(!handle&&texture!=original){texture=original;handle=textures.get(texture);}
                if(handle) {
                    glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,handle);
                    glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
                } else glDisable(GL_TEXTURE_2D);
                const bool blend=!cutoutReference&&prepared.transparent&&handle&&needsBlend(texture);
                if(blend) {
                    glDisable(GL_ALPHA_TEST);glEnable(GL_BLEND);
                    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDepthMask(GL_FALSE);
                } else {
                    glDisable(GL_BLEND);glDepthMask(GL_TRUE);
                    if(handle) {glEnable(GL_ALPHA_TEST);StoriesAlphaFunction(.08f);}
                    else glDisable(GL_ALPHA_TEST);
                }
                if(gOpenGlRenderMode==eOpenGlRenderMode::Stories)
                    beginStoriesShaderProgram(handle!=0,prepared.transparent&&handle&&!blend&&cutoutReference!=1?
                        eShaderKind::Vegetation:eShaderKind::World,true);
                if(cutoutReference)bindVcsTreeCutout(handle!=0,cutoutReference);
                if(handle)applyVcsMaterialTextureQuality(texture);
                const GLsizei stride=GLsizei(sizeof(batch.vertices.front()));
                const float* data=batch.vertices.front().data();
                bindVcsWorldUvCoordinates(animatedCoordinates, data, batch.vertices.size(),
                    size_t(stride), handle ? texture : nullptr, uvSeconds);
                if(drawPrelight)glColorPointer(4,GL_FLOAT,stride,data+2);
                glVertexPointer(3,GL_FLOAT,stride,data+6);
                glDrawArrays(GL_TRIANGLES,0,GLsizei(batch.vertices.size()));
            }
            glPopMatrix();
        }
        glPopMatrix();
        if(cutoutReference)glPopAttrib();
    }
    stopStoriesShaderProgram();glPopClientAttrib();glPopAttrib();
}

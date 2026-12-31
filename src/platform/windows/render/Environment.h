// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static void captureVcsPspEnvironment() {
    gPspEnvironmentReady=false;
    gPspEnvironmentStrength=1.0f;
    if(VcsDx::directGameplayRendering())return;
    if(gStoriesConsoleProfile!=3||!gActive||
        gOpenGlRenderMode!=eOpenGlRenderMode::Stories)return;
    const auto found=gHudAssets.sprites.find("coronastar");
    if(found==gHudAssets.sprites.end()||!found->second||found->second->width!=64||
        found->second->height!=64||found->second->rgba.size()!=64*64*4) {
        gPspEnvironmentDiagnostic="The original PSP coronastar texture is unavailable.";
        return;
    }
    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT,viewport);
    if(viewport[2]<=0||viewport[3]<=0||uint64_t(viewport[2])*uint64_t(viewport[3])>67108864) {
        gPspEnvironmentDiagnostic="The PSP environment source viewport is invalid.";
        return;
    }
    stopStoriesShaderProgram();
    if (!VcsDx::active()) {
        const auto& corona = *found->second;
        const CPs2EnvironmentImageView coronastar{corona.rgba.data(), 64, 64};
        const std::array<float, 3> cameraForward{-gStoriesView[2], -gStoriesView[6], -gStoriesView[10]};
        GLint readBuffer = 0;
        glGetIntegerv(GL_READ_BUFFER, &readBuffer);
        glReadBuffer(GL_BACK);
        const bool composed = gPspEnvironmentRenderer.capture(wglGetCurrentContext(), getOpenGlProcAddress,
            coronastar, PspEnvironmentHeading(cameraForward), gPspEnvironmentTexture,
            gPspEnvironmentDiagnostic);
        glReadBuffer(GLenum(readBuffer));
        if (composed) {
            gPspEnvironmentReady = true;
            return;
        }
    }
    std::vector<uint8_t> framebuffer;
    CPspEnvironmentImageView source;
#ifdef REVCS_ENABLE_DIRECTX
    if(VcsDx::active()) {
        int width=0,height=0;
        if(!VcsDx::captureFrame(framebuffer,width,height,gPspEnvironmentDiagnostic))return;
        const int top=height-viewport[1]-viewport[3];
        if(viewport[0]<0||top<0||viewport[0]+viewport[2]>width||top+viewport[3]>height) {
            gPspEnvironmentDiagnostic="The Direct3D viewport exceeds its framebuffer.";
            return;
        }
        source={framebuffer.data()+(size_t(top)*size_t(width)+size_t(viewport[0]))*4,
            viewport[2],viewport[3],size_t(width)*4,false,false};
    } else
#endif
    {
        framebuffer.resize(size_t(viewport[2])*size_t(viewport[3])*4);
        GLint readBuffer=0;
        glGetIntegerv(GL_READ_BUFFER,&readBuffer);
        glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
        glPixelStorei(GL_PACK_ALIGNMENT,1);
        glPixelStorei(GL_PACK_ROW_LENGTH,0);
        glPixelStorei(GL_PACK_SKIP_PIXELS,0);
        glPixelStorei(GL_PACK_SKIP_ROWS,0);
        glReadBuffer(GL_BACK);
        glReadPixels(viewport[0],viewport[1],viewport[2],viewport[3],GL_RGBA,GL_UNSIGNED_BYTE,framebuffer.data());
        const GLenum readError=glGetError();
        glReadBuffer(GLenum(readBuffer));
        glPopClientAttrib();
        if(readError!=GL_NO_ERROR) {
            gPspEnvironmentDiagnostic="OpenGL could not read the PSP environment source framebuffer.";
            return;
        }
        source={framebuffer.data(),viewport[2],viewport[3],size_t(viewport[2])*4,true,false};
    }
    const auto& corona=*found->second;
    const CPspEnvironmentImageView coronastar{corona.rgba.data(),corona.width,corona.height};
    const std::array<float,3> cameraForward{-gStoriesView[2],-gStoriesView[6],-gStoriesView[10]};
    PspEnvironmentPixels output;
    if(!PspComposeEnvironment(source,coronastar,PspEnvironmentHeading(cameraForward),
        output,gPspEnvironmentDiagnostic))return;
    glPushAttrib(GL_TEXTURE_BIT);
    glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
    if(!VcsDx::active()&&pglActiveTexture)pglActiveTexture(GL_TEXTURE0);
    if(!gPspEnvironmentTexture)glGenTextures(1,&gPspEnvironmentTexture);
    glBindTexture(GL_TEXTURE_2D,gPspEnvironmentTexture);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
    glTexParameteri(GL_TEXTURE_2D,TextureMaxLevel,0);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS,0);
    GLint width=0,height=0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&width);
    glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&height);
    if(width==64&&height==64)
        glTexSubImage2D(GL_TEXTURE_2D,0,0,0,64,64,GL_RGBA,GL_UNSIGNED_BYTE,output.data());
    else glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,64,64,0,GL_RGBA,GL_UNSIGNED_BYTE,output.data());
    gPspEnvironmentReady=glGetError()==GL_NO_ERROR;
    glPopClientAttrib();
    glPopAttrib();
    if(!gPspEnvironmentReady)gPspEnvironmentDiagnostic="The PSP environment texture upload failed.";
}

static void captureVcsPs2Environment() {
    if(VcsDx::directGameplayRendering()){gPs2EnvironmentReady=false;return;}
    if((gStoriesConsoleProfile!=0&&gStoriesConsoleProfile!=2)||!gActive||
        gOpenGlRenderMode!=eOpenGlRenderMode::Stories)return;
    CFrameTraceScope<> environmentTiming(gFrameStageTraceEnabled,gFrameTraceStages.environmentComposition);
    gPs2EnvironmentReady=false;
    const auto& corona=gStoriesSky.nativeFlareRaster(0);
    if(!corona.valid()) {
        gPs2EnvironmentDiagnostic="The original coronastar texture is unavailable.";
        return;
    }
    GLint viewport[4]{};
    glGetIntegerv(GL_VIEWPORT,viewport);
    if(viewport[2]<=0||viewport[3]<=0||uint64_t(viewport[2])*uint64_t(viewport[3])>67108864u) {
        gPs2EnvironmentDiagnostic="The PS2 environment source viewport is invalid.";
        return;
    }
    stopStoriesShaderProgram();
    const auto coronaPixels=Ps2UploadPixels(corona.rgba.data(),corona.rgba.size(),
        corona.ps2Alpha.data(),corona.ps2Alpha.size(),corona.ps2FiveBitColor);
    const CPs2EnvironmentImageView coronastar{coronaPixels.data(),int(corona.width),int(corona.height)};
    const std::array<float,3> cameraForward{-gStoriesView[2],-gStoriesView[6],-gStoriesView[10]};
    if(!VcsDx::active()) {
        GLint readBuffer=0;
        glGetIntegerv(GL_READ_BUFFER,&readBuffer);
        glReadBuffer(GL_BACK);
        const bool composed=gPs2EnvironmentRenderer.capture(wglGetCurrentContext(),getOpenGlProcAddress,
            coronastar,Ps2EnvironmentHeading(cameraForward),gPs2EnvironmentTexture,
            gPs2EnvironmentDiagnostic);
        glReadBuffer(GLenum(readBuffer));
        if(composed) {
            gPs2EnvironmentReady=true;
            gPs2EnvironmentProfile=gStoriesConsoleProfile;
            return;
        }
    }
    std::vector<uint8_t> framebuffer;
    CPs2EnvironmentImageView source;
#ifdef REVCS_ENABLE_DIRECTX
    if(VcsDx::active()) {
        int width=0,height=0;
        if(!VcsDx::captureFrame(framebuffer,width,height,gPs2EnvironmentDiagnostic))return;
        const int top=height-viewport[1]-viewport[3];
        if(viewport[0]<0||top<0||viewport[0]+viewport[2]>width||top+viewport[3]>height) {
            gPs2EnvironmentDiagnostic="The Direct3D viewport exceeds its framebuffer.";
            return;
        }
        source={framebuffer.data()+(size_t(top)*size_t(width)+size_t(viewport[0]))*4u,
            viewport[2],viewport[3],size_t(width)*4u,false,false};
    } else
#endif
    {
        framebuffer.resize(size_t(viewport[2])*size_t(viewport[3])*4u);
        GLint readBuffer=0;
        glGetIntegerv(GL_READ_BUFFER,&readBuffer);
        glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
        glPixelStorei(GL_PACK_ALIGNMENT,1);glPixelStorei(GL_PACK_ROW_LENGTH,0);
        glPixelStorei(GL_PACK_SKIP_PIXELS,0);glPixelStorei(GL_PACK_SKIP_ROWS,0);
        glReadBuffer(GL_BACK);
        glReadPixels(viewport[0],viewport[1],viewport[2],viewport[3],GL_RGBA,GL_UNSIGNED_BYTE,framebuffer.data());
        const GLenum readError=glGetError();
        glReadBuffer(GLenum(readBuffer));
        glPopClientAttrib();
        if(readError!=GL_NO_ERROR) {
            gPs2EnvironmentDiagnostic="OpenGL could not read the PS2 environment source framebuffer.";
            return;
        }
        source={framebuffer.data(),viewport[2],viewport[3],size_t(viewport[2])*4u,true,false};
    }
    Ps2EnvironmentPixels output{};
    if(!Ps2ComposeEnvironment(source,coronastar,Ps2EnvironmentHeading(cameraForward),
        output,gPs2EnvironmentDiagnostic))return;
    glPushAttrib(GL_TEXTURE_BIT);
    glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
    if(!VcsDx::active()&&pglActiveTexture)pglActiveTexture(GL_TEXTURE0);
    if(!gPs2EnvironmentTexture)glGenTextures(1,&gPs2EnvironmentTexture);
    glBindTexture(GL_TEXTURE_2D,gPs2EnvironmentTexture);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D,TextureMaxLevel,0);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);glPixelStorei(GL_UNPACK_SKIP_ROWS,0);
    GLint width=0,height=0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&width);
    glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&height);
    if(width==128&&height==128)
        glTexSubImage2D(GL_TEXTURE_2D,0,0,0,128,128,GL_RGBA,GL_UNSIGNED_BYTE,output.data());
    else glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,128,128,0,GL_RGBA,GL_UNSIGNED_BYTE,output.data());
    gPs2EnvironmentReady=gPs2EnvironmentTexture!=0&&glGetError()==GL_NO_ERROR;
    gPs2EnvironmentProfile=gStoriesConsoleProfile;
    glPopClientAttrib();
    glPopAttrib();
    if(!gPs2EnvironmentReady)gPs2EnvironmentDiagnostic="The PS2 environment texture upload failed.";
}

static bool PspCutsceneBeforeWater() {
    const auto& cutscene=gMissionEnvironment.cutscene;
    return gStoriesConsoleProfile==3&&gActive&&cutscene.loaded&&
        (cutscene.playing||cutscene.finished)&&gNativeCutscene.scene().ready();
}

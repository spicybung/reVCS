// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "NRComparison.h"
#include "AeroStageProbe.h"

namespace VcsDx {
namespace {
DlssDx11 dlss11;
DlssMode requestedDlss11=DlssMode::Off;
std::filesystem::path dlssDirectory11;
std::string dlssStatus11="DLSS is off.";
DlssNrDx11 neuralRendering11;
CNeuralRenderingSettings requestedNeuralRendering11;
std::filesystem::path neuralDataDirectory11,neuralRuntimeDirectory11;
std::string neuralStatus11="Neural rendering is off.";

struct Dx11TemporalConstants {
    Matrix projection,inverseProjection,inverseViewProjection,previousViewProjection;
    Matrix view,previousView,previousProjection;
    Float4 sceneRectangle,weather,camera,sunDirection,moonDirection,sunColor,moonColor,horizon,zenith;
    Float4 dimensions,frameParameters,modeParameters,optics,jitterParameters;
};
struct Dx11MotionConstants {
    Matrix currentClip,previousClip,modelView,previousModelView;
    Float4 parameters;
};
static_assert(sizeof(Dx11TemporalConstants)==42*16);
static_assert(sizeof(Dx11MotionConstants)==17*16);
static_assert(sizeof(CTemporalVertex)==40);

struct Dx11TemporalTarget {
    Dx11Texture texture;
    ComPtr<ID3D11RenderTargetView> color;
    UINT binding=0;
    bool allocate(UINT width,UINT height,DXGI_FORMAT format,bool unorderedAccess=false) {
        const UINT requestedBinding=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET|
            (unorderedAccess?D3D11_BIND_UNORDERED_ACCESS:0);
        if(color&&texture.width==width&&texture.height==height&&texture.format==format&&
            binding==requestedBinding)return true;
        Dx11TemporalTarget fresh;
        HRESULT result=dx11.texture(fresh.texture,width,height,1,
            requestedBinding,format);
        if(SUCCEEDED(result))result=dx11.device->CreateRenderTargetView(fresh.texture.resource.Get(),
            nullptr,fresh.color.GetAddressOf());
        if(FAILED(result))return false;
        fresh.binding=requestedBinding;
        *this=std::move(fresh);return true;
    }
};

struct Dx11TemporalSavedState {
    std::unique_ptr<Dx11VolumeDetail::SavedState> base;
    ID3D11ShaderResourceView* resources[8]{};
    ID3D11SamplerState* sampler=nullptr;
    ID3D11Buffer* vertexConstants=nullptr;
    ID3D11Buffer* vertexBuffer=nullptr;
    UINT stride=0,offset=0;
    explicit Dx11TemporalSavedState(ID3D11DeviceContext* context) {
        base=std::make_unique<Dx11VolumeDetail::SavedState>(context);
        context->PSGetShaderResources(0,8,resources);context->PSGetSamplers(1,1,&sampler);
        context->VSGetConstantBuffers(0,1,&vertexConstants);
        context->IAGetVertexBuffers(0,1,&vertexBuffer,&stride,&offset);
    }
    ~Dx11TemporalSavedState() {
        auto* context=dx11.context.Get();
        ID3D11ShaderResourceView* empty[8]{};context->PSSetShaderResources(0,8,empty);
        base.reset();
        context->PSSetShaderResources(0,8,resources);context->PSSetSamplers(1,1,&sampler);
        context->VSSetConstantBuffers(0,1,&vertexConstants);
        context->IASetVertexBuffers(0,1,&vertexBuffer,&stride,&offset);
        for(auto*& resource:resources)release(resource);
        release(sampler);release(vertexConstants);release(vertexBuffer);
    }
};

struct Dx11UltraTemporal {
    ComPtr<ID3D11Device> ownerDevice;
    Dx11Program post,motion;
    ComPtr<ID3D11PixelShader> copyDepth;
    ComPtr<ID3D11SamplerState> pointSampler;
    ComPtr<ID3D11DepthStencilState> motionTesting,copyTesting,noTesting;
    Dx11TemporalTarget scene,motionTarget,metadata,work,atmosphere;
    Dx11TemporalTarget dlssMotion,dlssOutput;
    Dx11TemporalTarget neuralColor,neuralDepth,neuralMotionX,neuralMotionY,neuralOutput;
    Dx11Texture directNeuralCapture;
    ComPtr<ID3D11Texture2D> neuralComparison,neuralPresentedComparison;
    bool neuralComparisonPending=false,neuralPresentedPending=false,neuralPresentedMeasured=false;
    NrComparison::Results neuralSample{};
    uint64_t neuralComparisonFrame=0,neuralSampleFrame=0;
    // # Tiny readbacks, independent of the NR setting. No synchronous waits, no screenshots on disk, and no sampling after the HUD has been drawn.
    ComPtr<ID3D11Texture2D> stageProbeHdr,stageProbeSdr;
    bool stageProbePending=false,stageProbeNrInput=false;
    double stageProbeLastAttempt=-1.0;
    std::string stageProbeStatus;
    std::array<Dx11TemporalTarget,2> history,exposure;
    std::array<Dx11TemporalTarget,3> bloom;
    Dx11Texture hierarchy;
    std::vector<ComPtr<ID3D11RenderTargetView>> hierarchyColors;
    std::vector<ComPtr<ID3D11ShaderResourceView>> hierarchyMips;
    ComPtr<ID3D11DepthStencilView> sceneDepth,sceneReadDepth,viewDepth,motionDepth;
    ComPtr<ID3D11ShaderResourceView> sceneDepthView,viewDepthView;
    ComPtr<ID3D11Texture2D> savedBack;
    ComPtr<ID3D11RenderTargetView> savedColor;
    ComPtr<ID3D11DepthStencilView> savedDepth,savedReadDepth;
    ComPtr<ID3D11ShaderResourceView> savedDepthView;
    UINT outputWidth=0,outputHeight=0,viewWidth=0,viewHeight=0;
    D3D11_VIEWPORT sceneViewport{};
    unsigned historyIndex=0,exposureIndex=0;
    bool active=false,cameraReady=false,historyReady=false,lastResolved=false;
    bool dlssFrame=false,dlssHistoryReady=false,dlssLastResolved=false,dlssBlocked=false;
    UINT dlssDisplayWidth=0,dlssDisplayHeight=0;
    float dlssMipBias=0;
    bool neuralBlocked=false,neuralHistoryReady=false,neuralLastResolved=false;
    bool directNeuralMode=false,directNeuralFrame=false;
    uint64_t neuralFrames=0;
    std::string diagnostic;
    struct Timing {
        ComPtr<ID3D11Query> disjoint,start,end;
        bool pending=false,started=false;
        TessellationSample11 sample;
        bool sampled=false;
    };
    std::array<Timing,4> timings;
    uint64_t serial=0,lastScale=0;
    float scale=1;
    double milliseconds=0;

    bool programs() {
        if(post.vertex&&post.pixel&&post.constants&&motion.vertex&&motion.pixel&&motion.layout&&
            motion.constants&&copyDepth&&pointSampler&&motionTesting&&copyTesting&&noTesting)return true;
        post={};motion={};copyDepth.Reset();pointSampler.Reset();
        motionTesting.Reset();copyTesting.Reset();noTesting.Reset();
        using namespace D3d11Bytecode;
        HRESULT result=post.create(dx11.device.Get(),VSFullscreen.data(),VSFullscreen.size(),
            PSTemporal.data(),PSTemporal.size(),nullptr,0,sizeof(Dx11TemporalConstants));
        const auto elements = Dx11Layouts::view(Dx11Layouts::motion);
        if(SUCCEEDED(result))result=motion.create(dx11.device.Get(),VSMotion.data(),VSMotion.size(),
            PSMotion.data(),PSMotion.size(),elements.elements,elements.count,sizeof(Dx11MotionConstants));
        if(SUCCEEDED(result))result=dx11.device->CreatePixelShader(PSUltraDepthCopy.data(),PSUltraDepthCopy.size(),
            nullptr,copyDepth.GetAddressOf());
        D3D11_SAMPLER_DESC sampler{};
        sampler.Filter=D3D11_FILTER_MIN_MAG_MIP_POINT;
        sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        sampler.MaxAnisotropy=1;
        sampler.MaxLOD=D3D11_FLOAT32_MAX;sampler.ComparisonFunc=D3D11_COMPARISON_ALWAYS;
        if(SUCCEEDED(result))result=dx11.device->CreateSamplerState(&sampler,pointSampler.GetAddressOf());
        D3D11_DEPTH_STENCIL_DESC depth{};
        depth.StencilReadMask=D3D11_DEFAULT_STENCIL_READ_MASK;
        depth.StencilWriteMask=D3D11_DEFAULT_STENCIL_WRITE_MASK;
        depth.FrontFace.StencilFailOp=D3D11_STENCIL_OP_KEEP;
        depth.FrontFace.StencilDepthFailOp=D3D11_STENCIL_OP_KEEP;
        depth.FrontFace.StencilPassOp=D3D11_STENCIL_OP_KEEP;
        depth.FrontFace.StencilFunc=D3D11_COMPARISON_ALWAYS;
        depth.BackFace=depth.FrontFace;
        depth.DepthEnable=TRUE;depth.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;depth.DepthFunc=D3D11_COMPARISON_LESS_EQUAL;
        if(SUCCEEDED(result))result=dx11.device->CreateDepthStencilState(&depth,motionTesting.GetAddressOf());
        depth.DepthFunc=D3D11_COMPARISON_ALWAYS;
        if(SUCCEEDED(result))result=dx11.device->CreateDepthStencilState(&depth,copyTesting.GetAddressOf());
        depth.DepthEnable=FALSE;depth.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;
        if(SUCCEEDED(result))result=dx11.device->CreateDepthStencilState(&depth,noTesting.GetAddressOf());
        if(FAILED(result)) {
            post={};motion={};copyDepth.Reset();pointSampler.Reset();
            motionTesting.Reset();copyTesting.Reset();noTesting.Reset();
            diagnostic="Direct3D 11 could not create Ultra [High] shaders or render states (HRESULT "+
                std::to_string(static_cast<unsigned long>(result))+").";
            return false;
        }
        for(auto& timing:timings) {
            D3D11_QUERY_DESC query{D3D11_QUERY_TIMESTAMP_DISJOINT,0};
            if(FAILED(dx11.device->CreateQuery(&query,timing.disjoint.GetAddressOf())))continue;
            query.Query=D3D11_QUERY_TIMESTAMP;
            if(FAILED(dx11.device->CreateQuery(&query,timing.start.GetAddressOf()))||
                FAILED(dx11.device->CreateQuery(&query,timing.end.GetAddressOf())))timing={};
        }
        return true;
    }

    void updateResolution(float budget,bool enabled) {
        if(!enabled)scale=1.0f;
        for(auto& timing:timings)if(timing.pending) {
            UINT64 start=0,end=0;D3D11_QUERY_DATA_TIMESTAMP_DISJOINT range{};
            if(dx11.context->GetData(timing.end.Get(),&end,sizeof(end),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK||
                dx11.context->GetData(timing.start.Get(),&start,sizeof(start),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK||
                dx11.context->GetData(timing.disjoint.Get(),&range,sizeof(range),D3D11_ASYNC_GETDATA_DONOTFLUSH)!=S_OK)continue;
            timing.pending=false;
            if(range.Disjoint||!range.Frequency||end<=start)continue;
            if(traceEnabled11&&timing.sampled)lastTessellation11=timing.sample.report(range.Frequency,timing.sample.frame);
            const double elapsed=double(end-start)*1000.0/double(range.Frequency);
            if(elapsed<=0||elapsed>1000)continue;
            milliseconds=milliseconds>0?milliseconds*.9+elapsed*.1:elapsed;
        }
        if(!enabled||serial<lastScale+30||milliseconds<=0)return;
        float next=scale;
        if(milliseconds>budget*1.12)next-=.0625f;
        else if(milliseconds<budget*.72)next+=.03125f;
        next=std::clamp(next,.6875f,1.f);
        if(next!=scale){scale=next;lastScale=serial;}
    }

    bool allocateScene(UINT width,UINT height) {
        const bool changed=scene.texture.width!=width||scene.texture.height!=height;
        if(!scene.allocate(width,height,DXGI_FORMAT_R16G16B16A16_FLOAT))return false;
        if(changed||!sceneDepth) {
            sceneDepth.Reset();sceneReadDepth.Reset();sceneDepthView.Reset();
            ComPtr<ID3D11DepthStencilView> depth,read;
            ComPtr<ID3D11ShaderResourceView> view;
            if(FAILED(dx11.createDepth(width,height,depth,&view)))return false;
            ComPtr<ID3D11Resource> resource;depth->GetResource(resource.GetAddressOf());
            D3D11_DEPTH_STENCIL_VIEW_DESC description{};depth->GetDesc(&description);
            description.Flags=D3D11_DSV_READ_ONLY_DEPTH;
            if(FAILED(dx11.device->CreateDepthStencilView(resource.Get(),&description,read.GetAddressOf())))return false;
            sceneDepth=std::move(depth);sceneReadDepth=std::move(read);sceneDepthView=std::move(view);
        }
        return true;
    }

    bool beginDirectNeural() {
        UltraTemporalRecording=false;
        directNeuralFrame=false;cameraReady=false;lastResolved=false;
        neuralLastResolved=false;dlssLastResolved=false;dlssFrame=false;dlssMipBias=0;scale=1;
        if(!requestedNeuralRendering11.enabled||!dx11.device||!dx11.back||!dx11.depthView)return false;
        if(active){restore();finishTiming();historyReady=false;}
        if(ownerDevice&&ownerDevice.Get()!=dx11.device.Get()) {
            const bool dlssStopped=dlss11.shutdown();
            const bool neuralStopped=neuralRendering11.shutdown();
            if(!dlssStopped||!neuralStopped) {
                neuralStatus11="Neural rendering is waiting for the previous graphics device.";
                diagnostic=neuralStatus11;return false;
            }
            *this={};
        }
        ownerDevice=dx11.device;
        if(!directNeuralMode||outputWidth!=dx11.width||outputHeight!=dx11.height) {
            neuralHistoryReady=false;historyReady=false;cameraReady=false;
            neuralBlocked=false;
            resetNeuralComparison();
            UltraTemporalCamera.reset();UltraTemporalObjects.reset();
        }
        directNeuralMode=true;outputWidth=dx11.width;outputHeight=dx11.height;
        pollNeuralComparison();
        if(neuralBlocked) {
            diagnostic="Direct3D 11 native gameplay; NR unavailable (see neural rendering status).";
            return false;
        }
        if(!programs()) {
            neuralStatus11=diagnostic;neuralBlocked=true;return false;
        }
        directNeuralFrame=true;
        diagnostic="Direct3D 11 native gameplay; waiting for the neural scene camera.";
        return true;
    }

    bool begin(int& width,int& height,float budget,bool dynamicResolution) {
        if(ownerDevice&&ownerDevice.Get()!=dx11.device.Get()) {
            const bool dlssStopped=dlss11.shutdown();
            const bool neuralStopped=neuralRendering11.shutdown();
            if(!dlssStopped||!neuralStopped) {
                UltraTemporalRecording=false;lastResolved=false;
                dlssLastResolved=false;neuralLastResolved=false;
                if(!dlssStopped)dlssStatus11=dlss11.status();
                if(!neuralStopped)neuralStatus11=neuralRendering11.status();
                diagnostic="Ultra [High] is waiting for work from the previous graphics device to finish.";
                return false;
            }
            *this={};
        }
        if(active){restore();finishTiming();historyReady=false;}
        if(directNeuralMode) {
            resetNeuralComparison();
            directNeuralMode=false;directNeuralFrame=false;historyReady=false;
            dlssHistoryReady=false;neuralHistoryReady=false;neuralBlocked=false;
            viewWidth=viewHeight=0;outputWidth=outputHeight=0;
            UltraTemporalCamera.reset();UltraTemporalObjects.reset();
        }
        UltraTemporalRecording=false;cameraReady=false;lastResolved=false;
        dlssFrame=false;dlssLastResolved=false;dlssMipBias=0;neuralLastResolved=false;
        if(!dx11.device) {diagnostic="Direct3D 11 is not initialized.";return false;}
        ownerDevice=dx11.device;
        pollNeuralComparison();
        if(environmentCaptureActive) {diagnostic="Ultra [High] post-processing is skipped during reflection capture.";return false;}
        if(width<16||height<16) {diagnostic="Ultra [High] requires a viewport of at least 16 x 16 pixels.";return false;}
        if(!ready11()) {diagnostic="The Direct3D 11 surface renderer is unavailable.";return false;}
        if(!programs())return false;
        if(outputWidth!=dx11.width||outputHeight!=dx11.height) {
            historyReady=false;dlssHistoryReady=false;dlssBlocked=false;
            neuralHistoryReady=false;neuralBlocked=false;resetNeuralComparison();
            UltraTemporalCamera.valid=false;
        }
        outputWidth=dx11.width;outputHeight=dx11.height;
        updateResolution(std::clamp(budget,8.f,33.334f),
            dynamicResolution&&requestedDlss11==DlssMode::Off);
        UINT renderWidth=std::max(16u,UINT(std::lround(float(width)*scale)));
        UINT renderHeight=std::max(16u,UINT(std::lround(float(height)*scale)));
        if(requestedDlss11!=DlssMode::Off&&!dlssBlocked) {
            unsigned recommendedWidth=0,recommendedHeight=0;
            if(dlss11.initialize(dx11.device.Get(),dlssDirectory11)&&
                dlss11.optimalDimensions(requestedDlss11,unsigned(width),unsigned(height),
                    recommendedWidth,recommendedHeight)&&recommendedWidth>=16&&recommendedHeight>=16) {
                renderWidth=recommendedWidth;renderHeight=recommendedHeight;dlssFrame=true;
                scale=std::min(float(renderWidth)/float(width),float(renderHeight)/float(height));
            } else {
                dlssBlocked=true;dlssHistoryReady=false;
                dlssStatus11=dlss11.status()+" Native temporal anti-aliasing is active.";
            }
        }
        if(!dlssFrame&&requestedDlss11!=DlssMode::Off) {
            scale=1;renderWidth=UINT(width);renderHeight=UINT(height);
        }
        if(!allocateScene(renderWidth,renderHeight)) {
            diagnostic="Direct3D 11 could not allocate the Ultra [High] HDR scene and depth targets.";
            return false;
        }
        savedBack=dx11.back;savedColor=dx11.color;savedDepth=dx11.depth;
        savedReadDepth=dx11.waterReadDepth;savedDepthView=dx11.depthView;
        dx11.back=scene.texture.resource;dx11.color=scene.color;dx11.depth=sceneDepth;
        dx11.waterReadDepth=sceneReadDepth;dx11.depthView=sceneDepthView;
        dx11.width=renderWidth;dx11.height=renderHeight;
        ID3D11ShaderResourceView* empty[8]{};dx11.context->PSSetShaderResources(0,8,empty);
        dx11.bindMain();
        const float clear[4]{};dx11.context->ClearRenderTargetView(scene.color.Get(),clear);
        dx11.context->ClearDepthStencilView(sceneDepth.Get(),D3D11_CLEAR_DEPTH|D3D11_CLEAR_STENCIL,1,0);
        width=int(renderWidth);height=int(renderHeight);active=true;
        diagnostic="Ultra [High] HDR scene started; waiting for the camera.";
        auto& timing=timings[serial%timings.size()];
        if(timing.disjoint&&!timing.pending) {
            timing.sampled=traceEnabled11&&serial%7==0;
            if(timing.sampled) {
                timing.sample.begin(serial);
                recordingTessellation11=&timing.sample;
            }
            dx11.context->Begin(timing.disjoint.Get());dx11.context->End(timing.start.Get());timing.started=true;
        }
        return true;
    }

    bool setCamera(const float* view,const float* projection,double seconds,const void* identity) {
        if(directNeuralFrame) {
            sceneViewport=viewport11();
            if(!UltraTemporalCamera.advance(view,projection,int(sceneViewport.Width),
                    int(sceneViewport.Height),seconds,identity,false)) {
                neuralStatus11="Neural rendering received an invalid scene camera.";
                neuralHistoryReady=false;cameraReady=false;return false;
            }
            UltraTemporalObjects.begin(UltraTemporalCamera.frame,UltraTemporalCamera.history);
            UltraTemporalRecording=true;cameraReady=true;
            return true;
        }
        if(!active)return false;
        sceneViewport=viewport11();
        const UINT width=std::max(1u,UINT(sceneViewport.Width));
        const UINT height=std::max(1u,UINT(sceneViewport.Height));
        const UINT finalWidth=std::max(1u,UINT(std::lround(double(width)*outputWidth/scene.texture.width)));
        const UINT finalHeight=std::max(1u,UINT(std::lround(double(height)*outputHeight/scene.texture.height)));
        if(dlssDisplayWidth!=finalWidth||dlssDisplayHeight!=finalHeight) {
            dlssHistoryReady=false;historyReady=false;neuralHistoryReady=false;
            dlssBlocked=false;neuralBlocked=false;
            dlssDisplayWidth=finalWidth;dlssDisplayHeight=finalHeight;
            UltraTemporalCamera.valid=false;
        }
        if(dlssFrame&&!dlss11.configure(requestedDlss11,width,height,finalWidth,finalHeight)) {
            dlssFrame=false;dlssBlocked=true;dlssHistoryReady=false;
            dlssStatus11=dlss11.status()+" Native temporal anti-aliasing is active.";
        }
        if(dlssFrame) {
            const double ratio=std::max(double(finalWidth)/width,double(finalHeight)/height);
            const unsigned phases=unsigned(std::clamp(std::ceil(8.0*ratio*ratio),8.0,256.0));
            UltraTemporalCamera.setJitterPhaseCount(phases);
            dlssMipBias=std::clamp(float(std::log2(1.0/ratio))-1.f,-3.f,0.f);
        } else UltraTemporalCamera.setJitterPhaseCount(16);
        if(!UltraTemporalCamera.advance(view,projection,int(sceneViewport.Width),int(sceneViewport.Height),seconds,identity)) {
            diagnostic="The Ultra [High] camera matrices or viewport are invalid.";
            return false;
        }
        UltraTemporalObjects.begin(UltraTemporalCamera.frame,UltraTemporalCamera.history);
        matrices[1].back()=UltraTemporalCamera.projection;
        UltraTemporalRecording=true;cameraReady=true;return true;
    }

    void restore() {
        if(!active)return;
        ID3D11ShaderResourceView* empty[8]{};dx11.context->PSSetShaderResources(0,8,empty);
        dx11.context->OMSetRenderTargets(0,nullptr,nullptr);
        dx11.back=std::move(savedBack);dx11.color=std::move(savedColor);dx11.depth=std::move(savedDepth);
        dx11.waterReadDepth=std::move(savedReadDepth);dx11.depthView=std::move(savedDepthView);
        dx11.width=outputWidth;dx11.height=outputHeight;renderTargetWidth=renderTargetHeight=0;
        dx11.bindMain();active=false;UltraTemporalRecording=false;
    }

    bool allocateView(UINT width,UINT height,UINT finalWidth,UINT finalHeight) {
        if(viewWidth!=width||viewHeight!=height||!viewDepth) {
            historyReady=false;dlssHistoryReady=false;neuralHistoryReady=false;
            if(FAILED(dx11.createDepth(width,height,viewDepth,&viewDepthView))||
                FAILED(dx11.createDepth(width,height,motionDepth,nullptr)))return false;
            if(!motionTarget.allocate(width,height,DXGI_FORMAT_R32G32B32A32_FLOAT)||
                !metadata.allocate(width,height,DXGI_FORMAT_R16G16B16A16_FLOAT)||
                !work.allocate(width,height,DXGI_FORMAT_R16G16B16A16_FLOAT)||
                !atmosphere.allocate(std::max(1u,width/2),std::max(1u,height/2),DXGI_FORMAT_R16G16B16A16_FLOAT))return false;
            // # Stop at 64-pixel cells. Coarser levels merge unrelated silhouettes.
            unsigned levels=1;
            for(unsigned extent=std::max(width,height);extent>1&&levels<7;extent/=2)++levels;
            if(FAILED(dx11.texture(hierarchy,width,height,levels,D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE,DXGI_FORMAT_R32G32_FLOAT)))return false;
            hierarchyColors.clear();hierarchyMips.clear();
            for(unsigned mip=0;mip<levels;++mip) {
                ComPtr<ID3D11RenderTargetView> color;ComPtr<ID3D11ShaderResourceView> view;
                D3D11_RENDER_TARGET_VIEW_DESC target{};target.Format=DXGI_FORMAT_R32G32_FLOAT;
                target.ViewDimension=D3D11_RTV_DIMENSION_TEXTURE2D;target.Texture2D.MipSlice=mip;
                D3D11_SHADER_RESOURCE_VIEW_DESC source{};source.Format=DXGI_FORMAT_R32G32_FLOAT;
                source.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;source.Texture2D.MostDetailedMip=mip;source.Texture2D.MipLevels=1;
                if(FAILED(dx11.device->CreateRenderTargetView(hierarchy.resource.Get(),&target,color.GetAddressOf()))||
                    FAILED(dx11.device->CreateShaderResourceView(hierarchy.resource.Get(),&source,view.GetAddressOf())))return false;
                hierarchyColors.push_back(std::move(color));hierarchyMips.push_back(std::move(view));
            }
            viewWidth=width;viewHeight=height;
        }
        if(history[0].texture.width!=finalWidth||history[0].texture.height!=finalHeight||!history[0].color||
            history[1].texture.width!=finalWidth||history[1].texture.height!=finalHeight||!history[1].color) {
            const float clear[]{0,0,0,60000};
            for(auto& target:history) {
                if(!target.allocate(finalWidth,finalHeight,DXGI_FORMAT_R16G16B16A16_FLOAT))return false;
                dx11.context->ClearRenderTargetView(target.color.Get(),clear);
            }
            historyReady=false;
        }
        for(UINT level=0;level<bloom.size();++level) {
            const UINT divisor=2u<<level;
            if(!bloom[level].allocate((finalWidth+divisor-1)/divisor,(finalHeight+divisor-1)/divisor,
                DXGI_FORMAT_R16G16B16A16_FLOAT))return false;
        }
        const float initial[]{1,.18f,0,1};
        for(auto& target:exposure)if(!target.color) {
            if(!target.allocate(1,1,DXGI_FORMAT_R16G16B16A16_FLOAT))return false;
            dx11.context->ClearRenderTargetView(target.color.Get(),initial);
        }
        return true;
    }

    Dx11TemporalConstants constants(const CUltraFrame& frame,UINT finalWidth,UINT finalHeight) const {
        const auto& camera=UltraTemporalCamera;
        const auto vector=[](const std::array<float,3>& v){return Float4{v[0],v[1],v[2],0};};
        Dx11TemporalConstants result{};
        result.projection=camera.projection;result.inverseProjection=camera.inverseProjection;
        result.inverseViewProjection=camera.inverseViewProjection;result.previousViewProjection=camera.previousViewProjection;
        result.view=camera.view;result.previousView=camera.previousView;result.previousProjection=camera.previousProjection;
        result.sceneRectangle={sceneViewport.TopLeftX/scene.texture.width,sceneViewport.TopLeftY/scene.texture.height,
            sceneViewport.Width/scene.texture.width,sceneViewport.Height/scene.texture.height};
        result.weather=frame.weather;result.camera=vector(frame.camera);result.sunDirection=vector(frame.sunDirection);
        result.moonDirection=vector(frame.moonDirection);result.sunColor=vector(frame.sunColor);result.moonColor=vector(frame.moonColor);
        result.horizon=vector(frame.horizon);result.zenith=vector(frame.zenith);
        result.dimensions={float(viewWidth),float(viewHeight),float(finalWidth),float(finalHeight)};
        result.frameParameters={frame.worldPerEye,std::clamp(frame.elapsed,0.f,.25f),frame.focusDistance,0};
        result.modeParameters={0,historyReady&&camera.history?1.f:0.f,frame.outdoors?1.f:0.f,frame.underwater?1.f:0.f};
        result.optics={frame.cutscene?1.f:0.f,frame.fog[0],frame.fog[1],0};
        result.jitterParameters={camera.jitterDelta[0],-camera.jitterDelta[1],camera.jitterUv[0],-camera.jitterUv[1]};
        return result;
    }

    void fullscreen(const Dx11TemporalConstants& data,const D3D11_VIEWPORT& viewport,
        ID3D11RenderTargetView* target,const std::array<ID3D11ShaderResourceView*,8>& sources,
        ID3D11DepthStencilView* depthTarget=nullptr) {
        auto* context=dx11.context.Get();
        ID3D11ShaderResourceView* empty[8]{};context->PSSetShaderResources(0,8,empty);
        if(data.modeParameters[0]==10.f) {
            ID3D11RenderTargetView* inputs[]={target,neuralMotionY.color.Get(),neuralDepth.color.Get()};
            context->OMSetRenderTargets(3,inputs,nullptr);
        } else context->OMSetRenderTargets(target?1:0,target?&target:nullptr,depthTarget);
        context->OMSetBlendState(nullptr,nullptr,UINT_MAX);
        context->OMSetDepthStencilState(depthTarget?copyTesting.Get():noTesting.Get(),0);
        context->RSSetState(dx11.fullscreenRaster.Get());context->RSSetViewports(1,&viewport);
        context->IASetInputLayout(nullptr);context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->GSSetShader(nullptr,nullptr,0);context->HSSetShader(nullptr,nullptr,0);context->DSSetShader(nullptr,nullptr,0);
        post.bind(context,&data);
        if(depthTarget)context->PSSetShader(copyDepth.Get(),nullptr,0);
        ID3D11SamplerState* samplers[]{dx11.linearClamp.Get(),pointSampler.Get()};
        context->PSSetSamplers(0,2,samplers);context->PSSetShaderResources(0,8,sources.data());
        context->Draw(3,0);
    }

    bool drawMotion(const CUltraFrame& frame,bool* hasReflectors=nullptr) {
        auto* context=dx11.context.Get();
        ID3D11ShaderResourceView* empty[8]{};context->PSSetShaderResources(0,8,empty);
        ID3D11RenderTargetView* targets[]{motionTarget.color.Get(),metadata.color.Get()};
        context->OMSetRenderTargets(2,targets,motionDepth.Get());
        const float clear[]{0,0,0,-1};
        context->ClearRenderTargetView(targets[0],clear);context->ClearRenderTargetView(targets[1],clear);
        context->ClearDepthStencilView(motionDepth.Get(),D3D11_CLEAR_DEPTH,1,0);
        const D3D11_VIEWPORT viewport{0,0,float(viewWidth),float(viewHeight),0,1};
        context->RSSetViewports(1,&viewport);context->RSSetState(dx11.fullscreenRaster.Get());
        context->OMSetDepthStencilState(motionTesting.Get(),0);context->OMSetBlendState(nullptr,nullptr,UINT_MAX);
        context->GSSetShader(nullptr,nullptr,0);context->HSSetShader(nullptr,nullptr,0);context->DSSetShader(nullptr,nullptr,0);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        for(const auto& object:UltraTemporalObjects.draws()) {
            if(object.vertices.empty()||object.vertices.size()>UINT_MAX/sizeof(CTemporalVertex))continue;
            if(FAILED(dx11.uploadStream(object.vertices.data(),UINT(object.vertices.size()*sizeof(CTemporalVertex)))))return false;
            const UINT stride=sizeof(CTemporalVertex),offset=0;
            context->IASetVertexBuffers(0,1,dx11.stream.GetAddressOf(),&stride,&offset);
            Dx11MotionConstants data{object.currentClip,object.previousClip,object.modelView,object.previousModelView,{frame.worldPerEye,0,0,0}};
            for(const auto& batch:object.batches) {
                if(!batch.count||batch.count%3||batch.first+batch.count>object.vertices.size())continue;
                if(hasReflectors&&(batch.material==1||batch.material==5))*hasReflectors=true;
                auto found=textures.find(batch.texture);
                ID3D11ShaderResourceView* diffuse=found==textures.end()?nullptr:found->second.native11.view.Get();
                if(diffuse) {
                    // # Masked geometry must cover the same pixels as its color pass.
                    auto* sampler=textureSampler11(0,&found->second,false,true,true);
                    context->PSSetSamplers(0,1,&sampler);
                }
                data.parameters[1]=diffuse?1.f:0.f;data.parameters[2]=float(batch.material);data.parameters[3]=batch.alphaReference;
                motion.bind(context,&data);context->PSSetShaderResources(0,1,&diffuse);
                context->Draw(UINT(batch.count),UINT(batch.first));
            }
        }
        return true;
    }

    bool resolveDlss(Dx11TemporalConstants& data,const D3D11_VIEWPORT& inputView,
        const D3D11_VIEWPORT& finalView,Dx11TemporalTarget& destination,
        std::array<ID3D11ShaderResourceView*,8>& sources,const CUltraFrame& frame) {
        if(!dlssFrame)return false;
        if(!dlssMotion.allocate(viewWidth,viewHeight,DXGI_FORMAT_R32G32_FLOAT)||
            !dlssOutput.allocate(UINT(finalView.Width),UINT(finalView.Height),
                DXGI_FORMAT_R16G16B16A16_FLOAT,true)) {
            dlssStatus11="DLSS could not allocate its motion or output texture. Native temporal anti-aliasing is active.";
            dlssFrame=false;dlssBlocked=true;dlssHistoryReady=false;return false;
        }
        const float nativeHistoryValid=data.modeParameters[1];
        data.modeParameters[1]=dlssHistoryReady&&UltraTemporalCamera.history?1.f:0.f;
        data.modeParameters[0]=8;
        fullscreen(data,inputView,dlssMotion.color.Get(),sources);
        data.modeParameters[1]=nativeHistoryValid;
        auto* context=dx11.context.Get();
        ID3D11ShaderResourceView* empty[8]{};
        context->PSSetShaderResources(0,8,empty);
        context->OMSetRenderTargets(0,nullptr,nullptr);
        ComPtr<ID3D11Resource> depthResource;
        ComPtr<ID3D11Texture2D> depthTexture;
        viewDepth->GetResource(depthResource.GetAddressOf());
        if(FAILED(depthResource.As(&depthTexture))) {
            dlssStatus11="DLSS could not access the scene depth texture. Native temporal anti-aliasing is active.";
            dlssFrame=false;dlssBlocked=true;dlssHistoryReady=false;return false;
        }
        const auto& camera=UltraTemporalCamera;
        DlssFrameDx11 inputs;
        inputs.color=work.texture.resource.Get();inputs.depth=depthTexture.Get();
        inputs.motionVectors=dlssMotion.texture.resource.Get();inputs.output=dlssOutput.texture.resource.Get();
        inputs.jitterX=camera.jitter[0];inputs.jitterY=-camera.jitter[1];
        inputs.frameTimeMilliseconds=std::clamp(frame.elapsed*1000.f,.01f,250.f);
        inputs.reset=!dlssHistoryReady||!camera.history;
        if(!dlss11.evaluate(inputs)) {
            dlssStatus11=dlss11.status()+" Native temporal anti-aliasing is active.";
            dlssFrame=false;dlssBlocked=true;dlssHistoryReady=false;historyReady=false;
            data.modeParameters[1]=0;return false;
        }
        sources[0]=dlssOutput.texture.view.Get();data.modeParameters[0]=9;
        fullscreen(data,finalView,destination.color.Get(),sources);
        dlssHistoryReady=true;dlssLastResolved=true;
        dlssStatus11=std::string("DLSS ")+DlssModeName(requestedDlss11)+" rendered "+
            std::to_string(viewWidth)+" x "+std::to_string(viewHeight)+" -> "+
            std::to_string(UINT(finalView.Width))+" x "+std::to_string(UINT(finalView.Height))+".";
        return true;
    }

    const char* neuralPresentationName() const {
        return "full-frame RGB with adaptive detail";
    }

    void presentNeuralScene(Dx11TemporalConstants& data,const D3D11_VIEWPORT& outputView,
        bool resolved) {
        std::array<ID3D11ShaderResourceView*,8> sources{};
        sources[0]=neuralColor.texture.view.Get();
        if(resolved)sources[2]=neuralOutput.texture.view.Get();
        data.sceneRectangle={0,0,1,1};
        auto presentation=data;
        presentation.modeParameters[0]=resolved?14.f:7.f;
        // # Pass 14 uses the spare channels only in this presentation copy.
        presentation.modeParameters[1]=requestedNeuralRendering11.intensity;
        presentation.modeParameters[2]=requestedNeuralRendering11.structure;
        presentation.modeParameters[3]=float(requestedNeuralRendering11.passes);
        fullscreen(presentation,outputView,dx11.color.Get(),sources);
    }

    bool resolveNeuralRendering(Dx11TemporalConstants& data,const D3D11_VIEWPORT& finalView,
        const D3D11_VIEWPORT& outputView,std::array<ID3D11ShaderResourceView*,8>& sources,
        const CUltraFrame& frame) {
        if(!requestedNeuralRendering11.enabled||neuralBlocked)return false;
        if(!neuralRendering11.initialize(dx11.device.Get(),neuralDataDirectory11,neuralRuntimeDirectory11)) {
            neuralStatus11=neuralRendering11.status()+" The original scene is displayed.";
            neuralBlocked=true;neuralHistoryReady=false;return false;
        }
        const UINT width=UINT(finalView.Width),height=UINT(finalView.Height);
        if(neuralColor.texture.width!=width||neuralColor.texture.height!=height) {
            neuralHistoryReady=false;resetNeuralComparison();
        }
        if(!neuralColor.allocate(width,height,DXGI_FORMAT_R16G16B16A16_FLOAT)||
            !neuralDepth.allocate(width,height,DXGI_FORMAT_R32_FLOAT)||
            !neuralMotionX.allocate(width,height,DXGI_FORMAT_R32_FLOAT)||
            !neuralMotionY.allocate(width,height,DXGI_FORMAT_R32_FLOAT)||
            !neuralOutput.allocate(width,height,DXGI_FORMAT_R16G16B16A16_FLOAT)) {
            neuralStatus11="Neural rendering could not allocate its scene inputs. The original scene is displayed.";
            neuralBlocked=true;neuralHistoryReady=false;return false;
        }
        // # NR has its own history, distinct from DLAA and native TAA. Reset its motion feed on exactly the same frame as the vendor history.
        const float nativeHistoryValid=data.modeParameters[1];
        data.modeParameters[1]=neuralHistoryReady&&UltraTemporalCamera.history?1.f:0.f;
        data.modeParameters[0]=10;fullscreen(data,finalView,neuralMotionX.color.Get(),sources);
        data.modeParameters[1]=nativeHistoryValid;
        data.modeParameters[0]=6;fullscreen(data,finalView,neuralColor.color.Get(),sources);
        ID3D11ShaderResourceView* empty[8]{};
        dx11.context->PSSetShaderResources(0,8,empty);
        dx11.context->OMSetRenderTargets(0,nullptr,nullptr);
        DlssNrFrameDx11 inputs;
        inputs.color=neuralColor.texture.resource.Get();inputs.depth=neuralDepth.texture.resource.Get();
        inputs.motionX=neuralMotionX.texture.resource.Get();inputs.motionY=neuralMotionY.texture.resource.Get();
        inputs.output=neuralOutput.texture.resource.Get();
        inputs.settings=requestedNeuralRendering11;
        inputs.reset=!neuralHistoryReady||!UltraTemporalCamera.history;
        inputs.elapsedMilliseconds=std::clamp(frame.elapsed*1000.f,.01f,250.f);
        const bool resolved=neuralRendering11.evaluate(inputs);
        neuralLastResolved=resolved;neuralHistoryReady=resolved;
        if(resolved) {
            neuralStatus11=neuralRendering11.status()+": "+std::to_string(width)+" x "+std::to_string(height)+
                " in Aero Ultra [High] before the HUD ("+neuralPresentationName()+").";
        } else {
            neuralStatus11=neuralRendering11.status()+" The original scene is displayed.";
            neuralBlocked=!neuralRendering11.retryable();
        }
        presentNeuralScene(data,outputView,resolved);
        if(resolved)recordNeuralComparison(width,height,outputView);
        return true;
    }

    void resetNeuralComparison() {
        neuralComparison.Reset();neuralPresentedComparison.Reset();
        neuralComparisonPending=neuralPresentedPending=neuralPresentedMeasured=false;
        neuralSample={};neuralComparisonFrame=neuralSampleFrame=0;
    }

    void recordNeuralComparison(UINT width,UINT height,const D3D11_VIEWPORT& viewport) {
        ++neuralFrames;queueNeuralComparison(width,height,viewport);
    }

    std::string neuralComparisonStatus() const {
        std::string status=neuralStatus11;
        if(neuralFrames)status+=" Completed frames: "+std::to_string(neuralFrames)+".";
        if(neuralSampleFrame) {
            status+=" Frame "+std::to_string(neuralSampleFrame)+": "+
                std::to_string(neuralSample.rawChanged)+"/16 raw RGB points changed; "+
                std::to_string(neuralSample.rawDisplayChanged)+"/16 moved by at least 2 of 255 levels in model output.";
            if(neuralSample.rawInvalid)status+=" "+std::to_string(neuralSample.rawInvalid)+" raw points were non-finite.";
            if(neuralPresentedMeasured)status+=" Shown before HUD: "+
                std::to_string(neuralSample.presentedChanged)+"/16 points moved by at least 2 levels (peak "+
                std::to_string(neuralSample.presentedPeak)+"/255).";
            else status+=" The displayed RGB comparison is unavailable for this sample.";
        } else if(neuralComparisonPending)status+=" Neural output comparison pending.";
        return status;
    }

    // # Map only the sample pixels, and never stall a frame for diagnostics.
    void pollNeuralComparison() {
        if(!neuralComparisonPending||!neuralComparison)return;
        auto* context=dx11.context.Get();
        D3D11_MAPPED_SUBRESOURCE raw{},presented{};
        const HRESULT rawResult=context->Map(neuralComparison.Get(),0,D3D11_MAP_READ,
            D3D11_MAP_FLAG_DO_NOT_WAIT,&raw);
        if(rawResult==DXGI_ERROR_WAS_STILL_DRAWING)return;
        if(FAILED(rawResult)) {
            neuralComparisonPending=neuralPresentedPending=false;return;
        }
        bool hasPresented=false;
        if(neuralPresentedPending) {
            const HRESULT presentedResult=context->Map(neuralPresentedComparison.Get(),0,D3D11_MAP_READ,
                D3D11_MAP_FLAG_DO_NOT_WAIT,&presented);
            if(presentedResult==DXGI_ERROR_WAS_STILL_DRAWING) {
                context->Unmap(neuralComparison.Get(),0);return;
            }
            hasPresented=SUCCEEDED(presentedResult);
        }
        neuralComparisonPending=neuralPresentedPending=false;
        neuralPresentedMeasured=hasPresented;
        const auto* input=static_cast<const unsigned char*>(raw.pData);
        const auto* output=input+raw.RowPitch;
        const auto* display=hasPresented?static_cast<const unsigned char*>(presented.pData):nullptr;
        neuralSample={};neuralSampleFrame=neuralComparisonFrame;
        for(unsigned sample=0;sample<NrComparison::sampleCount;++sample)
            neuralSample.measure(input+sample*8,output+sample*8,display?display+sample*4:nullptr);
        if(hasPresented)context->Unmap(neuralPresentedComparison.Get(),0);
        context->Unmap(neuralComparison.Get(),0);
    }

    void queueNeuralComparison(UINT width,UINT height,const D3D11_VIEWPORT& viewport) {
        if(neuralComparisonPending)return;
        if(neuralComparisonFrame&&neuralFrames-neuralComparisonFrame<120)return;
        const auto allocate=[&](ComPtr<ID3D11Texture2D>& staging,UINT rows,DXGI_FORMAT format) {
            if(staging)return true;
            D3D11_TEXTURE2D_DESC description{};
            description.Width=NrComparison::sampleCount;
            description.Height=rows;description.MipLevels=1;description.ArraySize=1;
            description.Format=format;description.SampleDesc.Count=1;
            description.Usage=D3D11_USAGE_STAGING;description.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            return SUCCEEDED(dx11.device->CreateTexture2D(&description,nullptr,staging.GetAddressOf()));
        };
        if(!allocate(neuralComparison,2,DXGI_FORMAT_R16G16B16A16_FLOAT))return;
        D3D11_TEXTURE2D_DESC back{};
        D3D11_RENDER_TARGET_VIEW_DESC color{};
        if(dx11.back)dx11.back->GetDesc(&back);
        if(dx11.color)dx11.color->GetDesc(&color);
        std::array<UINT,NrComparison::side> x{},y{},sourceX{},sourceY{};
        bool capture=back.Format==DXGI_FORMAT_R8G8B8A8_UNORM&&
            color.Format==DXGI_FORMAT_R8G8B8A8_UNORM&&back.SampleDesc.Count==1;
        if(capture)for(unsigned i=0;i<NrComparison::side;++i) {
            if(!NrComparison::axisSample(i,viewport.TopLeftX,viewport.Width,width,back.Width,x[i],sourceX[i])||
                !NrComparison::axisSample(i,viewport.TopLeftY,viewport.Height,height,back.Height,y[i],sourceY[i])) {
                capture=false;break;
            }
        }
        capture=capture&&allocate(neuralPresentedComparison,1,DXGI_FORMAT_R8G8B8A8_UNORM);
        auto* context=dx11.context.Get();
        // # The post-process just wrote the real backbuffer; sample it before the host overlays the HUD, and keep the caller's saved DX state.
        if(capture)context->OMSetRenderTargets(0,nullptr,nullptr);
        for(UINT row=0;row<NrComparison::side;++row)for(UINT column=0;column<NrComparison::side;++column) {
            const UINT sx=capture?sourceX[column]:(2*column+1)*width/8;
            const UINT sy=capture?sourceY[row]:(2*row+1)*height/8;
            const D3D11_BOX region{sx,sy,0,sx+1,sy+1,1};
            const UINT sample=row*NrComparison::side+column;
            context->CopySubresourceRegion(neuralComparison.Get(),0,sample,0,0,
                neuralColor.texture.resource.Get(),0,&region);
            context->CopySubresourceRegion(neuralComparison.Get(),0,sample,1,0,
                neuralOutput.texture.resource.Get(),0,&region);
            if(capture) {
                const D3D11_BOX display{x[column],y[row],0,x[column]+1,y[row]+1,1};
                context->CopySubresourceRegion(neuralPresentedComparison.Get(),0,sample,0,0,
                    dx11.back.Get(),0,&display);
            }
        }
        neuralComparisonPending=true;neuralPresentedPending=capture;neuralComparisonFrame=neuralFrames;
    }

    bool allocateDirectNeural(UINT width,UINT height,DXGI_FORMAT format) {
        if(directNeuralCapture.width!=width||directNeuralCapture.height!=height||
            directNeuralCapture.format!=format||!directNeuralCapture.view) {
            Dx11Texture replacement;
            if(FAILED(dx11.texture(replacement,width,height,1,D3D11_BIND_SHADER_RESOURCE,format)))return false;
            directNeuralCapture=std::move(replacement);neuralHistoryReady=false;
        }
        if(viewWidth!=width||viewHeight!=height||!viewDepth||!viewDepthView||!motionDepth) {
            ComPtr<ID3D11DepthStencilView> newDepth,newMotionDepth;
            ComPtr<ID3D11ShaderResourceView> newDepthView;
            if(FAILED(dx11.createDepth(width,height,newDepth,&newDepthView))||
                FAILED(dx11.createDepth(width,height,newMotionDepth,nullptr)))return false;
            viewDepth=std::move(newDepth);viewDepthView=std::move(newDepthView);
            motionDepth=std::move(newMotionDepth);neuralHistoryReady=false;
        }
        if(neuralColor.texture.width!=width||neuralColor.texture.height!=height) {
            neuralHistoryReady=false;resetNeuralComparison();
        }
        if(!motionTarget.allocate(width,height,DXGI_FORMAT_R32G32B32A32_FLOAT)||
            !metadata.allocate(width,height,DXGI_FORMAT_R16G16B16A16_FLOAT)||
            !neuralColor.allocate(width,height,DXGI_FORMAT_R16G16B16A16_FLOAT)||
            !neuralDepth.allocate(width,height,DXGI_FORMAT_R32_FLOAT)||
            !neuralMotionX.allocate(width,height,DXGI_FORMAT_R32_FLOAT)||
            !neuralMotionY.allocate(width,height,DXGI_FORMAT_R32_FLOAT)||
            !neuralOutput.allocate(width,height,DXGI_FORMAT_R16G16B16A16_FLOAT))return false;
        viewWidth=width;viewHeight=height;
        return true;
    }

    bool finishDirectNeural(const CUltraFrame& frame) {
        directNeuralFrame=false;UltraTemporalRecording=false;
        neuralLastResolved=false;lastResolved=false;
        const auto fallback=[&](const std::string& reason,bool block=false) {
            neuralHistoryReady=false;cameraReady=false;neuralBlocked=block;
            neuralStatus11=reason+" The native scene is displayed.";
            diagnostic="Direct3D 11 direct gameplay; NR did not process this frame.";
            return false;
        };
        if(!cameraReady)return fallback("Neural rendering did not receive a valid scene camera.");
        cameraReady=false;
        D3D11_TEXTURE2D_DESC backDescription{};
        dx11.back->GetDesc(&backDescription);
        const UINT width=UINT(sceneViewport.Width),height=UINT(sceneViewport.Height);
        const UINT left=UINT(sceneViewport.TopLeftX),top=UINT(sceneViewport.TopLeftY);
        if(width<64||height<32||left+width>backDescription.Width||top+height>backDescription.Height||
            backDescription.SampleDesc.Count!=1||backDescription.Format!=DXGI_FORMAT_R8G8B8A8_UNORM)
            return fallback("Neural rendering requires a valid native SDR scene rectangle.");
        if(!neuralRendering11.initialize(dx11.device.Get(),neuralDataDirectory11,neuralRuntimeDirectory11))
            return fallback(neuralRendering11.status(),true);
        if(!allocateDirectNeural(width,height,backDescription.Format))
            return fallback("Neural rendering could not allocate the native scene inputs.",true);
        Dx11TemporalSavedState previous(dx11.context.Get());
        auto* context=dx11.context.Get();
        ID3D11ShaderResourceView* empty[8]{};
        context->PSSetShaderResources(0,8,empty);
        context->OMSetRenderTargets(0,nullptr,nullptr);
        const D3D11_BOX region{left,top,0,left+width,top+height,1};
        context->CopySubresourceRegion(directNeuralCapture.resource.Get(),0,0,0,0,dx11.back.Get(),0,&region);
        const D3D11_VIEWPORT inputView{0,0,float(width),float(height),0,1};
        const auto& camera=UltraTemporalCamera;
        Dx11TemporalConstants data{};
        data.projection=camera.projection;data.inverseProjection=camera.inverseProjection;
        data.inverseViewProjection=camera.inverseViewProjection;data.previousViewProjection=camera.previousViewProjection;
        data.view=camera.view;data.previousView=camera.previousView;data.previousProjection=camera.previousProjection;
        data.camera={frame.camera[0],frame.camera[1],frame.camera[2],0};
        data.dimensions={float(width),float(height),float(width),float(height)};
        data.frameParameters={frame.worldPerEye,std::clamp(frame.elapsed,0.f,.25f),frame.focusDistance,0};
        data.modeParameters={7,neuralHistoryReady&&camera.history?1.f:0.f,frame.outdoors?1.f:0.f,frame.underwater?1.f:0.f};
        // # Copy native color without exposure, tone mapping or temporal filtering.
        std::array<ID3D11ShaderResourceView*,8> sources{};
        data.sceneRectangle={0,0,1,1};sources[0]=directNeuralCapture.view.Get();
        fullscreen(data,inputView,neuralColor.color.Get(),sources);
        // # Crop the hardware depth to exactly the same rectangle as color.
        sources.fill(nullptr);sources[1]=dx11.depthView.Get();
        data.sceneRectangle={float(left)/backDescription.Width,float(top)/backDescription.Height,
            float(width)/backDescription.Width,float(height)/backDescription.Height};
        fullscreen(data,inputView,nullptr,sources,viewDepth.Get());
        if(!drawMotion(frame))return fallback("Neural rendering could not submit moving-object motion.");
        sources.fill(nullptr);sources[1]=viewDepthView.Get();sources[3]=motionTarget.texture.view.Get();
        data.sceneRectangle={0,0,1,1};
        data.modeParameters[1]=neuralHistoryReady&&camera.history?1.f:0.f;
        data.modeParameters[0]=10;fullscreen(data,inputView,neuralMotionX.color.Get(),sources);
        context->PSSetShaderResources(0,8,empty);
        context->OMSetRenderTargets(0,nullptr,nullptr);
        DlssNrFrameDx11 inputs;
        inputs.color=neuralColor.texture.resource.Get();inputs.depth=neuralDepth.texture.resource.Get();
        inputs.motionX=neuralMotionX.texture.resource.Get();inputs.motionY=neuralMotionY.texture.resource.Get();
        inputs.output=neuralOutput.texture.resource.Get();
        inputs.settings=requestedNeuralRendering11;
        inputs.reset=!neuralHistoryReady||!camera.history;
        inputs.elapsedMilliseconds=std::clamp(frame.elapsed*1000.f,.01f,250.f);
        if(!neuralRendering11.evaluate(inputs))
            return fallback(neuralRendering11.status(),!neuralRendering11.retryable());
        // # The original scene is the reference for the composite. Keep the swap-chain depth and the editor area outside the game viewport intact.
        presentNeuralScene(data,sceneViewport,true);
        recordNeuralComparison(width,height,sceneViewport);
        neuralLastResolved=neuralHistoryReady=lastResolved=true;
        neuralStatus11=neuralRendering11.status()+": "+std::to_string(width)+" x "+std::to_string(height)+
            " before the HUD ("+std::string(neuralPresentationName())+").";
        diagnostic="Direct3D 11 direct gameplay with neural rendering.";
        return true;
    }

    void pollStageProbe() {
        if(!stageProbePending)return;
        auto* context=dx11.context.Get();
        D3D11_MAPPED_SUBRESOURCE hdr{},sdr{};
        const HRESULT mappedHdr=context->Map(stageProbeHdr.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&hdr);
        if(mappedHdr==DXGI_ERROR_WAS_STILL_DRAWING)return;
        if(FAILED(mappedHdr)){stageProbePending=false;return;}
        const HRESULT mappedSdr=context->Map(stageProbeSdr.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&sdr);
        if(SUCCEEDED(mappedSdr)) {
            using VcsAeroStageProbe::summarize;
            const auto* levels=static_cast<const unsigned char*>(hdr.pData);
            stageProbeStatus=" Scene sample: world "+summarize(levels,true)+
                ", atmosphere/AO "+summarize(levels+hdr.RowPitch,true)+
                ", resolved "+summarize(levels+2u*hdr.RowPitch,true);
            if(stageProbeNrInput)stageProbeStatus+=", before NR "+summarize(levels+3u*hdr.RowPitch,true);
            stageProbeStatus+=", before HUD "+summarize(static_cast<const unsigned char*>(sdr.pData),false)+
                ". Scene depth: "+VcsAeroStageProbe::depthSummary(levels+hdr.RowPitch)+".";
            context->Unmap(stageProbeSdr.Get(),0);
        }
        context->Unmap(stageProbeHdr.Get(),0);
        if(mappedSdr!=DXGI_ERROR_WAS_STILL_DRAWING)stageProbePending=false;
    }

    void queueStageProbe(const D3D11_VIEWPORT& output,unsigned resolvedIndex,double seconds) {
        if(stageProbePending||!std::isfinite(seconds)||
            (seconds>=stageProbeLastAttempt&&seconds-stageProbeLastAttempt<2.0))return;
        stageProbeLastAttempt=seconds;
        D3D11_TEXTURE2D_DESC display{};
        dx11.back->GetDesc(&display);
        if(display.Format!=DXGI_FORMAT_R8G8B8A8_UNORM||display.SampleDesc.Count!=1)return;
        const auto staging=[&](auto& buffer,UINT rows,DXGI_FORMAT format) {
            if(buffer)return true;
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width=VcsAeroStageProbe::samples;desc.Height=rows;
            desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
            desc.Format=format;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            return SUCCEEDED(dx11.device->CreateTexture2D(&desc,nullptr,buffer.GetAddressOf()));
        };
        if(!staging(stageProbeHdr,4,DXGI_FORMAT_R16G16B16A16_FLOAT)||
           !staging(stageProbeSdr,1,DXGI_FORMAT_R8G8B8A8_UNORM))return;
        const auto stage=[&](const Dx11Texture& source,const D3D11_VIEWPORT& view,
            ID3D11Texture2D* target,UINT row) {
            auto* context=dx11.context.Get();
            for(UINT y=0;y<VcsAeroStageProbe::side;++y)
                for(UINT x=0;x<VcsAeroStageProbe::side;++x) {
                    unsigned tx,ty,sx,sy;
                    if(!NrComparison::axisSample(x,view.TopLeftX,view.Width,UINT(view.Width),source.width,tx,sx)||
                       !NrComparison::axisSample(y,view.TopLeftY,view.Height,UINT(view.Height),source.height,ty,sy))
                        return false;
                    const D3D11_BOX box{tx,ty,0,tx+1,ty+1,1};
                    context->CopySubresourceRegion(target,0,y*VcsAeroStageProbe::side+x,row,0,
                        source.resource.Get(),0,&box);
                }
            return true;
        };
        const auto whole=[](const Dx11Texture& texture) {
            return D3D11_VIEWPORT{0,0,float(texture.width),float(texture.height),0,1};
        };
        auto* context=dx11.context.Get();
        ID3D11ShaderResourceView* empty[8]{};
        context->PSSetShaderResources(0,8,empty);
        context->OMSetRenderTargets(0,nullptr,nullptr);
        const auto& resolved=history[resolvedIndex].texture;
        Dx11Texture presented;
        presented.width=display.Width;presented.height=display.Height;presented.resource=dx11.back;
        stageProbeNrInput=neuralLastResolved;
        stageProbePending=stage(scene.texture,sceneViewport,stageProbeHdr.Get(),0)&&
            stage(work.texture,whole(work.texture),stageProbeHdr.Get(),1)&&
            stage(resolved,whole(resolved),stageProbeHdr.Get(),2)&&
            (!stageProbeNrInput||stage(neuralColor.texture,whole(neuralColor.texture),stageProbeHdr.Get(),3))&&
            stage(presented,output,stageProbeSdr.Get(),0);
    }

    void finishTiming() {
        recordingTessellation11=nullptr;
        auto& timing=timings[serial%timings.size()];
        if(timing.started) {
            dx11.context->End(timing.end.Get());dx11.context->End(timing.disjoint.Get());
            timing.started=false;timing.pending=true;
        }
        ++serial;
    }

    bool finish(const CUltraFrame& frame) {
        if(directNeuralFrame)return finishDirectNeural(frame);
        if(!active)return false;
        pollStageProbe();
        UltraTemporalRecording=false;
        const UINT width=std::max(1u,UINT(sceneViewport.Width)),height=std::max(1u,UINT(sceneViewport.Height));
        const UINT finalWidth=std::max(1u,UINT(std::lround(double(width)*outputWidth/scene.texture.width)));
        const UINT finalHeight=std::max(1u,UINT(std::lround(double(height)*outputHeight/scene.texture.height)));
        restore();
        bool rendered=false;
        {
            Dx11TemporalSavedState previous(dx11.context.Get());
            const bool allocated=cameraReady&&allocateView(width,height,finalWidth,finalHeight);
            if(!cameraReady)diagnostic="Ultra [High] post-processing did not receive a valid scene camera.";
            else if(!allocated)diagnostic="Direct3D 11 could not allocate the Ultra [High] motion, depth or history targets.";
            auto data=constants(frame,finalWidth,finalHeight);
            std::array<ID3D11ShaderResourceView*,8> sources{};
            sources[0]=scene.texture.view.Get();
            D3D11_VIEWPORT output{sceneViewport.TopLeftX*outputWidth/scene.texture.width,
                sceneViewport.TopLeftY*outputHeight/scene.texture.height,float(finalWidth),float(finalHeight),0,1};
            if(allocated) {
                sources[1]=sceneDepthView.Get();
                const D3D11_VIEWPORT view{0,0,float(width),float(height),0,1};
                fullscreen(data,view,nullptr,sources,viewDepth.Get());
                bool hasReflectors=false;
                if(drawMotion(frame,&hasReflectors)) {
                    sources[1]=viewDepthView.Get();sources[2]=history[historyIndex].texture.view.Get();
                    sources[3]=motionTarget.texture.view.Get();sources[4]=metadata.texture.view.Get();
                    sources[7]=exposure[exposureIndex].texture.view.Get();
                    data.frameParameters[3]=hasReflectors?float(hierarchyColors.size()-1):-1.f;
                    if(hasReflectors) {
                        data.modeParameters[0]=0;fullscreen(data,view,hierarchyColors[0].Get(),sources);
                        UINT mipWidth=width,mipHeight=height;
                        for(unsigned mip=1;mip<hierarchyColors.size();++mip) {
                            sources[5]=hierarchyMips[mip-1].Get();
                            data.dimensions[0]=float(mipWidth);data.dimensions[1]=float(mipHeight);
                            mipWidth=std::max(1u,mipWidth/2);mipHeight=std::max(1u,mipHeight/2);
                            const D3D11_VIEWPORT viewport{0,0,float(mipWidth),float(mipHeight),0,1};
                            data.modeParameters[0]=1;fullscreen(data,viewport,hierarchyColors[mip].Get(),sources);
                        }
                        sources[5]=hierarchy.view.Get();data.dimensions[0]=float(width);data.dimensions[1]=float(height);
                    }
                    const D3D11_VIEWPORT half{0,0,float(std::max(1u,width/2)),float(std::max(1u,height/2)),0,1};
                    data.modeParameters[0]=3;fullscreen(data,half,atmosphere.color.Get(),sources);
                    sources[6]=atmosphere.texture.view.Get();data.modeParameters[0]=2;fullscreen(data,view,work.color.Get(),sources);
                    sources[0]=work.texture.view.Get();data.sceneRectangle={0,0,1,1};
                    const D3D11_VIEWPORT finalView{0,0,float(finalWidth),float(finalHeight),0,1};
                    const unsigned nextHistory=1-historyIndex,nextExposure=1-exposureIndex;
                    if(!resolveDlss(data,view,finalView,history[nextHistory],sources,frame)) {
                        sources[0]=work.texture.view.Get();
                        data.modeParameters[0]=4;fullscreen(data,finalView,history[nextHistory].color.Get(),sources);
                        dlssHistoryReady=false;
                    }
                    sources[0]=history[nextHistory].texture.view.Get();
                    const D3D11_VIEWPORT one{0,0,1,1,0,1};
                    data.modeParameters[0]=5;fullscreen(data,one,exposure[nextExposure].color.Get(),sources);
                    sources[7]=exposure[nextExposure].texture.view.Get();
                    // # Reuse the history, material and atmosphere slots only after their final read.
                    for(UINT level=0;level<bloom.size();++level) {
                        const auto& target=bloom[level];
                        if(level)sources[2]=bloom[level-1].texture.view.Get();
                        const D3D11_VIEWPORT reduced{0,0,float(target.texture.width),float(target.texture.height),0,1};
                        data.modeParameters[0]=float(16+level);
                        fullscreen(data,reduced,target.color.Get(),sources);
                    }
                    sources[2]=bloom[0].texture.view.Get();
                    sources[4]=bloom[1].texture.view.Get();
                    sources[6]=bloom[2].texture.view.Get();
                    if(!resolveNeuralRendering(data,finalView,output,sources,frame)) {
                        data.modeParameters[0]=6;fullscreen(data,output,dx11.color.Get(),sources);
                    }
                    queueStageProbe(output,nextHistory,UltraTemporalCamera.previousTime);
                    historyIndex=nextHistory;exposureIndex=nextExposure;historyReady=true;rendered=true;
                } else diagnostic="Direct3D 11 could not upload the Ultra [High] actor motion geometry.";
            }
            if(!rendered) {
                data.modeParameters[0]=7;
                if(!cameraReady){data.sceneRectangle={0,0,1,1};output={0,0,float(outputWidth),float(outputHeight),0,1};}
                sources.fill(nullptr);sources[0]=scene.texture.view.Get();fullscreen(data,output,dx11.color.Get(),sources);
                historyReady=false;dlssHistoryReady=false;dlssLastResolved=false;
                neuralHistoryReady=false;neuralLastResolved=false;
            }
            state.viewport={int(std::lround(output.TopLeftX)),int(std::lround(float(outputHeight)-output.TopLeftY-output.Height)),
                int(std::lround(output.Width)),int(std::lround(output.Height))};
        }
        dx11.bindMain();const auto viewport=viewport11();dx11.context->RSSetViewports(1,&viewport);
        finishTiming();cameraReady=false;lastResolved=rendered;
        if(rendered)diagnostic=dlssLastResolved?"Ultra [High] HDR and DLSS frame rendered.":
            "Ultra [High] HDR and native temporal frame rendered.";
        if(rendered&&neuralLastResolved)diagnostic+=" NR output composited before the HUD ("+
            std::string(neuralPresentationName())+").";
        if(rendered)diagnostic+=stageProbeStatus;
        if(!rendered&&requestedNeuralRendering11.enabled)
            neuralStatus11="Neural rendering did not process this frame. "+diagnostic;
        if(!rendered&&requestedDlss11!=DlssMode::Off)
            dlssStatus11="DLSS did not render this frame. "+diagnostic;
        return rendered;
    }
};
Dx11UltraTemporal ultraTemporal11;

struct Dx11DirectSceneProbe {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11Texture2D> staged;
    bool capturedWorld=false,waiting=false;
    double last=-10.0;
    std::string report;

    void capture(bool beforeEffects,double seconds) {
        if(!dx11.device||!dx11.back||ultraTemporal11.active||ultraTemporal11.directNeuralFrame||
            environmentCaptureActive||drawingMoon11)return;
        if(device.Get()!=dx11.device.Get()) {*this={};device=dx11.device;}
        auto* context=dx11.context.Get();
        if(beforeEffects) {
            if(waiting) {
                D3D11_MAPPED_SUBRESOURCE data{};
                const HRESULT mapped=context->Map(staged.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&data);
                if(mapped==DXGI_ERROR_WAS_STILL_DRAWING)return;
                waiting=false;
                if(SUCCEEDED(mapped)) {
                    const auto* bytes=static_cast<const unsigned char*>(data.pData);
                    report="World "+VcsAeroStageProbe::summarize(bytes,false)+
                        ", before HUD "+VcsAeroStageProbe::summarize(bytes+data.RowPitch,false)+".";
                    context->Unmap(staged.Get(),0);
                }
            }
            capturedWorld=false;
            if(seconds>=last&&seconds-last<2.0)return;
            last=seconds;
        } else if(!capturedWorld)return;
        D3D11_TEXTURE2D_DESC desc{};
        dx11.back->GetDesc(&desc);
        if(desc.Format!=DXGI_FORMAT_R8G8B8A8_UNORM||desc.SampleDesc.Count!=1)return;
        const auto viewport=viewport11();
        if(!staged) {
            D3D11_TEXTURE2D_DESC staging{};
            staging.Width=VcsAeroStageProbe::samples;staging.Height=2;
            staging.MipLevels=staging.ArraySize=staging.SampleDesc.Count=1;
            staging.Format=desc.Format;staging.Usage=D3D11_USAGE_STAGING;staging.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            if(FAILED(dx11.device->CreateTexture2D(&staging,nullptr,staged.GetAddressOf())))return;
        }
        Dx11VolumeDetail::SavedState previous(context);
        ID3D11ShaderResourceView* empty[2]{};
        context->PSSetShaderResources(0,2,empty);
        context->OMSetRenderTargets(0,nullptr,nullptr);
        for(UINT y=0;y<VcsAeroStageProbe::side;++y)
            for(UINT x=0;x<VcsAeroStageProbe::side;++x) {
                unsigned tx,ty,sx,sy;
                if(!NrComparison::axisSample(x,viewport.TopLeftX,viewport.Width,UINT(viewport.Width),desc.Width,tx,sx)||
                   !NrComparison::axisSample(y,viewport.TopLeftY,viewport.Height,UINT(viewport.Height),desc.Height,ty,sy))
                    return;
                const D3D11_BOX area{tx,ty,0,tx+1,ty+1,1};
                context->CopySubresourceRegion(staged.Get(),0,y*VcsAeroStageProbe::side+x,
                    beforeEffects?0:1,0,dx11.back.Get(),0,&area);
            }
        capturedWorld=beforeEffects;
        waiting=!beforeEffects;
    }
};
Dx11DirectSceneProbe directSceneProbe11;
}

bool beginUltraFrame(int& width,int& height,float budgetMilliseconds,bool dynamicResolution) {
    return ultraTemporal11.begin(width,height,budgetMilliseconds,dynamicResolution);
}
bool beginDirectNeuralFrame() {return ultraTemporal11.beginDirectNeural();}
bool setUltraCamera(const float* view,const float* projection,double seconds,const void* scene) {
    return ultraTemporal11.setCamera(view,projection,seconds,scene);
}
bool finishUltraFrame(const CUltraFrame& frame) {return ultraTemporal11.finish(frame);}
std::string ultraFrameStatus() {return ultraTemporal11.diagnostic;}
void captureDirectSceneProbe(bool beforeEffects,double seconds) {directSceneProbe11.capture(beforeEffects,seconds);}
std::string directSceneProbeStatus() {return directSceneProbe11.report;}
void resetDirectSceneProbe() {directSceneProbe11={};}

bool ultraFrameResolved() {return ultraTemporal11.lastResolved;}
float ultraFrameScale() {return ultraTemporal11.scale;}
void setUltraDlss(DlssMode mode,const std::filesystem::path& writableAppData) {
    if(requestedDlss11==mode&&dlssDirectory11==writableAppData)return;
    if(!dlss11.shutdown()) {
        dlssStatus11=dlss11.status();
        return;
    }
    requestedDlss11=mode;dlssDirectory11=writableAppData;
    ultraTemporal11.dlssBlocked=false;ultraTemporal11.dlssFrame=false;
    ultraTemporal11.dlssHistoryReady=false;ultraTemporal11.dlssLastResolved=false;
    ultraTemporal11.historyReady=false;ultraTemporal11.dlssMipBias=0;
    ultraTemporal11.neuralHistoryReady=false;
    UltraTemporalCamera.valid=false;
    dlssStatus11=mode==DlssMode::Off?"DLSS is off.":
        "DLSS is selected; no DLSS frame has been rendered yet.";
}
std::string ultraDlssStatus() {return dlssStatus11;}
bool ultraDlssResolved() {return ultraTemporal11.dlssLastResolved;}
float ultraDlssMipBias() {return ultraTemporal11.active&&ultraTemporal11.dlssFrame?
    ultraTemporal11.dlssMipBias:0.f;}
void setUltraNeuralRendering(const CNeuralRenderingSettings& settings,
    const std::filesystem::path& writableAppData,const std::filesystem::path& runtimeDirectory) {
    const auto finiteSetting=[](float value){return std::isfinite(value)?std::clamp(value,0.f,1.f):.5f;};
    CNeuralRenderingSettings next=settings;
    next.intensity=finiteSetting(next.intensity);next.tone=finiteSetting(next.tone);
    next.structure=finiteSetting(next.structure);next.style=std::min(next.style,2u);
    next.passes=NeuralPassCount(next.passes);
    const bool passesChanged=next.passes!=requestedNeuralRendering11.passes;
    const bool lifecycleChanged=next.enabled!=requestedNeuralRendering11.enabled||
        neuralDataDirectory11!=writableAppData||neuralRuntimeDirectory11!=runtimeDirectory;
    const bool controlsChanged=passesChanged||next.intensity!=requestedNeuralRendering11.intensity||
        next.tone!=requestedNeuralRendering11.tone||next.structure!=requestedNeuralRendering11.structure||
        next.style!=requestedNeuralRendering11.style;
    if(!lifecycleChanged&&!controlsChanged)return;
    if(lifecycleChanged&&!neuralRendering11.shutdown()) {
        neuralStatus11=neuralRendering11.status();return;
    }
    requestedNeuralRendering11=next;neuralDataDirectory11=writableAppData;neuralRuntimeDirectory11=runtimeDirectory;
    ultraTemporal11.neuralHistoryReady=false;ultraTemporal11.neuralLastResolved=false;
    ultraTemporal11.resetNeuralComparison();
    if(lifecycleChanged||passesChanged)ultraTemporal11.neuralFrames=0;
    if(passesChanged)ultraTemporal11.neuralBlocked=false;
    if(lifecycleChanged) {
        ultraTemporal11.neuralBlocked=false;
        UltraTemporalCamera.reset();UltraTemporalObjects.reset();
    }
    if(!next.enabled)neuralStatus11="Neural rendering is off.";
    else if(lifecycleChanged||passesChanged)neuralStatus11="Selected output: "+
        std::string(ultraTemporal11.neuralPresentationName())+". Waiting for a frame with this output.";
}
std::string ultraNeuralRenderingStatus() {return ultraTemporal11.neuralComparisonStatus();}
bool ultraNeuralRenderingResolved() {return ultraTemporal11.neuralLastResolved;}
void resetUltraFrame() {
    recordingTessellation11=nullptr;lastTessellation11.clear();
    if(!ultraTemporal11.ownerDevice&&!ultraTemporal11.active&&!ultraTemporal11.directNeuralFrame)return;
    ultraTemporal11.directNeuralFrame=false;
    if(ultraTemporal11.active) {ultraTemporal11.restore();ultraTemporal11.finishTiming();}
    UltraTemporalRecording=false;
    UltraTemporalCamera.reset();UltraTemporalObjects.reset();
    const bool dlssStopped=dlss11.shutdown();
    const bool neuralStopped=neuralRendering11.shutdown();
    if(!dlssStopped||!neuralStopped) {
        ultraTemporal11.neuralLastResolved=false;ultraTemporal11.neuralHistoryReady=false;
        neuralStatus11=neuralRendering11.status();
        ultraTemporal11.dlssLastResolved=false;ultraTemporal11.dlssHistoryReady=false;
        dlssStatus11=dlss11.status();
        return;
    }
    dlssStatus11=requestedDlss11==DlssMode::Off?"DLSS is off.":
        "DLSS requires an active DirectX 11 Ultra [High] world frame.";
    neuralStatus11=requestedNeuralRendering11.enabled?
        "Neural rendering requires an active DirectX 11 Ultra [High] world frame.":"Neural rendering is off.";
    ultraTemporal11={};UltraTemporalRecording=false;
    UltraTemporalCamera.reset();UltraTemporalObjects.reset();
}
}

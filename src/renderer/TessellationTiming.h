// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

// # Timestamp pairs share the Ultra frame's disjoint query. Never wait for the GPU.
struct TessellationSample11 {
    struct Pair { ComPtr<ID3D11Query> start,end; };
    struct Group {
        std::array<Pair,32> queries;
        unsigned used=0,draws=0;
        uint64_t triangles=0;
        double cpu=0;
    };
    std::array<Group,3> groups;
    uint64_t frame=0;
    void begin(uint64_t number) {
        frame=number;
        for(auto& group:groups) {
            group.used=group.draws=0;
            group.triangles=0;
            group.cpu=0;
        }
    }
    std::string report(UINT64 frequency,uint64_t frameNumber) const {
        std::ostringstream out;
        out<<std::fixed<<std::setprecision(3)<<"\nTessellation draw timings ("<<frameNumber<<", sampled frame, includes shading)";
        const char* names[]={"Prepared grass","Terrain patches","Actor patches"};
        for(size_t i=0;i<groups.size();++i) {
            const auto& group=groups[i];
            out<<"\n  "<<names[i]<<": "<<group.draws<<" draws, "<<group.triangles
               <<" input triangles, CPU submission "<<group.cpu<<" ms, GPU ";
            double ms=0;
            unsigned ready=0;
            for(unsigned j=0;j<group.used;++j) {
                UINT64 a=0,b=0;
                auto& pair=group.queries[j];
                if(dx11.context->GetData(pair.end.Get(),&b,sizeof(b),D3D11_ASYNC_GETDATA_DONOTFLUSH)==S_OK&&
                   dx11.context->GetData(pair.start.Get(),&a,sizeof(a),D3D11_ASYNC_GETDATA_DONOTFLUSH)==S_OK&&b>=a) {
                    ms+=double(b-a)*1000./double(frequency);
                    ++ready;
                }
            }
            if(!ready&&group.draws)out<<"unavailable";
            else out<<ms<<" ms";
            // # Only timed part of the frame? Show how many draws actually made it into the total.
            if(ready<group.draws)out<<" (partial, "<<ready<<"/"<<group.draws<<" draws)";
        }
        return out.str();
    }
};
TessellationSample11* recordingTessellation11=nullptr;
std::string lastTessellation11;
bool traceEnabled11=false;
bool preparedGrass11=false;

template<class Draw>
void timedGeometry11(D3D11_PRIMITIVE_TOPOLOGY topology,UINT count,Draw draw) {
    const bool patch=topology==D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST;
    if(!recordingTessellation11||(!patch&&!(preparedGrass11&&preparedWorldGeometry11&&
        topology==D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST))||drawingMoon11||environmentCaptureActive) {
        draw();
        return;
    }
    auto& group=recordingTessellation11->groups[!patch?0:surfaceKind11==eShaderKind::Vehicle||
        surfaceKind11==eShaderKind::Pedestrian?2:1];
    ++group.draws;
    group.triangles+=count/3;
    TessellationSample11::Pair* pair=nullptr;
    if(group.used<group.queries.size()) {
        auto& slot=group.queries[group.used];
        D3D11_QUERY_DESC desc{D3D11_QUERY_TIMESTAMP,0};
        if(!slot.start)dx11.device->CreateQuery(&desc,slot.start.GetAddressOf());
        if(!slot.end)dx11.device->CreateQuery(&desc,slot.end.GetAddressOf());
        if(slot.start&&slot.end) {
            pair=&slot;
            ++group.used;
            dx11.context->End(pair->start.Get());
        }
    }
    auto start=std::chrono::steady_clock::now();
    draw();
    group.cpu+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    if(pair)dx11.context->End(pair->end.Get());
}

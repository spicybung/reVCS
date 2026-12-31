// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "GrassGeometry.h"
#include "src/streaming/Archive.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <limits>
#include <map>
#include <vector>

namespace {
using Vec=std::array<double,3>;
using Edge=std::pair<unsigned,unsigned>;
using Vertex=CWorldMeshVertex;
using Face=CWorldMeshTriangle;

Vec point(const Vertex& v){return {v.x,v.y,v.z};}
Vec subtract(const Vec& a,const Vec& b){return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
Vec cross(const Vec& a,const Vec& b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
double length(const Vec& a){return std::hypot(a[0],a[1],a[2]);}
double dot(const Vec& a,const Vec& b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
Vec worldPoint(const float* m,const Vertex& v) {
    Vec result{};
    for(unsigned k=0;k<3;++k)result[k]=m[12+k]+double(m[k])*v.x+double(m[k+4])*v.y+double(m[k+8])*v.z;
    return result;
}
void includePoint(CMeshBounds& bounds,const Vec& p) {
    if(!bounds.valid){bounds.minimum=bounds.maximum=p;bounds.valid=true;return;}
    for(unsigned k=0;k<3;++k){
        bounds.minimum[k]=std::min(bounds.minimum[k],p[k]);bounds.maximum[k]=std::max(bounds.maximum[k],p[k]);
    }
}
float smooth(float x){x=std::clamp(x,0.f,1.f);return x*x*(3.f-2.f*x);}
float greenWeight(const uint8_t* pixel) {
    const float red=pixel[0],green=pixel[1],blue=pixel[2];
    return smooth((green-red+1.f)/10.f)*smooth((green-blue-6.f)/18.f)*(pixel[3]/255.f);
}
double terrainNoise(double x,double y) {
    const double ix=std::floor(x),iy=std::floor(y);
    const auto fade=[](double u){return u*u*u*(u*(u*6-15)+10);};
    const auto corner=[&](double cx,double cy) {
        uint32_t h=uint32_t(int64_t(std::fmod(cx,4294967296.0)))*0x9e3779b1u;
        h^=uint32_t(int64_t(std::fmod(cy,4294967296.0)))*0x85ebca77u;
        h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x846ca68bu;h^=h>>16;
        const double a=(h&1)?cx-x:x-cx,b=(h&2)?cy-y:y-cy;
        return (h&4)?a*.92387953+b*.38268343:a*.38268343+b*.92387953;
    };
    const double u=fade(x-ix),v=fade(y-iy);
    return ((1-u)*corner(ix,iy)+u*corner(ix+1,iy))*(1-v)+
        ((1-u)*corner(ix,iy+1)+u*corner(ix+1,iy+1))*v;
}
double terrainHeight(double x,double y) {
    const double bank=terrainNoise(.19*x-.11*y+17.3,.11*x+.19*y-31.8);
    const double drift=terrainNoise(.28*y+.07*x-6.2,.28*x-.07*y+5.4);
    const double u=.62*x+.23*y+.56*drift,v=.62*y-.23*x+.62*bank;
    const double mound=terrainNoise(u+5.17,v-1.84);
    const double ridge=terrainNoise(1.37*u-1.24*v+6.92,1.24*u+1.37*v-3.21);
    const double clods=terrainNoise(2.96*v+.79*u-2.15,2.96*u-.79*v+8.81);
    // # Soft shoulders on broad banks, with shallower pockets between tufts.
    const double h=.105*bank+.178*mound+.073*(.21-std::sqrt(ridge*ridge+.005))+.055*clods;
    return h/std::sqrt(1.0+h*h/(.143*.143));
}
float materialWeight(const CGrassSlot& slot,float u,float v) {
    const auto* t=slot.texture;
    if(!slot.blend||!t)return 1;
    if(t->width<=0||t->height<=0||t->rgba.size()<size_t(t->width)*t->height*4)return 0;
    // # Wrap or clamp exactly as the native diffuse does before bilinear filtering the blend.
    auto axis=[](double value,int size,bool clamp) {
        const double f=(clamp?std::clamp(value,0.0,1.0):value-std::floor(value))*size-.5;
        const int left=int(std::floor(f));
        auto address=[&](int i){return clamp?std::clamp(i,0,size-1):(i+size)%size;};
        return std::array<float,3>{float(address(left)),float(address(left+1)),float(f-left)};
    };
    const auto x=axis(u,t->width,t->pspClampU),y=axis(v,t->height,t->pspClampV);
    float result=0;
    for(int j=0;j<2;++j)for(int i=0;i<2;++i)
        result+=(i?x[2]:1-x[2])*(j?y[2]:1-y[2])*greenWeight(t->rgba.data()+4*(size_t(y[j])*t->width+size_t(x[i])));
    return result;
}
Vertex mixVertex(const std::array<const Vertex*,3>& input,const Vec& w) {
    const auto& a=*input[0];const auto& b=*input[1];const auto& c=*input[2];
    auto value=[&](auto field){return float(a.*field*w[0]+b.*field*w[1]+c.*field*w[2]);};
    auto color=[&](auto field){return uint8_t(std::clamp(std::lround(value(field)),0l,255l));};
    Vertex v;
    v.x=value(&Vertex::x);v.y=value(&Vertex::y);v.z=value(&Vertex::z);
    v.u=value(&Vertex::u);v.v=value(&Vertex::v);
    v.red=color(&Vertex::red);v.green=color(&Vertex::green);v.blue=color(&Vertex::blue);v.alpha=color(&Vertex::alpha);
    v.hasPrelight=a.hasPrelight||b.hasPrelight||c.hasPrelight;
    v.hasPs2Color=a.hasPs2Color||b.hasPs2Color||c.hasPs2Color;
    for(int k=0;k<4;++k)v.ps2Color[k]=uint8_t(std::clamp(std::lround(
        a.ps2Color[k]*w[0]+b.ps2Color[k]*w[1]+c.ps2Color[k]*w[2]),0l,255l));
    return v;
}
struct PatchFace {
    size_t source=0;
    std::array<unsigned,3> weld{};
    std::array<bool,3> outside{};
    double minAltitude=0;
};
struct EdgeUse {
    unsigned count=0;
    uint32_t material=0;
    bool mixed=false,uvSeam=false;
    std::array<float,4> uv{};
};
bool sameEdgeUv(const std::array<float,4>& a,const std::array<float,4>& b,
    const CDirectTextureResource* texture) {
    for(unsigned k=0;k<2;++k) {
        const float first=a[k]-b[k],last=a[k+2]-b[k+2];
        const bool clamp=texture&&(k==0?texture->pspClampU:texture->pspClampV);
        if(std::abs(first-last)>1e-4f||std::abs(first-(clamp?0.f:std::round(first)))>1e-4f)return false;
    }
    return true;
}
Edge edge(unsigned a,unsigned b){return {std::min(a,b),std::max(a,b)};}
}

// # Grass - Texture names & mixed surfaces
eGrassRaster NamedGrass(const std::string& name) {
    std::string s=name;
    std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){return char(std::tolower(c));});
    if(s.find("grass")==s.npos&&s.find("lawn")==s.npos&&s.find("turf")==s.npos)return eGrassRaster::None;
    for(const char* exclude:{"blade","card","tuft","clump","plant","billboard","tree","roof","wall","sign","logo","fence"})
        if(s.find(exclude)!=s.npos)return eGrassRaster::None;
    for(const char* blend:{"blend","mix","road","path","edge","pave","dirt","mud","sand","stone","rock","asph","concr","transition"})
        if(s.find(blend)!=s.npos)return eGrassRaster::Blend;
    return eGrassRaster::Pure;
}

eGrassRaster GrassRaster(const CDirectTextureResource& t) {
    return GrassRaster(t,NamedGrass(t.name));
}

eGrassRaster GrassRaster(const CDirectTextureResource& t,eGrassRaster named) {
    if(t.width<4||t.height<4||t.rgba.size()<size_t(t.width)*size_t(t.height)*4)return eGrassRaster::None;
    uint64_t signature=14695981039346656037ull;
    unsigned green=0;int darkest=255,brightest=0;
    for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x) {
        const size_t i=(size_t((2*y+1)*t.height/16)*t.width+(2*x+1)*t.width/16)*4;
        const auto* p=t.rgba.data()+i;
        if(p[3]<235)return eGrassRaster::None;
        for(unsigned c=0;c<3;++c)signature=(signature^p[c])*1099511628211ull;
        if(greenWeight(p)>.41f){++green;darkest=std::min(darkest,int(p[1]));brightest=std::max(brightest,int(p[1]));}
    }
    // # Decoded VCS dock and Fort Baxter lawns. IDs differ in different LVZ owners.
    if((t.width==128&&t.height==128&&signature==0x8333618bdc8cc5faull)||
       (t.width==64&&t.height==64&&signature==0xccab248b6072d44dull))return eGrassRaster::Pure;
    if(named!=eGrassRaster::None)return named==eGrassRaster::Pure&&green>=8&&green<56?
        eGrassRaster::Blend:named;
    return green>=12&&brightest-darkest>=12?eGrassRaster::Candidate:eGrassRaster::None;
}

// # Grass - Splitting the ground mesh
std::shared_ptr<const CWorldMesh> TessellateGrass(
    const CWorldMesh& mesh,const CWorldPlacement& placement,
    const std::map<uint32_t,CGrassSlot>& slots,size_t extraTriangleLimit) {
    if(slots.empty()||mesh.nativeVegetation||mesh.vertices.empty()||mesh.triangles.empty()||extraTriangleLimit<3)return {};
    const auto* m=placement.matrix;
    const Vec col0{m[0],m[1],m[2]},col1{m[4],m[5],m[6]},col2{m[8],m[9],m[10]};
    const Vec inv0=cross(col1,col2),inv1=cross(col2,col0),inv2=cross(col0,col1);
    const double det=dot(col0,inv0);
    if(!std::isfinite(det)||std::abs(det)<1e-10)return {};
    const Vec localUp{inv0[2]/det,inv1[2]/det,inv2[2]/det};
    std::map<Vec,unsigned> welds;
    std::map<Edge,EdgeUse> edges;
    std::vector<PatchFace> patch;
    CMeshBounds grassBounds;
    double totalArea=0;
    for(size_t f=0;f<mesh.triangles.size();++f) {
        const auto& face=mesh.triangles[f];
        if(!slots.count(face.textureId))continue;
        const std::array<unsigned,3> idx{face.a,face.b,face.c};
        if(*std::max_element(idx.begin(),idx.end())>=mesh.vertices.size())continue;
        std::array<Vec,3> p;
        bool finiteUvs=true;
        for(unsigned k=0;k<3;++k) {
            const auto& v=mesh.vertices[idx[k]];p[k]=worldPoint(m,v);
            finiteUvs=finiteUvs&&std::isfinite(v.u)&&std::isfinite(v.v);
        }
        if(!finiteUvs)continue;
        const auto n=cross(subtract(p[1],p[0]),subtract(p[2],p[0]));const double area2=length(n);
        if(!std::isfinite(area2)||area2<.16||std::abs(n[2])<.83*area2)continue;
        PatchFace entry;entry.source=f;entry.minAltitude=std::numeric_limits<double>::max();
        for(unsigned k=0;k<3;++k){
            const Vec local=point(mesh.vertices[idx[k]]);
            entry.weld[k]=welds.emplace(local,unsigned(welds.size())).first->second;
            entry.minAltitude=std::min(entry.minAltitude,area2/length(subtract(p[(k+1)%3],p[(k+2)%3])));
        }
        if(entry.minAltitude<.16)continue;
        for(unsigned k=0;k<3;++k){
            unsigned first=(k+1)%3,last=(k+2)%3;
            if(entry.weld[first]>entry.weld[last])std::swap(first,last);
            const auto& a=mesh.vertices[idx[first]];const auto& b=mesh.vertices[idx[last]];
            const std::array<float,4> uv{a.u,a.v,b.u,b.v};
            auto& used=edges[{entry.weld[first],entry.weld[last]}];
            const auto& slot=slots.at(face.textureId);
            if(used.count) {
                used.mixed|=used.material!=face.textureId;
                if(slot.blend)used.uvSeam|=!sameEdgeUv(used.uv,uv,slot.texture);
            }else {used.uv=uv;used.material=face.textureId;}
            ++used.count;
            includePoint(grassBounds,point(mesh.vertices[idx[k]]));
        }
        totalArea+=area2*.5;
        patch.push_back(entry);
    }
    if(patch.empty())return {};
    // # Leave room for refinement where the height field curves between samples.
    const double perFace=double(extraTriangleLimit)/patch.size();
    if(perFace<3)return {};
    const double density=std::ceil(std::sqrt(totalArea/patch.size())/.85);
    const unsigned divisions=unsigned(std::clamp(std::min(density,std::sqrt(1+.42*perFace)),2.,12.));
    std::vector<bool> boundary(welds.size());
    for(auto& f:patch)for(unsigned k=0;k<3;++k){
        const unsigned a=f.weld[(k+1)%3],b=f.weld[(k+2)%3];const auto& use=edges.at(edge(a,b));
        f.outside[k]=use.count!=2||use.mixed||use.uvSeam;
        if(f.outside[k]){boundary[a]=true;boundary[b]=true;}
    }
    struct Sample {
        Vec w,position;
        unsigned weld;
        double height,coverage;
    };
    struct Split {
        unsigned uses=0;
        double priority=0;
        bool enabled=false;
    };
    struct Triangle {
        size_t patch;
        std::array<unsigned,3> points;
    };
    std::vector<Vertex> vertices(mesh.vertices.begin(),mesh.vertices.end());
    std::vector<Sample> samples;
    std::vector<Triangle> base;
    std::map<Edge,Split> splits;
    std::map<Vec,unsigned> pointIds;
    const size_t offset=vertices.size();
    bool displaced=false;
    auto vertexAt=[&](const PatchFace& entry,const Vec& w) {
        const auto& face=mesh.triangles[entry.source];
        return mixVertex({&mesh.vertices[face.a],&mesh.vertices[face.b],&mesh.vertices[face.c]},w);
    };
    auto coverage=[&](const PatchFace& entry,const Vec& w,const Vertex& v) {
        double cover=6*w[0]*w[1]*w[2];
        for(unsigned k=0;k<3;++k) {
            if(!boundary[entry.weld[k]])cover+=w[k]*w[k]*w[k];
            const double a=w[(k+1)%3],b=w[(k+2)%3];
            if(!entry.outside[k])cover+=3*a*b*(a+b);
        }
        return smooth(float(cover*7))*materialWeight(slots.at(mesh.triangles[entry.source].textureId),v.u,v.v);
    };
    std::vector<CWorldMesh::GrassRest> rest;
    auto addSample=[&](const PatchFace& entry,const Vec& w) {
        Vertex vertex=vertexAt(entry,w);
        // # Keep the original vert & both normals. We need all three when the grass flattens out in the distance.
        rest.push_back({vertex.x,vertex.y,vertex.z,vertex.nx,vertex.ny,vertex.nz,vertex.ps2Nx,vertex.ps2Ny,vertex.ps2Nz});
        const unsigned id=pointIds.emplace(point(vertex),unsigned(pointIds.size())).first->second;
        auto pos=worldPoint(m,vertex);
        const double mask=coverage(entry,w,vertex),h=terrainHeight(pos[0],pos[1])*mask;
        displaced|=std::abs(h)>.0005;
        vertex.x=float(vertex.x+h*localUp[0]);vertex.y=float(vertex.y+h*localUp[1]);vertex.z=float(vertex.z+h*localUp[2]);
        pos[2]+=h;
        includePoint(grassBounds,point(vertex));
        vertices.push_back(vertex);
        samples.push_back({w,pos,id,h,mask});
        return unsigned(samples.size()-1);
    };
    auto midpoint=[&](unsigned a,unsigned b) {
        Vec w;
        for(int k=0;k<3;++k)w[k]=.5*(samples[a].w[k]+samples[b].w[k]);
        return w;
    };
    auto span=[&](unsigned a,unsigned b) {
        const auto d=subtract(samples[a].position,samples[b].position);
        return dot(d,d);
    };
    // # Use a single decision for both sides, even across duplicate UV and prelight vertices.
    auto addBase=[&](size_t f,unsigned a,unsigned b,unsigned c) {
        const std::array<unsigned,3> ids{a,b,c};
        base.push_back({f,ids});
        for(unsigned k=0;k<3;++k) {
            const unsigned first=ids[k],last=ids[(k+1)%3];
            const auto& p=samples[first];const auto& q=samples[last];
            auto& split=splits[edge(p.weld,q.weld)];
            if(++split.uses!=1)continue;
            const double extent=std::sqrt(span(first,last));
            if(extent<.32)continue;
            const Vec w=midpoint(first,last);
            const auto v=vertexAt(patch[f],w);
            const double mask=coverage(patch[f],w,v);
            const auto center=worldPoint(m,v);
            const double actual=terrainHeight(center[0],center[1])*mask;
            const double error=std::abs(actual-.5*(p.height+q.height));
            const double grass=std::max({mask,p.coverage,q.coverage});
            // # Spend the existing split budget on bends and grass boundaries.
            const double transition=std::abs(p.coverage-q.coverage);
            split.priority=extent*(.30+.52*grass+.18*transition)+std::min(extent,20*error);
        }
    };
    base.reserve(patch.size()*divisions*divisions);
    for(size_t f=0;f<patch.size();++f) {
        std::array<std::array<unsigned,13>,13> grid{};
        for(unsigned j=0;j<=divisions;++j)for(unsigned i=0;i<=divisions-j;++i) {
            const Vec w{double(divisions-i-j)/divisions,double(i)/divisions,double(j)/divisions};
            grid[j][i]=addSample(patch[f],w);
        }
        for(unsigned j=0;j<divisions;++j)for(unsigned i=0;i<divisions-j;++i) {
            addBase(f,grid[j][i],grid[j][i+1],grid[j+1][i]);
            if(i+1<divisions-j)addBase(f,grid[j][i+1],grid[j+1][i+1],grid[j+1][i]);
        }
    }
    std::vector<Split*> ranked;
    for(auto& item:splits)if(item.second.priority>.84)ranked.push_back(&item.second);
    std::stable_sort(ranked.begin(),ranked.end(),[](const Split* a,const Split* b) {
        return a->priority>b->priority;
    });
    size_t remaining=extraTriangleLimit-(base.size()-patch.size());
    for(auto* split:ranked)if(split->uses<=remaining) {
        split->enabled=true;
        remaining-=split->uses;
    }
    std::map<Edge,unsigned> middles;
    std::vector<Face> triangles;
    triangles.reserve(mesh.triangles.size()+extraTriangleLimit-remaining);
    std::vector<Vec> normals;
    size_t source=0;
    for(const auto& triangle:base) {
        const auto& entry=patch[triangle.patch];
        while(source<entry.source)triangles.push_back(mesh.triangles[source++]);
        source=entry.source+1;
        const auto& face=mesh.triangles[entry.source];
        const auto& ids=triangle.points;
        std::array<unsigned,3> mid{};
        unsigned mask=0;
        for(unsigned k=0;k<3;++k) {
            const unsigned a=ids[k],b=ids[(k+1)%3];
            if(!splits.at(edge(samples[a].weld,samples[b].weld)).enabled)continue;
            mask|=1u<<k;
            auto found=middles.emplace(edge(a,b),0u);
            if(found.second)found.first->second=addSample(entry,midpoint(a,b));
            mid[k]=found.first->second;
        }
        normals.resize(pointIds.size());
        auto emit=[&](unsigned a,unsigned b,unsigned c) {
            const Vec& p=samples[a].position;
            Vec n=cross(subtract(samples[b].position,p),subtract(samples[c].position,p));
            if(n[2]<0)for(auto& value:n)value=-value;
            for(unsigned i:{a,b,c})for(unsigned k=0;k<3;++k)normals[samples[i].weld][k]+=n[k];
            triangles.push_back({uint32_t(offset+a),uint32_t(offset+b),uint32_t(offset+c),face.textureId,face.pspStripIndex});
        };
        if(!mask)emit(ids[0],ids[1],ids[2]);
        else if(mask==7) {
            for(unsigned k=0;k<3;++k)emit(ids[k],mid[k],mid[(k+2)%3]);
            emit(mid[0],mid[1],mid[2]);
        } else if(mask==1||mask==2||mask==4) {
            const unsigned k=mask==1?0:mask==2?1:2;
            emit(ids[k],mid[k],ids[(k+2)%3]);
            emit(mid[k],ids[(k+1)%3],ids[(k+2)%3]);
        } else {
            // # Two split edges meet at b. Triangulate the remaining quad along its shorter diagonal.
            const unsigned k=mask==3?0:mask==6?1:2;
            const unsigned a=ids[k],b=ids[(k+1)%3],c=ids[(k+2)%3],u=mid[k],v=mid[(k+1)%3];
            emit(u,b,v);
            if(span(a,v)<span(u,c)){emit(a,u,v);emit(a,v,c);}
            else {emit(a,u,c);emit(u,v,c);}
        }
    }
    while(source<mesh.triangles.size())triangles.push_back(mesh.triangles[source++]);
    if(!displaced)return {};
    for(size_t i=0;i<samples.size();++i) {
        const Vec& n=normals[samples[i].weld];
        const Vec local{dot(n,col0),dot(n,col1),dot(n,col2)};
        const double norm=length(local);
        if(!(norm>1e-12))continue;
        auto& v=vertices[offset+i];
        v.nx=v.ps2Nx=float(local[0]/norm);v.ny=v.ps2Ny=float(local[1]/norm);v.nz=v.ps2Nz=float(local[2]/norm);
    }
    auto result=std::make_shared<CWorldMesh>(mesh);
    result->grassRest=std::move(rest);
    result->grassTerrain.reset();result->roundedTrunk.reset();result->grassTessellated=true;
    for(const auto& entry:patch)
        result->preparedGrassMaterials.insert(mesh.triangles[entry.source].textureId);
    result->bounds=MeshBounds(vertices);result->grassBounds=grassBounds;
    result->vertices=std::move(vertices);result->triangles=std::move(triangles);
    return result;
}

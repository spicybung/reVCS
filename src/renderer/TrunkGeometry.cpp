// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "TrunkGeometry.h"
#include "src/streaming/Archive.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <limits>
#include <map>
#include <memory>
#include <numeric>
#include <set>
#include <string>
#include <vector>

bool TrunkMaterial(const std::string& model,const std::string& material) {
    const auto lower=[](std::string s) {
        for(char& c:s)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    const auto name=lower(material),owner=lower(model);
    const auto contains=[](const std::string& text,std::initializer_list<const char*> tokens) {
        for(const char* token:tokens)if(text.find(token)!=std::string::npos)return true;
        return false;
    };
    if(contains(name,{"leaf","leav","frond","rope","neon","branch","lod","billboard","canopy"}))return false;
    if(name=="kbtree3_test"||name=="nxg_prop_tree_palm2_dm_l")return true;
    if(contains(name,{"treebark","treetrunk","palmtrunk","palmbark"}))return true;
    return contains(owner,{"tree","palm","palwee","pine","oak","birch","willow","cedar","cypress"})&&
        contains(name,{"trunk","bark","wood"});
}

namespace {
using Vec=std::array<double,3>;
using Edge=std::pair<int,int>;
using Triangle=std::array<int,3>;
inline Edge edge(int a,int b){return {std::min(a,b),std::max(a,b)};}
inline Vec plus(Vec a,const Vec& b){for(int i=0;i<3;++i)a[i]+=b[i];return a;}
inline Vec minus(Vec a,const Vec& b){for(int i=0;i<3;++i)a[i]-=b[i];return a;}
inline Vec times(Vec a,double s){for(double& x:a)x*=s;return a;}
inline double dot(const Vec& a,const Vec& b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
inline double length(const Vec& a){return std::sqrt(dot(a,a));}
inline Vec unit(const Vec& a){const double n=length(a);return n>1.e-10?times(a,1/n):Vec{};}
inline Vec cross(const Vec& a,const Vec& b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
inline Vec pos(const CWorldMeshVertex& v){return {v.x,v.y,v.z};}
inline Vec blend(const std::array<Vec,3>& values,const Vec& w){
    return plus(plus(times(values[0],w[0]),times(values[1],w[1])),times(values[2],w[2]));
}
struct Ring {
    Vec center{},normal{},axis{};
    double radius=0,taper=0;
    std::vector<Vec> outline;
};
struct Face {
    std::size_t original=0;
    Triangle welded{};
};
struct Surface {
    std::vector<Ring> rings;
    struct Patch {
        std::size_t original=0;
        std::array<Vec,3> p{},centers{};
        int cap=-1,apex=-1,tip=-1;
        std::array<int,3> levels{};
    };
    std::vector<Patch> faces;
    int subdivisions=0;
};
using Edges=std::map<Edge,std::vector<int>>;

inline bool makeRing(const std::vector<int>& cycle,const std::vector<Vec>& p,Ring& r) {
    if(cycle.size()<3||cycle.size()>7)return false;
    for(int v:cycle){r.outline.push_back(p[v]);r.center=plus(r.center,p[v]);}
    r.center=times(r.center,1./cycle.size());
    for(std::size_t i=0;i<cycle.size();++i) {
        const auto a=minus(p[cycle[i]],r.center),b=minus(p[cycle[(i+1)%cycle.size()]],r.center);
        r.normal=plus(r.normal,cross(a,b));r.radius+=length(a);
    }
    r.radius/=cycle.size();r.normal=unit(r.normal);
    if(r.radius<.001||length(r.normal)<.99)return false;
    for(std::size_t i=0;i<cycle.size();++i) {
        const auto a=minus(p[cycle[i]],r.center),b=minus(p[cycle[(i+1)%cycle.size()]],r.center);
        if(length(a)<r.radius*.62||length(a)>r.radius*1.52||
            std::abs(dot(a,r.normal))>r.radius*.15||
            dot(cross(unit(a),unit(b)),r.normal)<.25)return false;
    }
    return true;
}

inline std::vector<int> cycleOf(const std::vector<int>& vertices,const std::map<int,std::vector<int>>& edges) {
    if(vertices.size()<3||vertices.size()>7)return {};
    std::vector<int> cycle;
    int current=vertices[0],previous=-1;
    do {
        if(std::find(cycle.begin(),cycle.end(),current)!=cycle.end()||cycle.size()>=vertices.size())return {};
        cycle.push_back(current);
        const auto found=edges.find(current);
        if(found==edges.end()||found->second.size()!=2)return {};
        const int next=found->second[0]==previous?found->second[1]:found->second[0];
        previous=current;current=next;
    }while(current!=vertices[0]);
    return cycle.size()==vertices.size()?cycle:std::vector<int>{};
}

inline bool tube(const std::vector<int>& component,const std::vector<Face>& faces,const std::vector<Vec>& p,
    const std::set<int>& caps,Surface& out) {
    Edges edges;
    std::map<int,std::set<int>> adjacent;
    for(int f:component)if(!caps.count(f)) {
        const auto& t=faces[f].welded;
        for(int j=0;j<3;++j){
            const int a=t[j],b=t[(j+1)%3];edges[edge(a,b)].push_back(f);
            adjacent[a].insert(b);adjacent[b].insert(a);
        }
    }
    std::map<int,std::vector<int>> border;
    for(const auto& e:edges) {
        if(e.second.size()>2)return false;
        if(e.second.size()==1){border[e.first.first].push_back(e.first.second);border[e.first.second].push_back(e.first.first);}
    }
    if(border.size()<6||border.size()>14)return false;
    for(const auto& e:border)if(e.second.size()!=2)return false;
    std::vector<int> seed{border.begin()->first};
    for(std::size_t i=0;i<seed.size();++i)for(int v:border.at(seed[i]))
        if(std::find(seed.begin(),seed.end(),v)==seed.end())seed.push_back(v);
    const int sides=int(seed.size());
    if(sides<3||sides>7||border.size()!=std::size_t(sides*2))return false;
    std::map<int,int> layer;
    auto queue=seed;
    for(int v:seed)layer[v]=0;
    for(std::size_t i=0;i<queue.size();++i)for(int v:adjacent.at(queue[i]))
        if(layer.emplace(v,layer.at(queue[i])+1).second)queue.push_back(v);
    if(queue.size()!=adjacent.size()||queue.size()%sides!=0)return false;
    const int count=int(queue.size()/sides);
    if(count<2||count>96||component.size()-caps.size()!=std::size_t(2*sides*(count-1)))return false;
    for(const auto& e:border)if(layer.at(e.first)!=0&&layer.at(e.first)!=count-1)return false;
    std::vector<std::vector<int>> levels(count);
    for(const auto& v:layer) {
        if(v.second>=count)return false;
        levels[v.second].push_back(v.first);
    }
    std::vector<Ring> rings(count);
    std::vector<std::vector<int>> ordered(count);
    double axialLength=0,meanRadius=0;
    for(int k=0;k<count;++k) {
        if(levels[k].size()!=std::size_t(sides))return false;
        std::map<int,std::vector<int>> contour;
        for(int id:levels[k])for(int neighbor:adjacent.at(id))if(layer.at(neighbor)==k)contour[id].push_back(neighbor);
        ordered[k]=cycleOf(levels[k],contour);
        if(!makeRing(ordered[k],p,rings[k]))return false;
        meanRadius+=rings[k].radius;
        if(k) {
            const auto axis=minus(rings[k].center,rings[k-1].center);
            const double span=length(axis);
            if(span<.12*std::min(rings[k].radius,rings[k-1].radius)||
                std::abs(dot(unit(axis),rings[k].normal))<.48||
                std::abs(dot(unit(axis),rings[k-1].normal))<.48)return false;
            if(k>1&&dot(axis,minus(rings[k-1].center,rings[k-2].center))<=0)return false;
            axialLength+=span;
        }
    }
    if(axialLength<2.5*meanRadius/count)return false;
    for(int k=0;k<count;++k) {
        const auto& lo=rings[std::max(0,k-1)];const auto& hi=rings[std::min(k+1,count-1)];
        const auto axis=minus(hi.center,lo.center);
        rings[k].axis=unit(axis);rings[k].taper=(hi.radius-lo.radius)/length(axis);
    }
    // # Match the longitudinal edges around each pair of rings. A shared diagonal is then split identically by both native triangles.
    std::map<int,int> column;
    for(int k=0;k<count;++k) {
        if(k) {
            std::vector<int> mapping;
            double best=std::numeric_limits<double>::infinity();
            for(int direction:{-1,1})for(int offset=0;offset<sides;++offset) {
                std::vector<int> choice(sides);double distance=0;
                for(int j=0;j<sides;++j){
                    const int a=ordered[k-1][j],b=ordered[k][(offset+direction*j+sides)%sides];
                    if(!adjacent.at(a).count(b)){distance=std::numeric_limits<double>::infinity();break;}
                    choice[j]=b;
                    const auto delta=minus(unit(minus(p[a],rings[k-1].center)),unit(minus(p[b],rings[k].center)));
                    distance+=dot(delta,delta);
                }
                if(distance<best){best=distance;mapping=std::move(choice);}
            }
            if(mapping.empty())return false;
            ordered[k]=std::move(mapping);
        }
        for(int j=0;j<sides;++j)column[ordered[k][j]]=j;
    }
    Surface result;result.rings=std::move(rings);result.subdivisions=16/sides;
    for(int f:component) {
        Surface::Patch patch;patch.original=faces[f].original;
        const auto& t=faces[f].welded;
        int minLayer=count,maxLayer=-1;
        for(int j=0;j<3;++j) {
            patch.p[j]=p[t[j]];
            const auto found=layer.find(t[j]);
            if(found==layer.end()){patch.tip=j;patch.centers[j]=patch.p[j];continue;}
            patch.levels[j]=found->second;
            minLayer=std::min(minLayer,found->second);maxLayer=std::max(maxLayer,found->second);
            patch.centers[j]=result.rings[found->second].center;
        }
        if(caps.count(f)){
            if(minLayer!=maxLayer||(minLayer!=0&&minLayer!=count-1))return false;
            patch.cap=minLayer;
            const auto& ring=result.rings[minLayer];
            if(patch.tip>=0) {
                const Vec offset=minus(patch.p[patch.tip],ring.center);
                const double along=dot(offset,ring.normal);
                if(std::abs(along)>.15*ring.radius) {
                    const auto& previous=result.rings[minLayer==0?1:count-2];
                    if(dot(unit(offset),unit(minus(ring.center,previous.center)))<.60)return false;
                    patch.cap=-1;
                }else {
                    if(length(offset)>ring.radius*.80)return false;
                    patch.tip=-1;
                }
            }
            if(patch.cap>=0)for(const auto& point:patch.p)
                if(std::abs(dot(minus(point,ring.center),ring.normal))>.15*ring.radius)return false;
        }else{
            if(maxLayer-minLayer!=1)return false;
            for(int j=0;j<3;++j)if(column.at(t[(j+1)%3])==column.at(t[(j+2)%3]))patch.apex=j;
            if(patch.apex<0)return false;
        }
        result.faces.push_back(patch);
    }
    out=std::move(result);return true;
}

// # Closed tubes can have fan or diagonally triangulated caps. Only peel whole flat end patches; the same cyclic strip validation must still succeed.
inline bool recognize(const std::vector<int>& component,const std::vector<Face>& faces,
    const std::vector<Vec>& p,const Edges& edges,Surface& out) {
    if(component.size()<6||component.size()>1024)return false;
    if(tube(component,faces,p,{},out))return true;
    int openEdges=0;
    for(int f:component)for(int j=0;j<3;++j) {
        const auto& t=faces[f].welded;
        if(edges.at(edge(t[j],t[(j+1)%3])).size()==1)++openEdges;
    }
    // # Peeling an end is only valid on a closed shell or one open low-sided ring. A leaf card already has an open outline around its entire width.
    if(openEdges>7||(openEdges>0&&openEdges<3))return false;
    std::set<int> visited;
    struct Cap{double z;std::vector<int> faces;};
    std::vector<Cap> ends;
    for(int first:component)if(visited.insert(first).second) {
        const auto& t=faces[first].welded;
        const auto n=unit(cross(minus(p[t[1]],p[t[0]]),minus(p[t[2]],p[t[0]])));
        if(std::abs(n[2])<.35)continue;
        std::vector<int> group{first};
        for(std::size_t i=0;i<group.size();++i) {
            const auto& q=faces[group[i]].welded;
            for(int j=0;j<3;++j)for(int f:edges.at(edge(q[j],q[(j+1)%3]))) {
                if(visited.count(f))continue;
                const auto& v=faces[f].welded;
                const auto fn=unit(cross(minus(p[v[1]],p[v[0]]),minus(p[v[2]],p[v[0]])));
                if(std::abs(dot(n,fn))>.99){visited.insert(f);group.push_back(f);}
            }
        }
        if(group.size()>7)continue;
        std::map<Edge,int> count;
        for(int f:group){const auto& q=faces[f].welded;for(int j=0;j<3;++j)++count[edge(q[j],q[(j+1)%3])];}
        std::map<int,std::vector<int>> perimeter;
        for(const auto& pair:count)if(pair.second==1) {
            perimeter[pair.first.first].push_back(pair.first.second);perimeter[pair.first.second].push_back(pair.first.first);
        }
        std::vector<int> v;for(const auto& a:perimeter)v.push_back(a.first);
        Ring ring;
        if(makeRing(cycleOf(v,perimeter),p,ring))ends.push_back({ring.center[2],group});
    }
    // # A single vertex above/below a ring closes a pointed trunk tip. It can sit many radii away from the last ring (Leeds veg_palm04).
    std::map<int,std::vector<int>> fans;
    for(int f:component)for(int v:faces[f].welded)fans[v].push_back(f);
    for(const auto& entry:fans) {
        if(entry.second.size()<3||entry.second.size()>7)continue;
        std::map<int,std::vector<int>> perimeter;
        for(int f:entry.second) {
            const auto& t=faces[f].welded;
            for(int j=0;j<3;++j)if(t[j]==entry.first) {
                const int a=t[(j+1)%3],b=t[(j+2)%3];
                perimeter[a].push_back(b);perimeter[b].push_back(a);
            }
        }
        std::vector<int> vertices;for(const auto& v:perimeter)vertices.push_back(v.first);
        Ring ring;
        if(!makeRing(cycleOf(vertices,perimeter),p,ring))continue;
        const Vec offset=minus(p[entry.first],ring.center);
        const double h=dot(offset,ring.normal);
        if(std::abs(h)>.15*ring.radius&&std::abs(h)>.5*length(offset))
            ends.push_back({p[entry.first][2],entry.second});
    }
    std::sort(ends.begin(),ends.end(),[](const Cap& a,const Cap& b){return a.z<b.z;});
    // # A tree tip can lean, so try a small number of low and high candidates.
    std::vector<std::size_t> trial;
    for(std::size_t i=0;i<std::min<std::size_t>(2,ends.size());++i)for(auto j:{i,ends.size()-1-i})
        if(std::find(trial.begin(),trial.end(),j)==trial.end())trial.push_back(j);
    for(std::size_t i=0;i<trial.size();++i) {
        const auto& a=ends[trial[i]].faces;
        if(tube(component,faces,p,{a.begin(),a.end()},out))return true;
        for(std::size_t j=i+1;j<trial.size();++j) {
            std::set<int> caps(a.begin(),a.end());
            const auto& b=ends[trial[j]].faces;caps.insert(b.begin(),b.end());
            if(tube(component,faces,p,caps,out))return true;
        }
    }
    return false;
}

inline std::vector<Surface> surfaces(const CWorldMesh& mesh,const std::vector<unsigned>* selected=nullptr) {
    std::vector<Surface> result;
    if(mesh.triangles.size()>65536||mesh.vertices.size()>262144)return result;
    const auto bounds=mesh.bounds.valid?mesh.bounds:MeshBounds(mesh.vertices);
    if(!bounds.valid)return result;
    const double treeHeight=bounds.maximum[2]-bounds.minimum[2];
    std::map<uint32_t,std::vector<std::size_t>> materials;
    for(std::size_t i=0;i<mesh.triangles.size();++i)materials[mesh.triangles[i].textureId].push_back(i);
    for(const auto& material:materials) {
        if(selected&&std::find(selected->begin(),selected->end(),material.first)==selected->end())continue;
        std::map<Vec,int> ids;std::vector<Vec> positions;
        Edges edges;std::vector<Face> faces;
        for(auto i:material.second) {
            const auto& t=mesh.triangles[i];Triangle id{};int count=0;
            for(auto index:{t.a,t.b,t.c}){
                if(index>=mesh.vertices.size())break;
                auto v=pos(mesh.vertices[index]);
                if(!std::isfinite(v[0])||!std::isfinite(v[1])||!std::isfinite(v[2]))break;
                const auto entry=ids.emplace(v,int(positions.size()));
                if(entry.second)positions.push_back(v);
                id[count++]=entry.first->second;
            }
            if(count!=3||id[0]==id[1]||id[0]==id[2]||id[1]==id[2])continue;
            for(int j=0;j<3;++j)edges[edge(id[j],id[(j+1)%3])].push_back(int(faces.size()));
            faces.push_back({i,id});
        }
        std::vector<bool> seen(faces.size());
        std::set<Edge> scanned;
        for(std::size_t start=0;start<faces.size();++start)if(!seen[start]) {
            std::vector<int> component{int(start)};seen[start]=true;
            for(std::size_t i=0;i<component.size();++i) {
                const auto& t=faces[component[i]].welded;
                for(int j=0;j<3;++j) {
                    const auto key=edge(t[j],t[(j+1)%3]);
                    if(!scanned.insert(key).second)continue;
                    for(int f:edges.at(key))if(!seen[f]){seen[f]=true;component.push_back(f);}
                }
            }
            Surface surface;
            if(!recognize(component,faces,positions,edges,surface))continue;
            // # Fine stems in a crown can be genuine triangular tubes too. A trunk spans the lower body of the asset, including the root.
            double lowest=std::numeric_limits<double>::max(),highest=-lowest;
            for(const auto& patch:surface.faces)for(const auto& v:patch.p){lowest=std::min(lowest,v[2]);highest=std::max(highest,v[2]);}
            if(highest-lowest>=treeHeight*.30&&lowest<=bounds.minimum[2]+treeHeight*.32)
                result.push_back(std::move(surface));
        }
    }
    return result;
}

inline Vec rounded(const Surface& s,const Surface::Patch& face,const Vec& w) {
    const auto original=blend(face.p,w);
    if(face.cap>=0) {
        const auto& ring=s.rings[face.cap];const auto radius=minus(original,ring.center);
        if(length(radius)<1.e-10)return original;
        for(std::size_t i=0;i<ring.outline.size();++i) {
            const auto a=minus(ring.outline[i],ring.center),b=minus(ring.outline[(i+1)%ring.outline.size()],ring.center);
            const double sideA=dot(cross(a,radius),ring.normal),sideB=dot(cross(radius,b),ring.normal);
            if(sideA<-.0000001||sideB<-.0000001||sideA+sideB<1.e-12)continue;
            const double t=sideA/(sideA+sideB);
            const auto intersection=plus(times(a,1-t),times(b,t));
            return plus(ring.center,times(radius,((1-t)*length(a)+t*length(b))/length(intersection)));
        }
        return original;
    }
    const Vec center=blend(face.centers,w),offset=minus(original,center);
    double radius=0;
    for(int j=0;j<3;++j)radius+=w[j]*length(minus(face.p[j],face.centers[j]));
    return plus(center,times(unit(offset),radius));
}

inline CWorldMeshVertex vertex(const std::array<const CWorldMeshVertex*,3>& src,
    const Vec& w,const Vec& p,const Vec& n) {
    CWorldMeshVertex v=*src[0];
    const auto mix=[&](auto get){return get(*src[0])*w[0]+get(*src[1])*w[1]+get(*src[2])*w[2];};
    const auto byte=[](double f){return uint8_t(std::clamp(std::lround(f),0l,255l));};
    v.x=float(p[0]);v.y=float(p[1]);v.z=float(p[2]);
    v.u=float(mix([](const auto& q){return q.u;}));v.v=float(mix([](const auto& q){return q.v;}));
    v.red=byte(mix([](const auto& q){return q.red;}));v.green=byte(mix([](const auto& q){return q.green;}));
    v.blue=byte(mix([](const auto& q){return q.blue;}));v.alpha=byte(mix([](const auto& q){return q.alpha;}));
    v.hasPrelight=mix([](const auto& q){return q.hasPrelight?1.:0.;})>.0001;
    v.hasPs2Color=mix([](const auto& q){return q.hasPs2Color?1.:0.;})>.0001;
    for(int k=0;k<4;++k)v.ps2Color[k]=byte(mix([k](const auto& q){return q.ps2Color[k];}));
    v.nx=v.ps2Nx=float(n[0]);v.ny=v.ps2Ny=float(n[1]);v.nz=v.ps2Nz=float(n[2]);return v;
}

inline Vec closestWeights(const std::array<Vec,3>& triangle,const Vec& point) {
    const auto& a=triangle[0];const auto& b=triangle[1];const auto& c=triangle[2];
    const auto ab=minus(b,a),ac=minus(c,a),ap=minus(point,a);
    const double d1=dot(ab,ap),d2=dot(ac,ap);
    if(d1<=0&&d2<=0)return {1,0,0};
    const auto bp=minus(point,b);const double d3=dot(ab,bp),d4=dot(ac,bp);
    if(d3>=0&&d4<=d3)return {0,1,0};
    const double vc=d1*d4-d3*d2;
    if(vc<=0&&d1>=0&&d3<=0){const double t=d1/(d1-d3);return {1-t,t,0};}
    const auto cp=minus(point,c);const double d5=dot(ab,cp),d6=dot(ac,cp);
    if(d6>=0&&d5<=d6)return {0,0,1};
    const double vb=d5*d2-d1*d6;
    if(vb<=0&&d2>=0&&d6<=0){const double t=d2/(d2-d6);return {1-t,0,t};}
    const double va=d3*d6-d5*d4;
    if(va<=0&&d4>=d3&&d5>=d6){const double t=(d4-d3)/((d4-d3)+(d5-d6));return {0,1-t,t};}
    const double sum=va+vb+vc;return {va/sum,vb/sum,vc/sum};
}
}

static std::shared_ptr<const CWorldMesh> roundTrunk(const CWorldMesh& source,
    const std::vector<unsigned>* materialIds) {
    const auto tubes=surfaces(source,materialIds);
    if(tubes.empty())return {};
    std::vector<const Surface*> owner(source.triangles.size(),nullptr);
    std::vector<const Surface::Patch*> patch(source.triangles.size(),nullptr);
    std::size_t outputFaces=source.triangles.size(),outputVertices=source.vertices.size();
    for(const auto& tube:tubes)for(const auto& f:tube.faces) {
        owner[f.original]=&tube;patch[f.original]=&f;
        const int n=tube.subdivisions;
        outputFaces+=(f.tip>=0?n:f.apex>=0?2*n-1:n*n)-1;
        outputVertices+=f.tip>=0?n+2:f.apex>=0?2*n+1:(n+1)*(n+2)/2;
    }
    if(outputFaces>200000||outputVertices>550000)return {};
    std::vector<CWorldMeshVertex> vertices(source.vertices.begin(),source.vertices.end());
    std::vector<CWorldMeshTriangle> faces;
    vertices.reserve(outputVertices);faces.reserve(outputFaces);
    for(std::size_t index=0;index<source.triangles.size();++index) {
        const auto& native=source.triangles[index];
        if(!owner[index]){faces.push_back(native);continue;}
        const auto& tube=*owner[index];const auto& f=*patch[index];
        const int n=tube.subdivisions;
        const std::array<const CWorldMeshVertex*,3> v{&source.vertices[native.a],&source.vertices[native.b],&source.vertices[native.c]};
        const uint32_t base=uint32_t(vertices.size());
        const auto emit=[&](const Vec& w){
            const auto p=rounded(tube,f,w);
            Vec normal=f.cap>=0?tube.rings[f.cap].normal:unit(minus(p,blend(f.centers,w)));
            if(f.tip>=0) {
                const int j=(f.tip+1)%3;
                const auto& ring=tube.rings[f.levels[j]];const auto axis=minus(f.p[f.tip],ring.center);
                if(length(normal)<.1)normal=unit(axis);
                else normal=unit(plus(normal,times(unit(axis),ring.radius/length(axis))));
            }else if(f.cap<0){
                Vec axis{};double taper=0;
                for(int j=0;j<3;++j){axis=plus(axis,times(tube.rings[f.levels[j]].axis,w[j]));taper+=tube.rings[f.levels[j]].taper*w[j];}
                axis=unit(axis);
                normal=unit(minus(normal,times(axis,dot(normal,axis)+taper)));
            }else if(dot(normal,cross(minus(f.p[1],f.p[0]),minus(f.p[2],f.p[0])))<0)normal=times(normal,-1);
            vertices.push_back(vertex(v,w,p,normal));
        };
        const auto append=[&](uint32_t a,uint32_t b,uint32_t c){faces.push_back({a,b,c,native.textureId,native.pspStripIndex});};
        if(f.tip>=0) {
            const int a=f.tip,b=(a+1)%3,c=(a+2)%3;
            Vec head{};head[a]=1;emit(head);
            for(int i=0;i<=n;++i){Vec w{};w[b]=double(n-i)/n;w[c]=double(i)/n;emit(w);}
            for(int i=0;i<n;++i)append(base,base+1+i,base+2+i);
            continue;
        }
        if(f.apex>=0) {
            const int a=f.apex,b=(a+1)%3,c=(a+2)%3;
            Vec head{};head[a]=1;emit(head);
            for(int i=1;i<=n;++i) {
                const double t=double(i)/n;Vec left{},right{};
                left[a]=right[a]=1-t;left[b]=right[c]=t;emit(left);emit(right);
                const uint32_t l=base+2*i-1,r=l+1;
                if(i==1)append(base,l,r);
                else{append(l-2,l,r-2);append(r-2,l,r);}
            }
            continue;
        }
        const auto id=[=](int i,int j){return base+uint32_t(i*(n+1)-i*(i-1)/2+j);};
        for(int i=0;i<=n;++i)for(int j=0;j<=n-i;++j)
            emit({double(n-i-j)/n,double(i)/n,double(j)/n});
        for(int i=0;i<n;++i)for(int j=0;j<n-i;++j) {
            append(id(i,j),id(i+1,j),id(i,j+1));
            if(i+j+1<n)append(id(i+1,j),id(i+1,j+1),id(i,j+1));
        }
    }
    auto mesh=std::make_shared<CWorldMesh>(source);
    mesh->roundedTrunk.reset();
    mesh->bounds=MeshBounds(vertices);
    mesh->vertices=std::move(vertices);mesh->triangles=std::move(faces);
    return mesh;
}

std::shared_ptr<const CWorldMesh> RoundTrunk(const CWorldMesh& source) {
    return roundTrunk(source,nullptr);
}

std::shared_ptr<const CWorldMesh> RoundTrunkMaterials(const CWorldMesh& source,
    const std::vector<unsigned>& materialIds) {
    return roundTrunk(source,&materialIds);
}

void FitTrunkBinding(const CWorldMesh& source,const CWorldMesh& roundedMesh,
    std::vector<CWorldMeshVertex>& binding) {
    if(binding.empty()||roundedMesh.triangles.size()<=source.triangles.size())return;
    const auto tubes=surfaces(source);
    std::size_t patches=0;
    for(const auto& tube:tubes)patches+=tube.faces.size();
    if(!patches||binding.size()>8000000/patches)return;
    for(auto& v:binding) {
        const Vec p=pos(v);double nearest=std::numeric_limits<double>::infinity();Vec correction{};
        for(const auto& tube:tubes)for(const auto& f:tube.faces) {
            if(f.cap>=0)continue;
            const auto w=closestWeights(f.p,p);const auto contact=blend(f.p,w),delta=minus(p,contact);
            const double distance=dot(delta,delta);
            const double radius=length(minus(contact,blend(f.centers,w)));
            if(distance>=nearest||distance>radius*radius*.49)continue;
            nearest=distance;
            // # The fitted surface is piecewise linear inside each subdivision.
            const int n=tube.subdivisions;
            Vec surface{};
            if(f.tip>=0){
                const int a=f.tip,b=(a+1)%3,c=(a+2)%3;const double outer=w[b]+w[c];
                if(outer<1.e-10)surface=f.p[a];
                else {
                    const double column=w[c]*n/outer;const int i=std::min(n-1,int(column));
                    Vec l{},r{};
                    l[b]=1-double(i)/n;l[c]=double(i)/n;r[b]=1-double(i+1)/n;r[c]=double(i+1)/n;
                    surface=blend({f.p[a],rounded(tube,f,l),rounded(tube,f,r)},
                        {w[a],outer*(i+1-column),outer*(column-i)});
                }
            }else{
                const int a=f.apex,b=(a+1)%3,c=(a+2)%3;
                const double t=w[b]+w[c];const int i=std::min(n-1,int(t*n));
                const double low=double(i)/n,high=double(i+1)/n;
                const Vec point{w[b],w[c],0};
                const auto evaluate=[&](const std::array<Vec,3>& corners,double& distance){
                    const Vec weights=closestWeights(corners,point),nearby=blend(corners,weights);
                    distance=dot(minus(nearby,point),minus(nearby,point));
                    std::array<Vec,3> grid;
                    for(int j=0;j<3;++j){
                        Vec bary{};bary[b]=corners[j][0];bary[c]=corners[j][1];bary[a]=1-bary[b]-bary[c];
                        grid[j]=rounded(tube,f,bary);
                    }
                    return blend(grid,weights);
                };
                double leftDistance=0;
                if(i==0)surface=evaluate({Vec{0,0,0},Vec{high,0,0},Vec{0,high,0}},leftDistance);
                else {
                    surface=evaluate({Vec{low,0,0},Vec{high,0,0},Vec{0,low,0}},leftDistance);
                    if(leftDistance>1.e-18) {
                        double rightDistance=0;
                        const auto other=evaluate({Vec{0,low,0},Vec{high,0,0},Vec{0,high,0}},rightDistance);
                        if(rightDistance<leftDistance)surface=other;
                    }
                }
            }
            correction=minus(surface,contact);
        }
        v.x+=float(correction[0]);v.y+=float(correction[1]);v.z+=float(correction[2]);
    }
}

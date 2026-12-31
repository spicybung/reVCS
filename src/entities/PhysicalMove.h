// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include <limits>
#include "src/renderer/VuTriangle.h"

namespace {
struct NativeBodyFrame {
    Point origin,forward,right,up,minimum,maximum;
    Point local(Point p) const {
        p=sub(p,origin);return {dot(p,forward),dot(p,right),dot(p,up)};
    }
};
NativeBodyFrame nativeBodyFrame(Point position,const CNativeBody& body) {
    const float c=std::cos(body.yaw*radians),s=std::sin(body.yaw*radians);
    const float cp=std::cos(body.pitch*radians),sp=std::sin(body.pitch*radians);
    const float cr=std::cos(body.roll*radians),sr=std::sin(body.roll*radians);
    NativeBodyFrame frame;
    frame.origin=position;frame.forward={c*cp,s*cp,sp};
    frame.right={-s*cr-c*sp*sr,c*cr-s*sp*sr,cp*sr};
    frame.up=cross(frame.forward,frame.right);
    frame.minimum={-body.halfLength,-body.halfWidth,body.lower};
    frame.maximum={body.halfLength,body.halfWidth,body.height};
    return frame;
}
Point nativeInstancePoint(const std::array<float,16>& m,Point p) {
    return {m[0]*p.x+m[4]*p.y+m[8]*p.z+m[12],
        m[1]*p.x+m[5]*p.y+m[9]*p.z+m[13],m[2]*p.x+m[6]*p.y+m[10]*p.z+m[14]};
}
bool nativeBodyLocalBounds(const NativeBodyFrame& frame,const std::array<float,16>& matrix,
    Point& minimum,Point& maximum) {
    const Point x{matrix[0],matrix[1],matrix[2]},y{matrix[4],matrix[5],matrix[6]},z{matrix[8],matrix[9],matrix[10]};
    const auto rx=cross(y,z),ry=cross(z,x),rz=cross(x,y);
    const float determinant=dot(x,rx);
    if(!std::isfinite(determinant)||std::fabs(determinant)<1e-8f)return false;
    const auto convert=[&](Point vector) {
        return Point{dot(vector,rx)/determinant,dot(vector,ry)/determinant,dot(vector,rz)/determinant};
    };
    const auto center=mul(add(frame.minimum,frame.maximum),.5f);
    const auto extent=mul(sub(frame.maximum,frame.minimum),.5f);
    const auto worldCenter=add(frame.origin,add(mul(frame.forward,center.x),
        add(mul(frame.right,center.y),mul(frame.up,center.z))));
    const auto localCenter=convert(sub(worldCenter,{matrix[12],matrix[13],matrix[14]}));
    const auto forward=convert(frame.forward),right=convert(frame.right),up=convert(frame.up);
    const Point radius{std::fabs(forward.x)*extent.x+std::fabs(right.x)*extent.y+std::fabs(up.x)*extent.z+.001f,
        std::fabs(forward.y)*extent.x+std::fabs(right.y)*extent.y+std::fabs(up.y)*extent.z+.001f,
        std::fabs(forward.z)*extent.x+std::fabs(right.z)*extent.y+std::fabs(up.z)*extent.z+.001f};
    minimum=sub(localCenter,radius);maximum=add(localCenter,radius);
    return finite(minimum)&&finite(maximum);
}

struct NativeBodySeparation {
    Point normal{};
    float depth=std::numeric_limits<float>::infinity();
};
bool nativeBodySeparated(const NativeBodyFrame& body,const Point* points,size_t count,Point axis,
    NativeBodySeparation* contact=nullptr) {
    const float magnitude=length(axis);
    if(magnitude<1e-7f)return false;
    axis=mul(axis,1/magnitude);
    float minimum=dot(points[0],axis),maximum=minimum;
    for(size_t i=1;i<count;++i) {
        const float value=dot(points[i],axis);minimum=std::min(minimum,value);maximum=std::max(maximum,value);
    }
    const Point center=mul(add(body.minimum,body.maximum),.5f),extent=mul(sub(body.maximum,body.minimum),.5f);
    const float projection=dot(center,axis);
    const float radius=std::fabs(axis.x)*extent.x+std::fabs(axis.y)*extent.y+std::fabs(axis.z)*extent.z;
    const float positive=maximum-(projection-radius),negative=projection+radius-minimum;
    if(maximum<=projection-radius+.00001f||minimum>=projection+radius-.00001f)return true;
    if(contact&&std::min(positive,negative)<contact->depth) {
        contact->depth=std::min(positive,negative);
        contact->normal=mul(axis,positive<negative?1.f:-1.f);
    }
    return false;
}
bool nativeBodyPolyOverlap(const NativeBodyFrame& body,const Point* points,size_t count,
    const Point* edges,size_t edgeCount,const Point* normals,size_t normalCount,
    NativeBodySeparation* contact=nullptr) {
    constexpr Point axes[]={{1,0,0},{0,1,0},{0,0,1}};
    for(const auto axis:axes)if(nativeBodySeparated(body,points,count,axis,contact))return false;
    for(size_t i=0;i<normalCount;++i)if(nativeBodySeparated(body,points,count,normals[i],contact))return false;
    for(size_t i=0;i<edgeCount;++i)for(const auto axis:axes)
        if(nativeBodySeparated(body,points,count,cross(edges[i],axis),contact))return false;
    return true;
}
void nativeBodyBoxPoints(const NativeBodyFrame& frame,const std::array<float,16>& matrix,
    Point minimum,Point maximum,Point* points) {
    for(unsigned i=0;i<8;++i)points[i]=frame.local(nativeInstancePoint(matrix,
        {i&1?maximum.x:minimum.x,i&2?maximum.y:minimum.y,i&4?maximum.z:minimum.z}));
}
bool nativeBodyBoxOverlap(const NativeBodyFrame& frame,const Point* points,NativeBodySeparation* contact=nullptr) {
    const Point edges[]={sub(points[1],points[0]),sub(points[2],points[0]),sub(points[4],points[0])};
    const Point normals[]={cross(edges[0],edges[1]),cross(edges[1],edges[2]),cross(edges[2],edges[0])};
    return nativeBodyPolyOverlap(frame,points,8,edges,3,normals,3,contact);
}
NativeCollisionCandidates nativeBodyCandidates(const CWorld& world,Point position,float radius) {
    NativeCollisionCandidates candidates;
    const bool indexed=world.collisionIndexOwner==world.instances.data()&&
        world.collisionIndexCount==world.instances.size()&&world.collisionIndexModels==world.collisionModels.size();
    if(!indexed) {
        candidates.owned.resize(world.instances.size());
        for(size_t i=0;i<candidates.owned.size();++i)candidates.owned[i]=uint32_t(i);
        return candidates;
    }
    const int32_t x0=int32_t(std::floor((position.x-radius)/CollisionCellSize));
    const int32_t x1=int32_t(std::floor((position.x+radius)/CollisionCellSize));
    const int32_t y0=int32_t(std::floor((position.y-radius)/CollisionCellSize));
    const int32_t y1=int32_t(std::floor((position.y+radius)/CollisionCellSize));
    if(x0==x1&&y0==y1)return nativeSingleCellCandidates(world,x0,y0);
    candidates.owned=world.collisionLargeInstances;
    for(int32_t y=y0;y<=y1;++y)for(int32_t x=x0;x<=x1;++x) {
        const auto found=world.collisionCells.find({x,y});
        if(found!=world.collisionCells.end())candidates.owned.insert(candidates.owned.end(),found->second.begin(),found->second.end());
    }
    std::sort(candidates.owned.begin(),candidates.owned.end());
    candidates.owned.erase(std::unique(candidates.owned.begin(),candidates.owned.end()),candidates.owned.end());
    return candidates;
}
}

static bool nativeBodyParametersValid(const Point& position,const CNativeBody& body) {
    if(!finite(position)||std::max({std::fabs(position.x),std::fabs(position.y),std::fabs(position.z)})>1e7f||
        !std::isfinite(body.yaw)||!std::isfinite(body.pitch)||!std::isfinite(body.roll)||
        !(body.halfLength>0&&body.halfLength<100&&body.halfWidth>0&&body.halfWidth<100&&
            body.height>body.lower&&body.height<100&&body.lower>-100))return false;
    return true;
}

Point nativeClosestTriangle(Point p,Point a,Point b,Point c) {
    const Point ab=sub(b,a),ac=sub(c,a),ap=sub(p,a);
    const float d1=dot(ab,ap),d2=dot(ac,ap);
    if(d1<=0&&d2<=0)return a;
    const Point bp=sub(p,b);
    const float d3=dot(ab,bp),d4=dot(ac,bp);
    if(d3>=0&&d4<=d3)return b;
    const float vc=d1*d4-d3*d2;
    if(vc<=0&&d1>=0&&d3<=0)return add(a,mul(ab,d1/(d1-d3)));
    const Point cp=sub(p,c);
    const float d5=dot(ab,cp),d6=dot(ac,cp);
    if(d6>=0&&d5<=d6)return c;
    const float vb=d5*d2-d1*d6;
    if(vb<=0&&d2>=0&&d6<=0)return add(a,mul(ac,d2/(d2-d6)));
    const float va=d3*d6-d5*d4;
    if(va<=0&&d4-d3>=0&&d5-d6>=0)return add(b,mul(sub(c,b),(d4-d3)/((d4-d3)+(d5-d6))));
    const float sum=va+vb+vc;
    if(std::fabs(sum)<1e-12f)return a;
    return add(a,add(mul(ab,vb/sum),mul(ac,vc/sum)));
}
static void nativeSphereModelBounds(const CColModel& model,
    const std::array<float,16>& matrix, Point& minimum,Point& maximum) {
    minimum={matrix[12],matrix[13],matrix[14]};maximum=minimum;
    const float low[]={model.minimum.x,model.minimum.y,model.minimum.z};
    const float high[]={model.maximum.x,model.maximum.y,model.maximum.z};
    for(unsigned axis=0;axis<3;++axis) {
        const Point direction{matrix[4*axis],matrix[4*axis+1],matrix[4*axis+2]};
        if(!(dot(direction,direction)>1e-12f))continue;
        const auto first=mul(direction,low[axis]),last=mul(direction,high[axis]);
        minimum=add(minimum,{std::min(first.x,last.x),std::min(first.y,last.y),std::min(first.z,last.z)});
        maximum=add(maximum,{std::max(first.x,last.x),std::max(first.y,last.y),std::max(first.z,last.z)});
    }
}
void PrepareNativeSphereRegion(CNativeSphereRegion& region,const CWorld& world,
    Point minimum,Point maximum,bool liveScriptObjects,float sectorRadius) {
    region.world=nullptr;region.instances.clear();region.obstacles.clear();region.scriptObjects.clear();
    region.overlappingInstances.clear();
    region.sectorOrder.clear();
    region.sectorRectangle={-1,-1,-1,-1};
    region.liveScriptObjects=liveScriptObjects;
    region.collisionRevision=world.collisionRevision;
    if(!finite(minimum)||!finite(maximum))return;
    const auto center=mul(add(minimum,maximum),.5f);
    const auto span=sub(maximum,minimum);
    if(span.x<0||span.y<0||span.z<0||std::max({span.x,span.y,span.z})>(liveScriptObjects?128.f:40.f)||
        std::max({std::fabs(center.x),std::fabs(center.y),std::fabs(center.z)})>1e6f)return;
    region.world=&world;region.minimum=minimum;region.maximum=maximum;
    const auto candidates=nativeBodyCandidates(world,center,std::max(span.x,span.y)*.5f+.01f);
    region.instances.reserve(candidates.values().size());
    const auto outside=[&](Point low,Point high) {
        return high.x<minimum.x||low.x>maximum.x||high.y<minimum.y||low.y>maximum.y||
            high.z<minimum.z||low.z>maximum.z;
    };
    for(uint32_t index:candidates.values()) {
        if(index>=world.instances.size())continue;
        const auto& instance=world.instances[index];
        const auto found=world.collisionModels.find(instance.modelId);
        if(found==world.collisionModels.end())continue;
        const auto& model=found->second;
        const auto& matrix=instance.matrix;
        auto& entry=region.instances.emplace_back();entry.index=index;
        nativeSphereModelBounds(model,matrix,entry.minimum,entry.maximum);
        entry.overlaps=!outside(entry.minimum,entry.maximum);
        if(!entry.overlaps) {
            if(liveScriptObjects)region.instances.pop_back();
            continue;
        }
        if(liveScriptObjects)region.overlappingInstances.push_back(index);
        const bool solids=!model.boxes.empty()||!model.spheres.empty();
        if(solids&&!liveScriptObjects)region.obstacles.push_back({entry.minimum,entry.maximum});
        if(model.triangles.empty())continue;
        entry.filteredTriangles=true;
        for(const auto& triangle:model.triangles) {
            if(triangle.vertices[0]>=model.vertices.size()||triangle.vertices[1]>=model.vertices.size()||
                triangle.vertices[2]>=model.vertices.size())continue;
            const auto a=nativeInstancePoint(matrix,model.vertices[triangle.vertices[0]]);
            const auto b=nativeInstancePoint(matrix,model.vertices[triangle.vertices[1]]);
            const auto c=nativeInstancePoint(matrix,model.vertices[triangle.vertices[2]]);
            const Point low{std::min({a.x,b.x,c.x}),std::min({a.y,b.y,c.y}),std::min({a.z,b.z,c.z})};
            const Point high{std::max({a.x,b.x,c.x}),std::max({a.y,b.y,c.y}),std::max({a.z,b.z,c.z})};
            if(outside(low,high))continue;
            entry.triangles.push_back({triangle,a,b,c});
            if(!solids&&!liveScriptObjects)region.obstacles.push_back({low,high});
        }
    }
    std::sort(region.instances.begin(),region.instances.end(),[](const auto& a,const auto& b){return a.index<b.index;});
    if(liveScriptObjects) {
        if(sectorRadius>0 && std::isfinite(sectorRadius)) {
            const float x0=center.x-sectorRadius,y0=center.y-sectorRadius;
            const float x1=center.x+sectorRadius,y1=center.y+sectorRadius;
            region.sectorRectangle=NativeSectorRectangle(world.paths.vcs,x0,y0,x1,y1);
            region.sectorOrder=OrderNativeSectorCandidates(world,x0,y0,x1,y1,region.overlappingInstances);
        }
        return;
    }
    if(!world.scriptEnvironment)return;
    const auto& objects=world.scriptEnvironment->objects;
    for(size_t index=0;index<objects.size();++index) {
        const auto& object=objects[index];
        if(object.model<0||!object.collisionEnabled)continue;
        const auto found=world.collisionModels.find(uint32_t(object.model));
        if(found==world.collisionModels.end())continue;
        const auto matrix=ScriptObjectMatrix(object.x,object.y,object.z,object.rotationX,object.rotationY,object.heading);
        Point low,high;
        nativeSphereModelBounds(found->second,matrix,low,high);
        if(!finite(low)||!finite(high)){region.world=nullptr;return;}
        if(outside(low,high))continue;
        region.scriptObjects.push_back(index);
        region.obstacles.push_back({low,high});
    }
}

template<bool validateScriptSpheres=false>
bool nativeVehicleSpheresClear(Point position,const CNativeBody& body,
    const CColModel& model,const std::array<float,16>& matrix,
    bool groundContacts=false,float* groundLift=nullptr,CNativeContact* output=nullptr,
    float sphereInset=.002f,
    const CNativeSphereRegion::Instance* prepared=nullptr) {
    const bool retailRoad=body.collectRoadContacts;
    const bool useVuTriangles=retailRoad&&!body.pspCollision&&VcsVuTriangle::rigid(matrix);
    const bool collect=output&&retailRoad;
    bool blocked=false;
    bool sphereSelected=false;
    float closestDistanceSquared=1.0e24f;
    CNativeContactPoint sphereContact;
    std::vector<CNativeContactPoint> contacts;
    const auto wheelStepContact=[&](Point point,Point normal,float depth,bool spherePair) {
        return groundContacts&&!spherePair&&body.wheelStepModel==&model&&
            body.wheelStepMaximumLift>0&&normal.z>.05f&&
            std::fabs(point.z-body.wheelStepTop)<=body.wheelStepTolerance&&
            depth/normal.z<=body.wheelStepMaximumLift;
    };
    const auto publishContact=[&](Point point,Point normal,float depth,uint8_t surfaceA,uint8_t surfaceB,
        bool spherePair=false,uint8_t pieceA=0,uint8_t pieceB=0) {
        const bool valid=finite(point)&&finite(normal)&&length(normal)>.99f&&
            std::isfinite(depth)&&(retailRoad?depth>=0:depth>0);
        const bool wheelStep=valid&&wheelStepContact(point,normal,depth,spherePair);
        const bool supporting=valid&&!spherePair&&groundContacts&&
            ((normal.z>.65f&&depth<.5f)||wheelStep);
        if(supporting) {
            const float lift=depth/normal.z;
            if(output&&!blocked&&(!groundLift||lift>*groundLift)) {
                *output={point,wheelStep?body.wheelStepNormal:normal,true,depth};
                output->surfaceA=surfaceA;output->surfaceB=surfaceB;
                output->pieceA=pieceA;output->pieceB=pieceB;
            }
            if(groundLift)*groundLift=std::max(*groundLift,lift);
            return false;
        }
        if(output&&valid&&(!blocked||!output->valid)) {
            *output={point,normal,true,depth};
            output->surfaceA=surfaceA;output->surfaceB=surfaceB;
                output->pieceA=pieceA;output->pieceB=pieceB;
        }
        blocked=true;
        return true;
    };
    bool selectedSpherePair=false;
    unsigned generatedContacts=0;
    const auto registerContact=[&](Point point,Point normal,float depth,uint8_t surfaceA,uint8_t surfaceB,
        float distanceSquared,bool triangle=false,bool embedded=false,bool spherePair=false,uint8_t pieceA=0,uint8_t pieceB=0) {
        if(!retailRoad)return publishContact(point,normal,depth,surfaceA,surfaceB,spherePair,pieceA,pieceB);
        if(!finite(point)||!finite(normal)||length(normal)<.99f||!std::isfinite(depth)||depth<0)return false;
        if(triangle) {
            if(sphereSelected&&!(depth>sphereContact.penetration))return false;
        } else {
            if(!(distanceSquared<closestDistanceSquared))return false;
            // # The inside-box branches do not update the shared distance.
            if(!embedded)closestDistanceSquared=distanceSquared;
        }
        sphereContact={point,normal,depth,surfaceA,surfaceB,pieceA,pieceB};
        sphereSelected=true;
        selectedSpherePair=spherePair;
        return false;
    };
    const auto contact=[&](Point center,Point closest,float radius,uint8_t surfaceA,uint8_t surfaceB,
        bool triangle=false,uint8_t pieceA=0,uint8_t pieceB=0) {
        const Point delta=sub(center,closest);const float distance=length(delta);
        if(distance>=radius)return false;
        // # A coincident point has no geometric normal; it can block movement but must not introduce an arbitrary upward collision force.
        const Point normal=distance>1e-6f?mul(delta,1.0f/distance):Point{};
        return registerContact(closest,normal,radius-distance,surfaceA,surfaceB,distance*distance,triangle,false,false,pieceA,pieceB);
    };
    const Point axes[]={{matrix[0],matrix[1],matrix[2]},
        {matrix[4],matrix[5],matrix[6]},{matrix[8],matrix[9],matrix[10]}};
    const float squaredLengths[]={dot(axes[0],axes[0]),dot(axes[1],axes[1]),dot(axes[2],axes[2])};
    const float scale=model.spheres.empty()?0.0f:
        std::sqrt(std::max({squaredLengths[0],squaredLengths[1],squaredLengths[2]}));
    Point worldMinimum{},worldMaximum{};
    if(prepared) {
        worldMinimum=prepared->minimum;
        worldMaximum=prepared->maximum;
    } else nativeSphereModelBounds(model,matrix,worldMinimum,worldMaximum);
    Point inverseX{},inverseY{},inverseZ{},inverseExtent{};
    float determinant=0;
    bool triangleBounds=false,triangleBoundsPrepared=false;
    const auto sphereBounds=[&](Point center,float radius,Point& localCenter,Point& minimum,Point& maximum) {
        const auto offset=sub(center,{matrix[12],matrix[13],matrix[14]});
        localCenter={dot(offset,inverseX)/determinant,dot(offset,inverseY)/determinant,
            dot(offset,inverseZ)/determinant};
        const auto extent=add(mul(inverseExtent,radius),{.001f,.001f,.001f});
        minimum=sub(localCenter,extent);maximum=add(localCenter,extent);
    };
    const auto* nearby=prepared&&prepared->filteredTriangles?&prepared->triangles:nullptr;
    std::vector<CNativeSphereRegion::Triangle> vehicleTriangles;
    for(const auto& sphere:body.collision->spheres) {
        if(sphere.radius<=0)continue;
        sphereContact={};sphereSelected=false;selectedSpherePair=false;closestDistanceSquared=1.0e24f;
        const Point center=add(position,nativeInstancePoint(body.collisionTransform,sphere.center));
        if constexpr(validateScriptSpheres) {
            if(!std::isfinite(sphere.radius)||sphere.radius>=100.0f||!finite(center)||
                std::max({std::fabs(center.x),std::fabs(center.y),std::fabs(center.z)})>1e7f)continue;
        }
        const float radius=std::max(0.0f,sphere.radius-(retailRoad?0.0f:sphereInset));
        const float reach=radius+.001f;
        if(center.x-worldMaximum.x>reach||worldMinimum.x-center.x>reach||
            center.y-worldMaximum.y>reach||worldMinimum.y-center.y>reach||
            center.z-worldMaximum.z>reach||worldMinimum.z-center.z>reach)continue;
        const Point origin{matrix[12],matrix[13],matrix[14]};
        const auto relative=sub(center,origin);
        // # All target boxes share this instance basis and the same source sphere.
        float coordinates[3]{};
        for(size_t axis=0;axis<3;++axis)if(!(squaredLengths[axis]<=1e-12f))
            coordinates[axis]=dot(relative,axes[axis])/squaredLengths[axis];
        const auto closestBox=[&](Point minimum,Point maximum) {
            const float low[]={minimum.x,minimum.y,minimum.z},high[]={maximum.x,maximum.y,maximum.z};
            Point closest=origin;
            for(size_t axis=0;axis<3;++axis)if(squaredLengths[axis]>1e-12f) {
                const float value=std::clamp(coordinates[axis],low[axis],high[axis]);
                closest.x+=axes[axis].x*value;
                closest.y+=axes[axis].y*value;
                closest.z+=axes[axis].z*value;
            }
            return closest;
        };
        if(length(sub(center,closestBox(model.minimum,model.maximum)))>=radius)continue;
        const auto processOtherSpheres=[&]() {
            for(const auto& other:model.spheres) {
                const Point otherCenter=nativeInstancePoint(matrix,other.center);
                const float otherRadius=other.radius*scale;
                const Point delta=sub(center,otherCenter);
                const float separation=length(delta);
                if(separation>=radius+otherRadius)continue;
                if(retailRoad&&separation==0)continue; // VCS 0x128FD0 rejects coincident centres.
                const Point normal=separation>0?mul(delta,1.0f/separation):Point{};
                const float distance=std::max(0.0f,separation-otherRadius);
                const Point point=retailRoad?sub(center,mul(normal,distance)):
                    add(otherCenter,mul(normal,otherRadius));
                const float depth=radius+otherRadius-separation;
                if(registerContact(point,normal,depth,sphere.surface,other.surface,
                    distance*distance,false,false,true,sphere.piece,other.piece))return true;
            }
            return false;
        };
        if(retailRoad)processOtherSpheres();
        for(const auto& box:model.boxes) {
            const Point closest=closestBox(box.minimum,box.maximum);
            const Point offset=sub(center,closest);
            if(dot(offset,offset)>1e-12f) {
                if(contact(center,closest,radius,sphere.surface,box.surface,false,sphere.piece,box.piece)&&!collect)return false;
                continue;
            }
            const float boxLow[]={box.minimum.x,box.minimum.y,box.minimum.z};
            const float boxHigh[]={box.maximum.x,box.maximum.y,box.maximum.z};
            Point normal{};
            float distance=std::numeric_limits<float>::infinity();
            for(size_t axis=0;axis<3;++axis) {
                if(squaredLengths[axis]<=1e-12f)continue;
                const float axisLength=std::sqrt(squaredLengths[axis]);
                const float coordinate=coordinates[axis];
                const float toLow=(coordinate-boxLow[axis])*axisLength;
                const float toHigh=(boxHigh[axis]-coordinate)*axisLength;
                if(toLow>=0&&toLow<distance) {
                    distance=toLow;normal=mul(axes[axis],-1.0f/axisLength);
                }
                if(toHigh>=0&&toHigh<distance) {
                    distance=toHigh;normal=mul(axes[axis],1.0f/axisLength);
                }
            }
            if(!std::isfinite(distance))return false;
            float depth=radius+distance;
            Point point=add(center,mul(normal,distance));
            float selectionDistanceSquared=0;
            if(retailRoad) {
                const float offsets[]={coordinates[0]-(boxLow[0]+boxHigh[0])*.5f,
                    coordinates[1]-(boxLow[1]+boxHigh[1])*.5f,
                    coordinates[2]-(boxLow[2]+boxHigh[2])*.5f};
                float face[3]{};
                for(size_t axis=0;axis<3;++axis)
                    face[axis]=(offsets[axis]>0?boxHigh[axis]-coordinates[axis]:
                        coordinates[axis]-boxLow[axis])*std::sqrt(squaredLengths[axis]);
                const size_t axis=face[0]<face[1]&&face[0]<face[2]?0:face[1]<face[0]&&face[1]<face[2]?1:2;
                if(squaredLengths[axis]<=0)continue;
                normal=mul(axes[axis],(offsets[axis]>0?1.0f:-1.0f)/std::sqrt(squaredLengths[axis]));
                depth=face[axis];point=sub(center,mul(normal,radius));
                selectionDistanceSquared=depth*depth;
            }
            if(registerContact(point,normal,depth,sphere.surface,box.surface,
                selectionDistanceSquared,false,true,false,sphere.piece,box.piece)&&!collect)return false;
        }
        if(!retailRoad&&processOtherSpheres())return false;
        if(!triangleBoundsPrepared&&!model.triangles.empty()) {
            triangleBoundsPrepared=true;
            inverseX=cross(axes[1],axes[2]);inverseY=cross(axes[2],axes[0]);inverseZ=cross(axes[0],axes[1]);
            determinant=dot(axes[0],inverseX);
            triangleBounds=std::isfinite(determinant)&&std::fabs(determinant)>=1e-8f;
            if(triangleBounds)inverseExtent={length(inverseX)/std::fabs(determinant),
                length(inverseY)/std::fabs(determinant),length(inverseZ)/std::fabs(determinant)};
            // # A road vehicle can have many overlapping body spheres. Select the mesh once against their union, retaining the native triangle order.
            if(triangleBounds&&!nearby&&retailRoad&&body.collision->spheres.size()>=4&&model.triangles.size()>=32) {
                Point low{},high{},unused{};
                sphereBounds(center,radius,unused,low,high);
                bool bounded=finite(low)&&finite(high);
                for(const auto& source:body.collision->spheres) {
                    if(source.radius<=0)continue;
                    const Point sourceCenter=add(position,nativeInstancePoint(body.collisionTransform,source.center));
                    Point first{},last{};
                    sphereBounds(sourceCenter,source.radius,unused,first,last);
                    if(!finite(first)||!finite(last)) {bounded=false;break;}
                    low={std::min(low.x,first.x),std::min(low.y,first.y),std::min(low.z,first.z)};
                    high={std::max(high.x,last.x),std::max(high.y,last.y),std::max(high.z,last.z)};
                }
                if(bounded) {
                    for(const auto& t:model.triangles) {
                        if(t.vertices[0]>=model.vertices.size()||t.vertices[1]>=model.vertices.size()||
                            t.vertices[2]>=model.vertices.size())continue;
                        const auto& a=model.vertices[t.vertices[0]];
                        const auto& b=model.vertices[t.vertices[1]];
                        const auto& c=model.vertices[t.vertices[2]];
                        if(triangleOutsideBounds(a,b,c,low,high))continue;
                        vehicleTriangles.push_back({t,nativeInstancePoint(matrix,a),
                            nativeInstancePoint(matrix,b),nativeInstancePoint(matrix,c)});
                    }
                    nearby=&vehicleTriangles;
                }
            }
        }
        Point localMinimum{},localMaximum{},localCenter{};
        if(triangleBounds)sphereBounds(center,radius,localCenter,localMinimum,localMaximum);
        const size_t triangleCount=nearby?nearby->size():model.triangles.size();
        for(size_t index=0;index<triangleCount;++index) {
            const auto* transformed=nearby?&(*nearby)[index]:nullptr;
            const auto& triangle=transformed?transformed->source:model.triangles[index];
            if(triangle.vertices[0]>=model.vertices.size()||triangle.vertices[1]>=model.vertices.size()||
                triangle.vertices[2]>=model.vertices.size())continue;
            const auto& localA=model.vertices[triangle.vertices[0]];
            const auto& localB=model.vertices[triangle.vertices[1]];
            const auto& localC=model.vertices[triangle.vertices[2]];
            if(triangleBounds&&triangleOutsideBounds(localA,localB,localC,localMinimum,localMaximum))continue;
            if(useVuTriangles&&triangleBounds) {
                const auto plane=VcsVuTriangle::plane(localA,localB,localC);
                const auto hit=VcsVuTriangle::sphere(localCenter,radius,localA,localB,localC,plane);
                if(hit.valid&&registerContact(nativeInstancePoint(matrix,hit.point),
                    VcsVuTriangle::rotate(matrix,hit.normal),radius-hit.distance,
                    sphere.surface,triangle.surface,hit.distance*hit.distance,true,false,false,sphere.piece,0)&&!collect)return false;
                continue;
            }
            const Point a=transformed?transformed->a:nativeInstancePoint(matrix,localA);
            const Point b=transformed?transformed->b:nativeInstancePoint(matrix,localB);
            const Point c=transformed?transformed->c:nativeInstancePoint(matrix,localC);
            if(length(cross(sub(b,a),sub(c,a)))<1e-7f)continue;
            if(contact(center,nativeClosestTriangle(center,a,b,c),radius,sphere.surface,triangle.surface,true,sphere.piece,0)&&!collect)return false;
        }
        if(retailRoad&&sphereSelected) {
            const bool wheelStep=wheelStepContact(sphereContact.point,sphereContact.normal,
                sphereContact.penetration,selectedSpherePair);
            const bool hit=publishContact(sphereContact.point,sphereContact.normal,
                sphereContact.penetration,sphereContact.surfaceA,sphereContact.surfaceB,selectedSpherePair,sphereContact.pieceA,sphereContact.pieceB);
            if(collect) {
                if(wheelStep)sphereContact.normal=body.wheelStepNormal;
                contacts.push_back(sphereContact);
                // # Retail PS2 cap: 0x2BA410 compares the output count to 32.
            } else if(hit)return false;
            if(++generatedContacts==32)break;
        }
    }
    if(collect)output->roadContacts=std::move(contacts);
    return !blocked;
}

bool CollisionModelsPenetrate(const CColModel& first,
    const std::array<float,16>& firstMatrix,const CColModel& second,
    const std::array<float,16>& secondMatrix,float sphereInset) {
    const auto overlaps=[sphereInset](const auto& moving,const auto& movingMatrix,
        const auto& target,const auto& targetMatrix) {
        if(moving.spheres.empty()||!std::all_of(targetMatrix.begin(),targetMatrix.end(),
            [](float value){return std::isfinite(value);}))return false;
        CNativeBody body;
        body.collision=&moving;
        body.collisionTransform=movingMatrix;
        return !nativeVehicleSpheresClear<true>({},body,target,targetMatrix,false,nullptr,nullptr,sphereInset);
    };
    return overlaps(first,firstMatrix,second,secondMatrix)||overlaps(second,secondMatrix,first,firstMatrix);
}

bool ScriptObjectModelsTouch(const CColModel& first,
    const std::array<float,16>& firstMatrix,const CColModel& second,
    const std::array<float,16>& secondMatrix) {
    return CollisionModelsPenetrate(first,firstMatrix,second,secondMatrix,0);
}

bool NativeVehicleBodiesOverlap(const Point& first,const CNativeBody& firstBody,
    const Point& second,const CNativeBody& secondBody,CNativeContact* contact) {
    if(contact)*contact={};
    if(!nativeBodyParametersValid(first,firstBody)||!nativeBodyParametersValid(second,secondBody))return false;
    const auto spheresOverlapBody=[](Point vehiclePosition,const CNativeBody& vehicle,
        Point otherPosition,const CNativeBody& other) {
        const auto frame=nativeBodyFrame(otherPosition,other);
        const auto& transform=vehicle.collisionTransform;
        const float scale=std::max({length({transform[0],transform[1],transform[2]}),
            length({transform[4],transform[5],transform[6]}),length({transform[8],transform[9],transform[10]})});
        for(const auto& sphere:vehicle.collision->spheres) {
            if(sphere.radius<=0)continue;
            const auto center=frame.local(add(vehiclePosition,nativeInstancePoint(transform,sphere.center)));
            const Point closest{std::clamp(center.x,frame.minimum.x,frame.maximum.x),
                std::clamp(center.y,frame.minimum.y,frame.maximum.y),
                std::clamp(center.z,frame.minimum.z,frame.maximum.z)};
            if(length(sub(center,closest))<sphere.radius*scale-.002f)return true;
        }
        return false;
    };
    if(!firstBody.collision&&!secondBody.collision)return false;
    if(!firstBody.collision)return spheresOverlapBody(second,secondBody,first,firstBody);
    if(!secondBody.collision)return spheresOverlapBody(first,firstBody,second,secondBody);
    auto matrix=secondBody.collisionTransform;
    matrix[12]+=second.x;matrix[13]+=second.y;matrix[14]+=second.z;
    if(!nativeVehicleSpheresClear(first,firstBody,*secondBody.collision,matrix,false,nullptr,contact,
        .002f))return true;
    // # ProcessColModels is directional. Its caller processes A's body spheres against B, not a second mirrored manifold for the same pair.
    if(firstBody.collectRoadContacts&&secondBody.collectRoadContacts)return false;
    matrix=firstBody.collisionTransform;
    matrix[12]+=first.x;matrix[13]+=first.y;matrix[14]+=first.z;
    if(nativeVehicleSpheresClear(second,secondBody,*firstBody.collision,matrix,false,nullptr,contact,
        .002f))return false;
    if(contact&&contact->valid) {
        contact->normal=mul(contact->normal,-1.0f);
        std::swap(contact->surfaceA,contact->surfaceB);
        std::swap(contact->pieceA,contact->pieceB);
        for(auto& point:contact->roadContacts) {
            point.normal=mul(point.normal,-1.0f);
            std::swap(point.surfaceA,point.surfaceB);
            std::swap(point.pieceA,point.pieceB);
        }
    }
    return true;
}

// # At a change of grade the bank can touch the uphill toe before the centre ray reaches it. The two faces must meet on the supporting plane.
static bool nativeVcsBankSeam(const CWorld& world,const NativeBodyFrame& frame,
    const Point (&vertices)[3],const Point (&edges)[3]) {
    float nearest=std::numeric_limits<float>::infinity();
    Point edgePoint{};
    bool left=false,right=false;
    for(size_t i=0;i<3;++i) {
        const Point& a=vertices[i];
        const Point& e=edges[i];
        const float side=a.x*e.y-a.y*e.x;
        left|=side>0;
        right|=side<0;
        const float squared=e.x*e.x+e.y*e.y;
        if(squared<1e-10f)continue;
        const float t=std::clamp(-(a.x*e.x+a.y*e.y)/squared,0.f,1.f);
        const Point p=add(a,mul(e,t));
        const float distance=p.x*p.x+p.y*p.y;
        if(distance<nearest) {nearest=distance;edgePoint=p;}
    }
    if(!left||!right||!std::isfinite(nearest)||edgePoint.z<0)return false;
    const Point top=add(frame.origin,{0,0,.06f});
    const Point bottom=sub(frame.origin,{0,0,.12f});
    Point normal{};
    uint8_t material=0;
    const float hit=TraceNativeGround(world,top,bottom,material,&normal);
    if(hit>=1||normal.z<.5f)return false;
    const float floor=.06f-.18f*hit;
    const Point offset=add(mul(frame.forward,edgePoint.x),mul(frame.right,edgePoint.y));
    return std::fabs(edgePoint.z-floor+dot(normal,offset)/normal.z)<=.051f;
}

static bool nativeBoxBodyModelClear(const NativeBodyFrame& frame,const CNativeBody& body,
    const CColModel& model,const std::array<float,16>& matrix,
    float minimumSupportNormal=.70710678f,Point* wallNormal=nullptr,
    const CWorld* vcsWorld=nullptr) {
    const auto storeNormal=[&](Point local) {
        if(wallNormal)*wallNormal=add(mul(frame.forward,local.x),
            add(mul(frame.right,local.y),mul(frame.up,local.z)));
    };
    Point points[8];
    if(body.yaw==0&&body.pitch==0&&body.roll==0) {
        // # Upright pedestrians can test the two extreme corners on each world axis directly.
        const float origin[]={frame.origin.x,frame.origin.y,frame.origin.z};
        const auto center=mul(add(frame.minimum,frame.maximum),.5f);
        const auto extent=mul(sub(frame.maximum,frame.minimum),.5f);
        const float low[]={center.x-extent.x,center.y-extent.y,center.z-extent.z};
        const float high[]={center.x+extent.x,center.y+extent.y,center.z+extent.z};
        for(unsigned axis=0;axis<3;++axis) {
            const float x=matrix[axis],y=matrix[4+axis],z=matrix[8+axis];
            const float offset=matrix[12+axis];
            const float upper=x*(x<0?model.minimum.x:model.maximum.x)+
                y*(y<0?model.minimum.y:model.maximum.y)+z*(z<0?model.minimum.z:model.maximum.z)+offset;
            const float lower=x*(x<0?model.maximum.x:model.minimum.x)+
                y*(y<0?model.maximum.y:model.minimum.y)+z*(z<0?model.maximum.z:model.minimum.z)+offset;
            if(upper-origin[axis]<=low[axis]+.00001f||lower-origin[axis]>=high[axis]-.00001f)return true;
        }
    } else {
        nativeBodyBoxPoints(frame,matrix,model.minimum,model.maximum,points);
        constexpr Point axes[]={{1,0,0},{0,1,0},{0,0,1}};
        for(const auto axis:axes)if(nativeBodySeparated(frame,points,8,axis))return true;
    }
    for(const auto& box:model.boxes) {
        nativeBodyBoxPoints(frame,matrix,box.minimum,box.maximum,points);
        NativeBodySeparation separation;
        if(nativeBodyBoxOverlap(frame,points,wallNormal?&separation:nullptr)) {
            storeNormal(separation.normal);
            return false;
        }
    }
    const float sphereScale=model.spheres.empty()?0.f:std::max({
        length({matrix[0],matrix[1],matrix[2]}),
        length({matrix[4],matrix[5],matrix[6]}),
        length({matrix[8],matrix[9],matrix[10]})});
    for(const auto& sphere:model.spheres) {
        const auto center=frame.local(nativeInstancePoint(matrix,sphere.center));
        const float radius=sphere.radius*sphereScale;
        const Point closest{std::clamp(center.x,frame.minimum.x,frame.maximum.x),
            std::clamp(center.y,frame.minimum.y,frame.maximum.y),std::clamp(center.z,frame.minimum.z,frame.maximum.z)};
        const Point away=sub(closest,center);
        const float distance=length(away);
        if(distance<radius-.00001f) {
            if(wallNormal&&distance>1e-6f)storeNormal(mul(away,1.f/distance));
            return false;
        }
    }
    Point localMinimum{},localMaximum{};
    const bool localBounds=!model.triangles.empty()&&nativeBodyLocalBounds(frame,matrix,localMinimum,localMaximum);
    for(const auto& triangle:model.triangles) {
        if(triangle.vertices[0]>=model.vertices.size()||triangle.vertices[1]>=model.vertices.size()||triangle.vertices[2]>=model.vertices.size())continue;
        if(localBounds) {
            const auto& a=model.vertices[triangle.vertices[0]];
            const auto& b=model.vertices[triangle.vertices[1]];
            const auto& c=model.vertices[triangle.vertices[2]];
            if(triangleOutsideBounds(a,b,c,localMinimum,localMaximum))continue;
        }
        Point vertices[3];
        for(size_t i=0;i<3;++i)vertices[i]=frame.local(nativeInstancePoint(matrix,model.vertices[triangle.vertices[i]]));
        const Point edges[]={sub(vertices[1],vertices[0]),sub(vertices[2],vertices[1]),sub(vertices[0],vertices[2])};
        const Point normal=cross(edges[0],edges[1]);
        const float magnitude=length(normal);
        if(body.character&&std::fabs(normal.z)>=magnitude*minimumSupportNormal&&std::fabs(normal.z)>1e-7f) {
            const float floor=dot(normal,vertices[0])/normal.z;
            // # The supporting plane may enter the foot box on its uphill side.
            if(floor>=-.36f&&floor<=.051f)continue;
        }
        NativeBodySeparation separation;
        if(magnitude>1e-7f&&nativeBodyPolyOverlap(frame,vertices,3,edges,3,&normal,1,
            wallNormal?&separation:nullptr)) {
            if(vcsWorld&&body.character&&body.pitch==0&&body.roll==0&&
                std::fabs(normal.z)>=magnitude*minimumSupportNormal&&
                nativeVcsBankSeam(*vcsWorld,frame,vertices,edges))continue;
            storeNormal(separation.normal);
            return false;
        }
    }
    return true;
}

bool NativeCharacterModelClear(const Point& position,
    const CColModel& model,const std::array<float,16>& matrix) {
    return NativeCharacterModelClear(position,model,matrix,1.f,1.f);
}

bool NativeCharacterModelClear(const Point& position,
    const CColModel& model,const std::array<float,16>& matrix,float heightScale,float widthScale) {
    const auto body=NativeCharacterBody(heightScale,widthScale);
    if(!nativeBodyParametersValid(position,body)||
        !std::all_of(matrix.begin(),matrix.end(),[](float value){return std::isfinite(value);}))return false;
    return nativeBoxBodyModelClear(nativeBodyFrame(position,body),body,model,matrix);
}

static bool nativeBodyClearCandidates(const CWorld& world,const Point& position,
    const CNativeBody& body,const NativeCollisionCandidates& candidates,float* groundLift=nullptr,
    CNativeContact* contact=nullptr,bool* hostCalled=nullptr,
    CNativeSphereRegion* region=nullptr,Point* wallNormal=nullptr,bool propProbe=false) {
    if(!nativeBodyParametersValid(position,body))return false;
    if(region) {
        const float reach=body.halfWidth+.005f;
        const Point extent{reach,reach,reach};
        if(region->clearBounds(world,sub(position,extent),add(position,extent)))return true;
    }
    NativeBodyFrame frame{};
    if(!body.collision)frame=nativeBodyFrame(position,body);
    const float radius=std::sqrt(body.halfLength*body.halfLength+body.halfWidth*body.halfWidth+
        std::max(body.height*body.height,body.lower*body.lower));
    const auto& broadPhase=candidates.values();
    const size_t side=50u;
    std::vector<uint32_t> ordered;
    const std::vector<uint32_t>* selectedValues=&broadPhase;
    const auto* scriptWorld=world.scriptEnvironment;
    // # A host callback can edit native instances during contact handling. Keep a snapshot in that case, as in the original ordered query.
    const bool canCallHost=contact&&body.collision&&scriptWorld&&scriptWorld->nativeObjectProperties;
    // # Boolean clearance is independent of which obstacle is visited first. Sphere contacts and support heights use native sector order.
    const bool orderedSpheres=body.collision&&(contact||groundLift)&&
        world.nativeCollisionSectors.size()==side*side&&broadPhase.size()>=2;
    if(region && region->liveScriptObjects && candidates.borrowed==&region->overlappingInstances &&
       region->sectorRectangle==NativeSectorRectangle(world.paths.vcs,position.x-radius,
           position.y-radius,position.x+radius,position.y+radius)) {
        selectedValues=&region->sectorOrder;
    } else if(orderedSpheres||canCallHost) {
        ordered=OrderNativeSectorCandidates(world,position.x-radius,position.y-radius,
            position.x+radius,position.y+radius,broadPhase);
        selectedValues=&ordered;
    }
    const auto& selected=*selectedValues;
    const float sphereReach=body.halfWidth+.005f;
    const Point extent{sphereReach,sphereReach,sphereReach};
    const bool inside=region&&region->contains(world,sub(position,extent),add(position,extent));
    Point movingMinimum=sub(position,extent),movingMaximum=add(position,extent);
    if(inside && body.physicalObject && body.collision) {
        Point low{INFINITY,INFINITY,INFINITY},high{-INFINITY,-INFINITY,-INFINITY};
        for(const auto& sphere:body.collision->spheres) {
            if(sphere.radius<=0)continue;
            const auto c=add(position,nativeInstancePoint(body.collisionTransform,sphere.center));
            const float r=sphere.radius+.005f;
            low={std::min(low.x,c.x-r),std::min(low.y,c.y-r),std::min(low.z,c.z-r)};
            high={std::max(high.x,c.x+r),std::max(high.y,c.y+r),std::max(high.z,c.z+r)};
        }
        if(finite(low)&&finite(high)) { movingMinimum=low; movingMaximum=high; }
    }
    const size_t scriptCount=scriptWorld?scriptWorld->objects.size():0;
    float selectedGroundLift=0;
    size_t scriptCandidate=0;
    for(size_t query=0;query<selected.size()+scriptCount;++query) {
        if(query>=selected.size()&&inside&&region->world&&!region->liveScriptObjects) {
            if(scriptCandidate>=region->scriptObjects.size())break;
            query=selected.size()+region->scriptObjects[scriptCandidate++];
        }
        const CNativeSphereRegion::Instance* prepared=nullptr;
        if(inside&&region->world&&query<selected.size()) {
            const uint32_t index=selected[query];
            const auto candidate=std::lower_bound(region->instances.begin(),region->instances.end(),index,
                [](const auto& entry,uint32_t value){return entry.index<value;});
            if(candidate!=region->instances.end()&&candidate->index==index) {
                if(!candidate->overlaps)continue;
                // # The prop reach encloses every sphere under rotation.
                const auto& low=candidate->minimum;
                const auto& high=candidate->maximum;
                if(body.physicalObject) {
                    if(movingMinimum.x>high.x||movingMaximum.x<low.x||
                       movingMinimum.y>high.y||movingMaximum.y<low.y||
                       movingMinimum.z>high.z||movingMaximum.z<low.z)continue;
                } else if(position.x-high.x>sphereReach||low.x-position.x>sphereReach||
                    position.y-high.y>sphereReach||low.y-position.y>sphereReach||
                    position.z-high.z>sphereReach||low.z-position.z>sphereReach)continue;
                prepared=&*candidate;
            }
        }
        CNativeCollisionInstance live;
        if(query>=selected.size()) {
            const auto& object=scriptWorld->objects[query-selected.size()];
            if(object.handle==body.ignoredScriptObject||scriptWorld->scriptSnowmanMelted(object.handle))continue;
            if(body.physicalObject&&body.collision&&object.dynamic&&!object.positionFrozen&&
                !object.damage.disableMoveForce&&object.model>=0&&ScriptObjectInCollisionArea(*scriptWorld,object.area)&&
                object.attachedCharacter<0&&object.attachedVehicle<0) {
                const auto other=world.collisionModels.find(uint32_t(object.model));
                if(other!=world.collisionModels.end()&&
                    (!body.collision->spheres.empty()||!other->second.spheres.empty()))
                    continue; // Resolved as a moving pair, not an immovable world hit.
            }
            if(!ScriptKinematicCollision(*scriptWorld,object,live)) {
                if(!object.dynamic||!object.collisionEnabled||!object.damage.visible||
                    !ScriptObjectInCollisionArea(*scriptWorld,object.area)||object.model<0||object.attachedCharacter>=0||
                    object.attachedVehicle>=0)continue;
                live.modelId=uint32_t(object.model);
                live.matrix=ScriptObjectMatrix(object.x,object.y,object.z,
                    object.rotationX,object.rotationY,object.heading);
            }
        }
        if(query<selected.size()&&selected[query]>=world.instances.size())continue;
        const auto& instance=query>=selected.size()?live:world.instances[selected[query]];
        if(query<selected.size()&&scriptWorld&&scriptWorld->nativeObjectCollisionRemoved(
            (uint64_t(instance.poolHeader)<<32)|instance.poolIndex))continue;
        if(query<selected.size()&&!(instance.nativeSectorLists&body.sectorLists))continue;
        if(!instance.nativeUsesCollision)continue;
        const auto found=world.collisionModels.find(instance.modelId);
        if(found==world.collisionModels.end())continue;
        const auto& model=found->second;
        if(!world.collisionModelEnabled(model))continue;
        if(body.collision) {
            float modelGroundLift=0;
            CNativeContact modelContact;
            auto queryBody=body;queryBody.pspCollision=world.nativePsp||body.pspCollision;
            if(query>=selected.size()||selected[query]!=body.wheelStepInstance)
                queryBody.wheelStepModel=nullptr;
            const bool clear=nativeVehicleSpheresClear(position,queryBody,model,instance.matrix,
                !body.physicalObject,&modelGroundLift,contact?&modelContact:nullptr,.002f,prepared);
            if(modelContact.valid) {
                modelContact.bodyPosition=position;
                modelContact.bodyPositionValid=true;
                modelContact.bodyYaw=body.yaw;
                modelContact.bodyYawValid=true;
                if(query<selected.size()) {
                    modelContact.nativeInstance=selected[query];
                    if(instance.poolHeader==0x2c) {
                        modelContact.staticBuildingOrInfinite=false;
                        if(scriptWorld&&scriptWorld->nativeObjectProperties) {
                            if(hostCalled)*hostCalled=true;
                            if(region&&!region->liveScriptObjects)region->world=nullptr;
                            CScriptWorld::Object::DamageState properties;
                            if(scriptWorld->nativeObjectProperties(int32_t(instance.modelId),properties))
                                modelContact.staticBuildingOrInfinite=properties.disableMoveForce;
                        }
                    }
                } else {
                    const auto& object=scriptWorld->objects[query-selected.size()];
                    modelContact.scriptObjectHandle=object.handle;
                    modelContact.staticBuildingOrInfinite=object.damage.disableMoveForce;
                }
            }
            if(!clear) {
                if(contact)*contact=modelContact;
                return false;
            }
            if(modelGroundLift>selectedGroundLift) {
                selectedGroundLift=modelGroundLift;
                if(groundLift)*groundLift=modelGroundLift;
                if(contact)*contact=modelContact;
            }
            continue;
        }
        const float minimumSupportNormal=.5f;
        Point propNormal{};
        if(!nativeBoxBodyModelClear(frame,body,model,instance.matrix,minimumSupportNormal,
            propProbe?&propNormal:wallNormal,&world)) {
            if(propProbe&&contact&&query<selected.size()) {
                // # Keep the actual separating axis, including vertical landings.
                const auto center=nativeInstancePoint(instance.matrix,mul(add(model.minimum,model.maximum),.5f));
                const Point point{
                    std::clamp(center.x,position.x-body.halfLength,position.x+body.halfLength),
                    std::clamp(center.y,position.y-body.halfWidth,position.y+body.halfWidth),
                    std::clamp(center.z,position.z+body.lower,position.z+body.height)};
                *contact={point,propNormal,true,0};
                contact->nativeInstance=selected[query];
                contact->bodyPosition=position;
                contact->bodyPositionValid=true;
            } else if(contact&&body.reportBoxContact&&query<selected.size()) {
                const Point localCenter=mul(add(model.minimum,model.maximum),.5f);
                const Point center=nativeInstancePoint(instance.matrix,localCenter);
                const Point away{position.x-center.x,position.y-center.y,0};
                const float horizontal=length(away);
                if(finite(center)&&std::isfinite(horizontal)&&horizontal>1e-5f) {
                    *contact={center,mul(away,1.0f/horizontal),true,0};
                    contact->nativeInstance=selected[query];
                }
            }
            return false;
        }
    }
    return true;
}

bool NativeCharacterPropContact(const CWorld& world,
    const Point& from,const Point& to,const CNativeBody& body,CNativeContact& contact) {
    contact={};
    if(!body.character||body.collision||body.yaw||body.pitch||body.roll||
        !nativeBodyParametersValid(from,body)||!nativeBodyParametersValid(to,body))return false;
    const auto motion=sub(to,from);
    const float travel=length(motion);
    if(!(travel>0&&travel<=50.f))return false;
    const auto candidates=nativeBodyCandidates(world,mul(add(from,to),.5f),
        body.halfLength+body.halfWidth+body.height+travel*.5f);
    const auto clear=[&](float fraction,CNativeContact* hit=nullptr) {
        return nativeBodyClearCandidates(world,add(from,mul(motion,fraction)),body,candidates,
            nullptr,hit,nullptr,nullptr,nullptr,hit!=nullptr);
    };
    const int steps=std::max(1,int(std::ceil(travel/.08f)));
    float previous=0;
    for(int step=0;step<=steps;++step) {
        float current=float(step)/steps;
        if(clear(current)) {previous=current;continue;}
        if(step)for(int i=0;i<12;++i) {
            const float middle=(previous+current)*.5f;
            if(clear(middle))previous=middle;
            else current=middle;
        }
        clear(current,&contact);
        return contact.valid&&contact.nativeInstance<world.instances.size();
    }
    return false;
}

bool NativeSphereModelContact(const Point& position,float radius,
    const CColModel& model,const std::array<float,16>& matrix,bool& hit,
    CNativeContact* contact) {
    hit=false;
    if(contact)*contact={};
    if(!finite(position)||!std::isfinite(radius)||radius<=0||radius>=100||
        !std::all_of(matrix.begin(),matrix.end(),[](float value){return std::isfinite(value);})||
        std::max({std::fabs(position.x),std::fabs(position.y),std::fabs(position.z)})>1e7f)return false;
    CColModel sphere;
    sphere.minimum={-radius,-radius,-radius};sphere.maximum={radius,radius,radius};
    sphere.spheres.push_back({{},radius,0,0});
    CNativeBody body;body.collision=&sphere;
    hit=!nativeVehicleSpheresClear(position,body,model,matrix,false,nullptr,contact,0);
    return true;
}

bool NativeWorldSphereContact(const CWorld& world,
    const Point& position,float radius,uint16_t sectorLists,bool scriptObjects,bool& hit,int32_t ignoredVehicle) {
    hit=false;
    if(!finite(position)||!std::isfinite(radius)||radius<=0||radius>=100||
        std::max({std::fabs(position.x),std::fabs(position.y),std::fabs(position.z)})>1e7f)return false;
    const auto candidates=nativeBodyCandidates(world,position,radius);
    const auto ordered=OrderNativeSectorCandidates(world,position.x-radius,position.y-radius,
        position.x+radius,position.y+radius,candidates.values());
    for(const auto index:ordered) {
        if(index>=world.instances.size())continue;
        const auto& instance=world.instances[index];
        if(!(instance.nativeSectorLists&sectorLists)||!instance.nativeUsesCollision)continue;
        if(world.scriptEnvironment&&world.scriptEnvironment->nativeObjectCollisionRemoved(
            (uint64_t(instance.poolHeader)<<32)|instance.poolIndex))continue;
        const auto found=world.collisionModels.find(instance.modelId);
        if(found==world.collisionModels.end()||!world.collisionModelEnabled(found->second))continue;
        if(!NativeSphereModelContact(position,radius,found->second,instance.matrix,hit))return false;
        if(hit)return true;
    }
    if(scriptObjects&&world.scriptEnvironment) {
        const auto& environment=*world.scriptEnvironment;
        for(const auto& object:environment.objects) {
            if(!object.collisionEnabled||!ScriptObjectInCollisionArea(environment,object.area)||object.model<0)continue;
            if(ignoredVehicle>=0&&object.attachedVehicle==ignoredVehicle)continue;
            const auto found=world.collisionModels.find(uint32_t(object.model));
            if(found==world.collisionModels.end()||!world.collisionModelEnabled(found->second))continue;
            const auto matrix=ScriptObjectMatrix(object.x,object.y,object.z,
                object.rotationX,object.rotationY,object.heading);
            if(!NativeSphereModelContact(position,radius,found->second,matrix,hit))return false;
            if(hit)return true;
        }
    }
    return true;
}

bool NativeBuildingSphereContact(const CWorld& world,
    const Point& position,float radius,bool& hit) {
    return NativeWorldSphereContact(world,position,radius,0x63u,false,hit);
}

bool NativeBodyClear(const CWorld& world,const Point& position,const CNativeBody& body,
    CNativeContact* contact) {
    return NativeBodyClear(world,position,body,contact,nullptr);
}

bool NativeBodyClear(const CWorld& world,const Point& position,const CNativeBody& body,
    CNativeContact* contact,CNativeSphereRegion* region) {
    if(contact)*contact={};
    if(!nativeBodyParametersValid(position,body))return false;
    if(region && region->liveScriptObjects && body.physicalObject) {
        const float reach=body.halfWidth+.005f;
        const Point extent{reach,reach,reach};
        if(region->contains(world,sub(position,extent),add(position,extent))) {
            NativeCollisionCandidates nearby;
            nearby.borrowed=&region->overlappingInstances;
            return nativeBodyClearCandidates(world,position,body,nearby,nullptr,contact,nullptr,region);
        }
    }
    const auto candidates=nativeBodyCandidates(world,position,
        body.halfLength+body.halfWidth+body.height+std::fabs(body.lower));
    return nativeBodyClearCandidates(world,position,body,candidates,nullptr,contact,nullptr,region);
}

bool NativeBodySweepClear(const CWorld& world,
    const std::vector<CNativeBodySample>& samples,
    CNativeContact* contact,size_t* blockedSample) {
    if(contact)*contact={};
    if(blockedSample)*blockedSample=0;
    if(samples.empty())return true;
    Point lower=samples.front().position,upper=lower;
    for(const auto& sample:samples) {
        if(!nativeBodyParametersValid(sample.position,sample.body)) {
            for(size_t index=0;index<samples.size();++index) {
                const auto& candidate=samples[index];
                if(contact)*contact={};
                if(NativeBodyClear(world,candidate.position,candidate.body,contact))continue;
                if(blockedSample)*blockedSample=index;
                return false;
            }
            return true;
        }
        lower.x=std::min(lower.x,sample.position.x);
        lower.y=std::min(lower.y,sample.position.y);
        lower.z=std::min(lower.z,sample.position.z);
        upper.x=std::max(upper.x,sample.position.x);
        upper.y=std::max(upper.y,sample.position.y);
        upper.z=std::max(upper.z,sample.position.z);
    }
    const Point center{(lower.x+upper.x)*.5f,(lower.y+upper.y)*.5f,(lower.z+upper.z)*.5f};
    float radius=0;
    for(const auto& sample:samples) {
        const auto& body=sample.body;
        const float reach=body.halfLength+body.halfWidth+body.height+std::fabs(body.lower);
        radius=std::max(radius,length(sub(sample.position,center))+reach);
    }
    const auto candidates=nativeBodyCandidates(world,center,radius+.001f);
    for(size_t index=0;index<samples.size();++index) {
        const auto& sample=samples[index];
        if(contact)*contact={};
        if(!nativeBodyClearCandidates(world,sample.position,sample.body,candidates,nullptr,contact)) {
            if(blockedSample)*blockedSample=index;
            return false;
        }
    }
    return true;
}

CNativeMoveResult MoveNativeBody(const CWorld& world,
    const Point& from,const Point& desired,const CNativeBody& inputBody) {
    return MoveNativeBody(world,from,desired,inputBody,nullptr);
}
CNativeMoveResult MoveNativeBody(const CWorld& world,
    const Point& from,const Point& desired,const CNativeBody& inputBody,CNativeSphereRegion* region) {
    CNativeMoveResult result;result.position=from;
    CNativeBody body=inputBody;
    if(!nativeBodyParametersValid(from,body)||!finite(desired)||length(sub(desired,from))>50)return result;
    if(region&&region->world==&world) {
        const Point delta=sub(desired,from);
        // # A single short step in empty space has the same endpoint as the regular solver.
        if(dot(delta,delta)<.079f*.079f) {
            const float reach=body.halfWidth+.005f;
            const Point low{std::min(from.x,desired.x)-reach,std::min(from.y,desired.y)-reach,std::min(from.z,desired.z)-reach};
            const Point high{std::max(from.x,desired.x)+reach,std::max(from.y,desired.y)+reach,std::max(from.z,desired.z)+reach};
            if(region->clearBounds(world,low,high)) {
                result.position=add(from,delta);result.clear=true;
                return result;
            }
        }
    }
    const auto initialCandidates=nativeBodyCandidates(world,from,
        body.halfLength+body.halfWidth+body.height+std::fabs(body.lower));
    bool initiallyClear=nativeBodyClearCandidates(world,from,body,initialCandidates,nullptr,&result.contact,nullptr,region);
    const CColModel* separatingModel=nullptr;
    std::array<float,16> separatingMatrix{};
    if(!initiallyClear&&body.collision&&body.collectRoadContacts&&!body.physicalObject&&body.ignoredScriptObject<0&&
        body.impactVehicleIdentity&&world.scriptEnvironment&&result.contact.valid&&
        result.contact.scriptObjectHandle>=0&&
        dot(sub(desired,from),result.contact.normal)>0.000001f) {
        const auto& objects=world.scriptEnvironment->objects;
        const auto object=std::find_if(objects.begin(),objects.end(),[&](const auto& item) {
            return item.handle==result.contact.scriptObjectHandle&&item.dynamic&&
                item.nativeImpactVehicleSlot>=0&&
                item.nativeImpactVehicleIdentity==body.impactVehicleIdentity;
        });
        if(object!=objects.end()&&object->model>=0) {
            const auto model=world.collisionModels.find(uint32_t(object->model));
            if(model!=world.collisionModels.end()&&model->second.spheres.size()==1&&
                std::isfinite(model->second.spheres.front().radius)&&model->second.spheres.front().radius>0&&
                model->second.boxes.empty()&&model->second.triangles.empty()&&
                body.collision->spheres.size()<=32&&
                !result.contact.roadContacts.empty()&&
                std::all_of(result.contact.roadContacts.begin(),result.contact.roadContacts.end(),
                    [&](const auto& item) {return finite(item.normal)&&
                        dot(sub(desired,from),item.normal)>=-0.000001f;})) {
                const auto sourceMatrix=ScriptObjectMatrix(object->x,object->y,object->z,
                    object->rotationX,object->rotationY,object->heading);
                auto separatingBody=body;
                separatingBody.ignoredScriptObject=object->handle;
                if(NativeBodyClear(world,from,separatingBody)) {
                    body=separatingBody;
                    separatingModel=&model->second;
                    separatingMatrix=sourceMatrix;
                    initiallyClear=true;
                    result.contact={};
                }
            }
        }
    }
    if(!initiallyClear) {
        bool recovered=false;
        const auto recoveryCandidates=nativeBodyCandidates(world,from,
            8.0f+body.halfLength+body.halfWidth+body.height+std::fabs(body.lower));
        const auto recoveryClear=[&](Point position) {
            return nativeBodyClearCandidates(world,position,body,recoveryCandidates,nullptr,nullptr,nullptr,region);
        };
        if(body.collision&&result.contact.valid) {
            const float normalLength=length(result.contact.normal);
            if(std::isfinite(normalLength)&&normalLength>1e-6f) {
                const Point normal=mul(result.contact.normal,1.0f/normalLength);
                for(unsigned step=1;step<=10&&!recovered;++step) {
                    float high=float(step)*.05f;
                    const auto candidate=add(from,mul(normal,high));
                    if(!recoveryClear(candidate))continue;
                    float low=float(step-1)*.05f;
                    for(unsigned attempt=0;attempt<12;++attempt) {
                        const float middle=(low+high)*.5f;
                        if(recoveryClear(add(from,mul(normal,middle))))
                            high=middle;
                        else low=middle;
                    }
                    result.position=add(from,mul(normal,high));
                    result.recovered=true;recovered=true;
                }
            }
        }
        if(body.character&&!body.collision) {
            for(unsigned step=1;step<=80&&!recovered;++step) {
                const float radius=step*.1f;
                float best=radius+.1f;
                Point bestPosition=from;
                for(unsigned direction=0;direction<18;++direction) {
                    const float angle=direction*6.28318530718f/16;
                    const Point unit=direction<16?Point{std::cos(angle),std::sin(angle),0}:
                        Point{0,0,direction==16?1.0f:-1.0f};
                    if(!recoveryClear(add(from,mul(unit,radius))))continue;
                    float low=(step-1)*.1f,high=radius;
                    for(unsigned attempt=0;attempt<12;++attempt) {
                        const float middle=(low+high)*.5f;
                        if(recoveryClear(add(from,mul(unit,middle))))high=middle;
                        else low=middle;
                    }
                    if(high<best) {best=high;bestPosition=add(from,mul(unit,high));}
                }
                if(best<=radius) {
                    result.position=bestPosition;result.recovered=true;recovered=true;
                }
            }
        }
        // # Character recovery above has already tested every position in this fallback. Repeating the same 80 shells cannot find another result.
        for(unsigned step=1;!(body.character&&!body.collision)&&
            step<=(body.collision?10u:80u)&&!recovered;++step) {
            const float radius=step*(body.collision?.05f:.1f);
            for(unsigned direction=body.collision?16u:0u;direction<(body.collision?17u:18u);++direction) {
                const float angle=direction*6.28318530718f/16;
                const Point offset=direction<16?Point{std::cos(angle)*radius,std::sin(angle)*radius,0}:
                    Point{0,0,direction==16?radius:-radius};
                const auto candidate=add(from,offset);
                if(recoveryClear(candidate)) {
                    result.position=candidate;result.recovered=true;recovered=true;break;
                }
            }
        }
        if(!recovered) {result.blocked=true;return result;}
    }
    if(!result.recovered||!body.collision)result.contact={};
    bool supportContact=result.contact.valid&&result.contact.normal.z>.65f;
    const auto delta=sub(desired,from);
    const auto retainContact=[&](const CNativeContact& contact,bool supporting) {
        if(!contact.valid)return;
        const float closing=std::max(0.0f,-dot(delta,contact.normal));
        const float retainedClosing=std::max(0.0f,-dot(delta,result.contact.normal));
        if(!result.contact.valid||(supportContact&&!supporting)||
            (supportContact==supporting&&(closing>retainedClosing+.000001f||
                (std::fabs(closing-retainedClosing)<=.000001f&&
                    contact.penetration>result.contact.penetration)))) {
            result.contact=contact;
            supportContact=supporting;
        }
    };
    if(!body.collision&&delta.x==0&&delta.y==0&&delta.z==0) {
        // # The initial/recovery query already cleared this position. Only native vehicle spheres can request an additional support lift.
        result.position=add(result.position,delta);result.clear=true;return result;
    }
    const unsigned steps=std::max(1u,unsigned(std::ceil(length(delta)/.08f)));
    const Point velocity=mul(delta,1.0f/steps);
    const auto destination=add(result.position,delta);
    const auto center=mul(add(result.position,destination),.5f);
    const auto candidates=nativeBodyCandidates(world,center,
        body.halfLength+body.halfWidth+body.height+std::fabs(body.lower)+length(delta)*.5f);
    bool hostCalled=false;
    const auto clear=[&](Point position,CNativeContact* contact=nullptr,float* groundLift=nullptr,Point* wallNormal=nullptr) {
        hostCalled=false;
        if(separatingModel) {
            const auto& source=separatingModel->spheres.front();
            const Point axisX{separatingMatrix[0],separatingMatrix[1],separatingMatrix[2]};
            const Point axisY{separatingMatrix[4],separatingMatrix[5],separatingMatrix[6]};
            const Point axisZ{separatingMatrix[8],separatingMatrix[9],separatingMatrix[10]};
            const float scale=std::sqrt(std::max({dot(axisX,axisX),dot(axisY,axisY),dot(axisZ,axisZ)}));
            const auto sourceCenter=nativeInstancePoint(separatingMatrix,source.center);
            const auto motion=sub(position,result.position);
            const float motionSquared=dot(motion,motion);
            bool safe=finite(sourceCenter)&&std::isfinite(scale)&&std::isfinite(motionSquared);
            for(const auto& sphere:body.collision->spheres) {
                if(!safe||sphere.radius<=0)continue;
                const auto center=add(result.position,nativeInstancePoint(body.collisionTransform,sphere.center));
                const auto relative=sub(center,sourceCenter);
                const float radius=sphere.radius+source.radius*scale;
                const float distanceSquared=dot(relative,relative);
                if(!finite(center)||!std::isfinite(radius)||radius<=0||!std::isfinite(distanceSquared)) {
                    safe=false;break;
                }
                if(distanceSquared<radius*radius) {
                    // # Squared distance along a segment is convex. A nonnegative initial derivative means it never gets deeper during this movement.
                    if(dot(relative,motion)<-0.00000001f) {safe=false;break;}
                } else if(motionSquared>0) {
                    const float closest=std::clamp(-dot(relative,motion)/motionSquared,0.0f,1.0f);
                    const auto atClosest=add(relative,mul(motion,closest));
                    if(dot(atClosest,atClosest)<radius*radius) {safe=false;break;}
                }
            }
            if(!safe) {
                if(contact) {
                    *contact={};
                    contact->scriptObjectHandle=body.ignoredScriptObject;
                    contact->staticBuildingOrInfinite=false;
                }
                return false;
            }
            auto probe=body;
            probe.pspCollision=world.nativePsp||body.pspCollision;
            CNativeContact sourceContact;
            const bool sourceClear=nativeVehicleSpheresClear(position,probe,*separatingModel,separatingMatrix,
                !body.physicalObject,nullptr,&sourceContact,.002f);
            if(!sourceClear) {
                const auto motion=sub(position,result.position);
                const bool movingApart=sourceContact.valid&&!sourceContact.roadContacts.empty()&&
                    std::all_of(sourceContact.roadContacts.begin(),sourceContact.roadContacts.end(),
                        [&](const auto& item) {return finite(item.normal)&&
                            dot(motion,item.normal)>=-0.000001f;});
                if(!movingApart) {
                    if(contact) {
                        *contact=sourceContact;
                        contact->scriptObjectHandle=body.ignoredScriptObject;
                        contact->staticBuildingOrInfinite=false;
                    }
                    return false;
                }
            }
        }
        return nativeBodyClearCandidates(world,position,body,candidates,groundLift,contact,&hostCalled,region,wallNormal);
    };
    const auto releaseSeparatingObject=[&]() {
        if(!separatingModel)return;
        auto probe=body;
        probe.pspCollision=world.nativePsp||body.pspCollision;
        if(nativeVehicleSpheresClear(result.position,probe,*separatingModel,separatingMatrix,
            !body.physicalObject,nullptr,nullptr,.002f)) {
            body.ignoredScriptObject=-1;
            separatingModel=nullptr;
        }
    };
    for(unsigned step=0;step<steps;++step) {
        auto candidate=add(result.position,velocity);
        float groundLift=0;
        CNativeContact contact;
        Point wallNormal{};
        const bool characterSlide=body.character&&!body.collision&&
            (velocity.x!=0||velocity.y!=0);
        if(clear(candidate,&contact,&groundLift,characterSlide?&wallNormal:nullptr)) {
            candidate.z+=groundLift;
            CNativeContact liftedContact;
            // # The first query already checked this exact position unless a vehicle contact lifted it onto the supporting surface.
            if(groundLift==0||clear(candidate,&liftedContact)) {
                // # The last sample may touch only the flat top of a ledge. Retain the earlier opposing contact for its body impulse.
                if(groundLift>0)retainContact(contact,true);
                result.position=candidate;
                // # A free last sample is also the final clearance test. A contact callback or separating prop can change which obstacles apply.
                if(step+1==steps&&!hostCalled&&!separatingModel&&
                    !(groundLift>0?liftedContact.valid:contact.valid)) {
                    result.clear=true;
                    return result;
                }
                releaseSeparatingObject();
                continue;
            }
            retainContact(contact,true);
            contact=std::move(liftedContact);
        }
        retainContact(contact,false);
        result.blocked=true;
        if(characterSlide&&std::fabs(wallNormal.z)<.2f) {
            const float horizontal=wallNormal.x*wallNormal.x+wallNormal.y*wallNormal.y;
            const float inward=velocity.x*wallNormal.x+velocity.y*wallNormal.y;
            const float tangent=velocity.y*wallNormal.x-velocity.x*wallNormal.y;
            if(horizontal>.9f&&inward<0&&std::fabs(tangent)>1e-6f) {
                // # Keep the portion of the step before impact, then walk along the face. Both legs use the full world query so an inside corner still blocks.
                float near=0,far=1;
                for(unsigned attempt=0;attempt<9;++attempt) {
                    const float middle=(near+far)*.5f;
                    if(clear(add(result.position,mul(velocity,middle))))near=middle;
                    else far=middle;
                }
                const auto atFace=add(result.position,mul(velocity,near));
                const Point along{velocity.x-wallNormal.x*inward/horizontal,
                    velocity.y-wallNormal.y*inward/horizontal,velocity.z};
                auto slid=add(atFace,mul(along,1.f-near));
                // # At city coordinates, rounding a parallel step can put it just inside the wall.
                const float skin=std::min(.0004f,-inward*(1.f-near)/horizontal);
                slid.x+=skin*wallNormal.x;
                slid.y+=skin*wallNormal.y;
                if(clear(slid)) {
                    result.position=slid;
                    continue;
                }
            }
        }
        for(const auto axis:{Point{velocity.x,0,0},Point{0,velocity.y,0},Point{0,0,velocity.z}}) {
            if(length(axis)<1e-8f)continue;
            const auto next=add(result.position,axis);
            CNativeContact axisContact;
            if(clear(next,&axisContact)) {
                retainContact(axisContact,true);
                result.position=next;
            }
            else {
                retainContact(axisContact,false);
                float low=0,high=1;
                for(unsigned attempt=0;attempt<10;++attempt) {
                    const float t=(low+high)*.5f;
                    CNativeContact clippedContact;
                    if(clear(add(result.position,mul(axis,t)),&clippedContact))low=t;
                    else {
                        retainContact(clippedContact,false);
                        high=t;
                    }
                }
                result.position=add(result.position,mul(axis,low));
            }
            releaseSeparatingObject();
        }
    }
    CNativeContact finalContact;
    result.clear=clear(result.position,&finalContact);
    retainContact(finalContact,result.clear);
    if(!result.clear)result.blocked=true;
    return result;
}

CNativeBody NativeCharacterBody() {
    return NativeCharacterBody(1.f,1.f);
}

CNativeBody NativeCharacterBody(float heightScale,float widthScale) {
    CNativeBody body;
    body.halfLength*=widthScale;body.halfWidth*=widthScale;body.height*=heightScale;
    body.character=true;
    body.lower=.36f;
    return body;
}

CNativeMoveResult MoveNativeCharacter(const CWorld& world,
    const Point& from,const Point& desired) {
    return MoveNativeCharacter(world,from,desired,NativeCharacterBody());
}

CNativeMoveResult MoveNativeCharacter(const CWorld& world,
    const Point& from,const Point& desired,const CNativeBody& body) {
    const auto support=[&](Point position,float above,float below,Point& floor) {
        const Point top{position.x,position.y,position.z+above};
        const Point bottom{position.x,position.y,position.z-below};
        Point normal;uint8_t surface=0;
        const float hit=TraceNativeGround(world,top,bottom,surface,&normal);
        const float minimumUp=.5f;
        if(hit>=1||std::fabs(normal.z)<minimumUp)return false;
        floor={position.x,position.y,top.z+(bottom.z-top.z)*hit};
        return true;
    };
    Point oldFloor;
    const bool grounded=std::fabs(desired.z-from.z)<=.36f&&support(from,.08f,.12f,oldFloor);
    auto target=desired;
    Point floor;
    const Point probe{target.x,target.y,from.z};
    if(grounded&&support(probe,.36f,.45f,floor))target.z=floor.z;
    auto result=MoveNativeBody(world,from,target,body);
    Point resultFloor;
    // # On level ground the destination support ray and the final ray coincide. A slide, step or height change must still test the resolved position.
    const bool sameSupport=target.z==probe.z&&result.position.x==probe.x&&
        result.position.y==probe.y&&result.position.z==probe.z;
    if(grounded&&!sameSupport&&support(result.position,.36f,.45f,resultFloor)&&resultFloor.z>result.position.z+.051f) {
        result.position=from;
        result.blocked=true;
        result.clear=NativeBodyClear(world,from,body);
    }
    if(!grounded||!result.blocked)return result;
    // # Sweep up, across, then down. A curb cannot be climbed through a ceiling.
    Point raised=from;raised.z+=.36f;
    const auto lift=MoveNativeBody(world,from,raised,body);
    if(!lift.clear||lift.blocked||lift.recovered)return result;
    const Point across{target.x,target.y,raised.z};
    const auto step=MoveNativeBody(world,raised,across,body);
    if(!step.clear||step.blocked||step.recovered)return result;
    if(!support(across,.001f,.81f,floor)||floor.z>from.z+.3601f)return result;
    const auto settle=MoveNativeBody(world,across,floor,body);
    if(!settle.clear||settle.recovered)return result;
    if(settle.blocked&&(settle.position.z<floor.z||
        settle.position.z>floor.z+.05f))return result;
    const float direct=std::hypot(result.position.x-from.x,result.position.y-from.y);
    const float stepped=std::hypot(settle.position.x-from.x,settle.position.y-from.y);
    if(stepped>direct+.0001f)return settle;
    return result;
}

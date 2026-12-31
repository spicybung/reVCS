// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

inline float VehicleSeekMoveRatio(float distance) {
    if(!std::isfinite(distance))return 0.0f;
    return std::clamp(2.0f*distance,0.0f,2.0f);
}

template<class Point>
struct CVehicleApproachTimeline {
    std::vector<Point> points;
    std::vector<float> seconds;
    std::vector<float> segmentEnds;
    float ignoreTargetFrom=-1.0f;
};

// # Time-parametrize the collision-checked route once. Changing the current speed must not move the player backwards by recomputing elapsed*speed.
template<class Point>
inline bool BuildVehicleApproachTimeline(const std::vector<Point>& route,
    const Point& door,float walkSpeed,float runSpeed,bool walkOnly,
    std::size_t ignoreTargetSegment,CVehicleApproachTimeline<Point>& result) {
    result={};
    if(route.empty()||!std::isfinite(walkSpeed)||!std::isfinite(runSpeed)||
       walkSpeed<=0.0f||runSpeed<=0.0f||!std::isfinite(door.x)||!std::isfinite(door.y))return false;
    result.points.push_back(route.front());result.seconds.push_back(0.0f);
    float total=0.0f;
    for(std::size_t segment=1;segment<route.size();++segment) {
        const auto& start=route[segment-1];const auto& end=route[segment];
        const float dx=end.x-start.x,dy=end.y-start.y,dz=end.z-start.z;
        const float length=std::hypot(dx,dy,dz);
        if(!std::isfinite(length)||length>50.0f)return false;
        if(segment==ignoreTargetSegment)result.ignoreTargetFrom=total;
        if(length<=0.00001f)continue;
        const unsigned count=std::max(1u,unsigned(std::ceil(length/.05f)));
        for(unsigned step=1;step<=count;++step) {
            const float fraction=float(step)/float(count);
            const float middle=(float(step)-.5f)/float(count);
            const float x=start.x+dx*middle,y=start.y+dy*middle;
            const float ratio=walkOnly?1.0f:std::max(1.0f,
                VehicleSeekMoveRatio(std::hypot(x-door.x,y-door.y)));
            const float speed=walkSpeed+(runSpeed-walkSpeed)*(ratio-1.0f);
            if(!std::isfinite(speed)||speed<=0.0f)return false;
            total+=length/float(count)/speed;
            result.points.push_back({start.x+dx*fraction,start.y+dy*fraction,start.z+dz*fraction});
            result.seconds.push_back(total);
        }
        result.segmentEnds.push_back(total);
    }
    return std::isfinite(total);
}

template<class Point>
inline Point VehicleApproachPosition(const CVehicleApproachTimeline<Point>& route,
    float seconds,float& speed) {
    speed=0.0f;
    if(route.points.empty()||route.points.size()!=route.seconds.size())return {};
    if(!std::isfinite(seconds)||seconds<=0.0f)return route.points.front();
    const auto next=std::upper_bound(route.seconds.begin(),route.seconds.end(),seconds);
    if(next==route.seconds.end())return route.points.back();
    const std::size_t right=std::size_t(next-route.seconds.begin()),left=right-1;
    const float span=route.seconds[right]-route.seconds[left];
    if(span<=0.0f)return route.points[right];
    const auto& a=route.points[left];const auto& b=route.points[right];
    const float amount=std::clamp((seconds-route.seconds[left])/span,0.0f,1.0f);
    speed=std::hypot(b.x-a.x,b.y-a.y,b.z-a.z)/span;
    return {a.x+(b.x-a.x)*amount,a.y+(b.y-a.y)*amount,a.z+(b.z-a.z)*amount};
}

// # The selected vehicle is a blocker until the last, short door alignment. Find a walkable route around its actual forward/side extents.
template<class Point,class Project,class Clear>
inline bool FindVehiclePerimeterRoute(const Point& player,const Point& destination,
    const std::array<Point,4>& corners,Project project,Clear clear,std::vector<Point>& route) {
    route.clear();
    if(clear(player,destination)) {route.push_back(destination);return true;}
    std::array<Point,6> points{player,corners[0],corners[1],corners[2],corners[3],destination};
    std::array<bool,6> valid{true,true,true,true,true,true},visited{};
    for(std::size_t i=1;i<5;++i)valid[i]=project(points[i]);
    std::array<float,6> lengths;lengths.fill(std::numeric_limits<float>::infinity());
    std::array<int,6> previous;previous.fill(-1);
    lengths[0]=0;
    for(std::size_t count=0;count<points.size();++count) {
        std::size_t current=points.size();
        for(std::size_t i=0;i<points.size();++i)
            if(valid[i]&&!visited[i]&&std::isfinite(lengths[i])&&
                (current==points.size()||lengths[i]<lengths[current]))current=i;
        if(current==points.size())return false;
        if(current==5)break;
        visited[current]=true;
        for(std::size_t next=1;next<points.size();++next) {
            if(!valid[next]||visited[next])continue;
            const auto& a=points[current];const auto& b=points[next];
            const float candidate=lengths[current]+std::hypot(b.x-a.x,b.y-a.y,b.z-a.z);
            if(candidate>=lengths[next]||!clear(a,b))continue;
            lengths[next]=candidate;previous[next]=int(current);
        }
    }
    if(previous[5]<0)return false;
    for(int index=5;index>0;index=previous[std::size_t(index)]) {
        if(index<0||route.size()>=5) {route.clear();return false;}
        route.push_back(points[std::size_t(index)]);
    }
    std::reverse(route.begin(),route.end());return true;
}

// # Only advance the running portion at sprint speed. Door contact, alignment and paired attacker/victim animations always use real elapsed time.
inline float AdvanceVehicleApproachClock(float current,float dt,float sprintScale,
    float sprintEnd,float& sprintSeconds) {
    sprintSeconds=0;
    if(!std::isfinite(current)||!std::isfinite(dt)||dt<=0)return current;
    if(std::isfinite(sprintScale)&&sprintScale>1&&std::isfinite(sprintEnd)&&current<sprintEnd) {
        sprintSeconds=std::min(dt,(sprintEnd-current)/sprintScale);
        return current+sprintSeconds*sprintScale+(dt-sprintSeconds);
    }
    return current+dt;
}

// # A frame can straddle a corner or the final collision-exempt segment. Sweep each affected segment rather than cutting across the vehicle.
template<class Point,class Visitor>
inline bool VisitVehicleApproachInterval(const CVehicleApproachTimeline<Point>& route,
    float previous,float current,Visitor visit) {
    if(route.points.empty()||route.seconds.empty()||!std::isfinite(previous)||!std::isfinite(current))return false;
    const float end=std::min(current,route.seconds.back());
    float cursor=std::clamp(previous,0.0f,route.seconds.back());
    if(end<=cursor)return true;
    auto boundary=std::upper_bound(route.segmentEnds.begin(),route.segmentEnds.end(),cursor);
    while(cursor<end) {
        float next=end;
        if(boundary!=route.segmentEnds.end())next=std::min(next,*boundary);
        if(route.ignoreTargetFrom>cursor)next=std::min(next,route.ignoreTargetFrom);
        if(next<=cursor)return false;
        float speed=0;
        const auto point=VehicleApproachPosition(route,next,speed);
        const bool ignoreTarget=route.ignoreTargetFrom>=0&&cursor>=route.ignoreTargetFrom;
        if(!visit(point,ignoreTarget))return false;
        cursor=next;
        while(boundary!=route.segmentEnds.end()&&*boundary<=cursor)++boundary;
    }
    return true;
}

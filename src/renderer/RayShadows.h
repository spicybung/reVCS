// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

namespace revcs_ray_shadows {

struct alignas(16) Triangle { std::array<float,4> origin{}, edge1{}, edge2{}; };
struct alignas(16) Node {
    std::array<float,3> minimum{};
    uint32_t escape=0; // Absolute exclusive subtree end, in node units.
    std::array<float,3> maximum{};
    uint32_t leaf=0;   // Internal: 0. Leaf: count in high 8 bits, first triangle in low 24.
};
struct Scene { std::vector<Node> nodes; std::vector<Triangle> triangles; };
static_assert(sizeof(Triangle)==48 && offsetof(Triangle,edge1)==16 && offsetof(Triangle,edge2)==32);
static_assert(sizeof(Node)==32 && offsetof(Node,escape)==12 && offsetof(Node,maximum)==16 && offsetof(Node,leaf)==28);
static_assert(std::is_trivially_copyable<Triangle>::value && std::is_trivially_copyable<Node>::value);

namespace detail {
using Vec=std::array<float,3>;
inline bool triangleValid(const Triangle& t) {
    std::array<double,3> a{},b{};
    for(unsigned j=0;j<3;++j) {
        const float v=t.origin[j], x=t.edge1[j], y=t.edge2[j];
        if(!std::isfinite(v)||!std::isfinite(x)||!std::isfinite(y)||
            !std::isfinite(v+x)||!std::isfinite(v+y)) return false;
        a[j]=x;
        b[j]=y;
    }
    // # Do not use an arbitrary area in world units: legitimate small meshes and scenes at a different scale should still cast shadows.
    const double x=a[1]*b[2]-a[2]*b[1];
    const double y=a[2]*b[0]-a[0]*b[2];
    const double z=a[0]*b[1]-a[1]*b[0];
    return x!=0 || y!=0 || z!=0;
}

struct Item {
    Triangle triangle;
    Vec minimum{},maximum{};
    std::array<double,3> center{};
    std::size_t ordinal=0;
};

inline void emit(Scene& scene,std::vector<Item>& items,std::size_t first,std::size_t stop) {
    const auto index=scene.nodes.size();
    Node n;
    n.minimum=items[first].minimum;
    n.maximum=items[first].maximum;
    auto low=items[first].center, high=low;
    for(std::size_t i=first+1;i<stop;++i) for(unsigned j=0;j<3;++j) {
        n.minimum[j]=std::min(n.minimum[j],items[i].minimum[j]);
        n.maximum[j]=std::max(n.maximum[j],items[i].maximum[j]);
        low[j]=std::min(low[j],items[i].center[j]);
        high[j]=std::max(high[j],items[i].center[j]);
    }
    scene.nodes.push_back(n);
    const auto count=stop-first;
    if(count<=8) {
        // # Sort small leaves by input ordinal to make even within-leaf storage deterministic across equivalent nth_element implementations.
        std::sort(items.begin()+first,items.begin()+stop,
            [](const Item& a,const Item& b){return a.ordinal<b.ordinal;});
        scene.nodes[index].leaf=uint32_t(scene.triangles.size()) | (uint32_t(count)<<24);
        for(std::size_t i=first;i<stop;++i)scene.triangles.push_back(items[i].triangle);
    } else {
        unsigned axis=0;
        for(unsigned j=1;j<3;++j)if(high[j]-low[j]>high[axis]-low[axis])axis=j;
        const auto middle=first+count/2;
        std::nth_element(items.begin()+first,items.begin()+middle,items.begin()+stop,
            [axis](const Item& a,const Item& b){
                if(a.center[axis]!=b.center[axis])return a.center[axis]<b.center[axis];
                return a.ordinal<b.ordinal;
            });
        emit(scene,items,first,middle);
        emit(scene,items,middle,stop);
    }
    scene.nodes[index].escape=uint32_t(scene.nodes.size());
}
} // namespace detail

inline bool appendTriangle(std::vector<Triangle>& triangles,const float* a,const float* b,const float* c) {
    if(!a||!b||!c)return false;
    Triangle triangle;
    for(unsigned j=0;j<3;++j) {
        triangle.origin[j]=a[j];
        triangle.edge1[j]=b[j]-a[j];
        triangle.edge2[j]=c[j]-a[j];
    }
    if(!detail::triangleValid(triangle))return false;
    triangles.push_back(triangle);
    return true;
}

inline Scene build(std::vector<Triangle> input) {
    constexpr std::size_t maxTriangles=std::size_t(1)<<24;
    Scene scene;
    std::vector<detail::Item> items;
    items.reserve(std::min(input.size(),maxTriangles));
    for(auto& triangle:input) {
        if(!detail::triangleValid(triangle))continue;
        if(items.size()==maxTriangles)return {}; // No representable leaf start for another triangle.
        triangle.origin[3]=triangle.edge1[3]=triangle.edge2[3]=0.f;
        detail::Item item;
        item.triangle=triangle;
        item.ordinal=items.size();
        for(unsigned j=0;j<3;++j) {
            const float a=triangle.origin[j], b=a+triangle.edge1[j], c=a+triangle.edge2[j];
            const float lo=std::min({a,b,c}), hi=std::max({a,b,c});
            // # One ULP covers the rounding when reconstructed endpoints are formed from the uploaded origin and edges.
            const float limit=std::numeric_limits<float>::max();
            item.minimum[j]=std::nextafter(lo,-limit);
            item.maximum[j]=std::nextafter(hi,limit);
            item.center[j]=(double(a)+b+c)/3.0;
        }
        items.push_back(item);
    }
    if(items.empty())return scene;
    scene.triangles.reserve(items.size());
    scene.nodes.reserve(items.size()/2+1);
    detail::emit(scene,items,0,items.size());
    return scene;
}
} // namespace revcs_ray_shadows

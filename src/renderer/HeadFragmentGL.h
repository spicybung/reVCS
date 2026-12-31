// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/peds/Dismemberment.h"

// # Called with the host's untextured fixed-function program selected.
inline void VcsDrawHeadFragments(const std::vector<VcsDismemberment::HeadFragment>& pieces, int area) {
    if (pieces.empty()) return;
    using Point = CVector;
    // # Rounded outer arc and darker broken inner surface of the cranial plate.
    static constexpr Point plate[] = {
        {-.91f,-.30f,-.10f},{-.29f,-.69f,-.14f},{.70f,-.50f,-.12f},
        {.94f,.15f,-.16f},{.19f,.66f,-.07f},{-.68f,.47f,-.10f},
        {-.06f,.03f,.30f},{-.07f,.03f,-.28f}};
    // # Paired uneven crowns and a longitudinal groove on a single closed lobule.
    static constexpr Point lobule[] = {
        {-.77f,-.37f,-.12f},{-.10f,-.74f,-.08f},{.62f,-.52f,-.13f},{.90f,.03f,-.06f},
        {.57f,.62f,-.04f},{-.05f,.72f,-.10f},{-.77f,.41f,-.09f},{-.96f,-.01f,-.06f},
        {-.42f,-.27f,.51f},{.39f,-.21f,.48f},{.38f,.31f,.46f},{-.38f,.27f,.55f},
        {-.52f,.01f,.30f},{.51f,.05f,.25f},{-.08f,.04f,-.60f}};
    static constexpr unsigned char crown[][3] = {
        {0,1,8},{1,9,8},{1,2,9},{2,3,9},{3,13,9},{3,4,10},{4,5,10},{5,11,10},
        {5,6,11},{6,7,11},{7,12,11},{7,0,8},{7,8,12},{8,9,13},{8,13,12},
        {12,13,10},{12,10,11},{3,10,13}};
    glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_TEXTURE_BIT|GL_CURRENT_BIT);
    glDisable(GL_TEXTURE_2D); glDisable(GL_LIGHTING); glDisable(GL_CULL_FACE); glDisable(GL_ALPHA_TEST);
    glEnable(GL_DEPTH_TEST); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glBegin(GL_TRIANGLES);
    for (const auto& piece : pieces) {
        if (piece.area != area || piece.remaining <= 0) continue;
        const float cx=std::cos(piece.angles.x), sx=std::sin(piece.angles.x);
        const float cy=std::cos(piece.angles.y), sy=std::sin(piece.angles.y);
        const float cz=std::cos(piece.angles.z), sz=std::sin(piece.angles.z);
        const float alpha=std::clamp(piece.remaining/.55f,0.0f,1.0f);
        Point vertices[15];
        const auto* source=piece.skull?plate:lobule;
        for (size_t i=0; i<(piece.skull?8u:15u); ++i) {
            const auto p=source[i];
            const float y=cx*p.y-sx*p.z, z=sx*p.y+cx*p.z;
            const float x=cy*p.x+sy*z;
            vertices[i]={cz*x-sz*y,sz*x+cz*y,-sy*p.x+cy*z};
        }
        const auto triangle=[&](unsigned a,unsigned b,unsigned c,Point color) {
            const auto& p=vertices[a]; const auto& q=vertices[b]; const auto& r=vertices[c];
            const Point u{q.x-p.x,q.y-p.y,q.z-p.z}, v{r.x-p.x,r.y-p.y,r.z-p.z};
            const Point n{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
            const float lit=.65f+.35f*std::max(0.0f,(.30f*n.x-.35f*n.y+.88f*n.z)/
                std::max(.0001f,std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z)));
            glColor4f(color.x*lit,color.y*lit,color.z*lit,alpha);
            for (unsigned i : {a,b,c}) glVertex3f(piece.position.x+vertices[i].x*piece.scale,
                piece.position.y+vertices[i].y*piece.scale,piece.position.z+vertices[i].z*piece.scale);
        };
        if (piece.skull) {
            for (unsigned i=0;i<6;++i) {
                triangle(i,(i+1)%6,6,{.83f,.70f,.53f});
                triangle((i+1)%6,i,7,{.48f,.22f,.16f});
            }
        } else {
            for (const auto& face:crown) triangle(face[0],face[1],face[2],{.65f,.29f,.31f});
            for (unsigned i=0;i<8;++i) triangle((i+1)%8,i,14,{.51f,.18f,.20f});
        }
    }
    glEnd(); glPopAttrib();
}

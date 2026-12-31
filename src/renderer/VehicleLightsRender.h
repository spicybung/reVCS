// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/vehicles/VehicleLights.h"
#include "src/vehicles/TaillightTrails.h"
#include "PickupRender.h"

inline void VcsDrawTaillightTrails(CTaillightTrails& trails,
    const CGame& runtime,size_t slot,const CVehicle& car,
    const CTrafficActor& actor,const CVehicleLightFrame& lights,bool psp=false,bool front=false) {
    const auto& segments=trails.sample(runtime,slot,car,actor,lights,psp);
    if(segments.empty())return;
    glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_CURRENT_BIT);
    glDisable(GL_TEXTURE_2D);glDisable(GL_LIGHTING);glDisable(GL_CULL_FACE);glDisable(GL_ALPHA_TEST);
    glEnable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glBegin(GL_TRIANGLES);
    for(const auto& segment:segments) {
        const float facing=lights.tailVisibility[segment.side];
        if(facing<=0)continue;
        const auto fade=[&](float time) {
            return std::clamp(1.f-(runtime.elapsed-time)/(psp?.095f:CTaillightTrails::lifetime),0.f,1.f);
        };
        const auto vertex=[&](const CTaillightTrails::Point& point,float t,float strength,int edge) {
            const float alpha=edge?0.f:strength*facing*t*(2-t)*car.renderAlpha/255.f;
            if(front)glColor4f(1,.94f,.80f,alpha*.26f);
            else glColor4f(1,.055f,.075f,alpha*(psp?.38f:1.f));
            glVertex3f(point[0],point[1],point[2]+edge*(psp?.058f:.092f)*t);
        };
        const float a=fade(segment.start),b=fade(segment.end);
        for(int edge:{-1,1}) {
            vertex(segment.from,a,segment.fromStrength,edge);vertex(segment.to,b,segment.toStrength,edge);
            vertex(segment.from,a,segment.fromStrength,0);vertex(segment.from,a,segment.fromStrength,0);
            vertex(segment.to,b,segment.toStrength,edge);vertex(segment.to,b,segment.toStrength,0);
        }
    }
    glEnd();
    glPopAttrib();
}

template<class Texture>
void VcsDrawVehicleLights(const CVehicleLightFrame& lights,
    const CWorld& world,const std::array<float,3>& camera,
    Texture textureFor,float spriteSize=1,float fogginess=0,bool emergencyEmission=false,
    bool hideLampSprites=false,bool hideEmergencySprites=false,bool softGlowOnly=false,uint32_t texturedCoronas=0) {
    GLint matrixMode=GL_MODELVIEW;
    glGetIntegerv(GL_MATRIX_MODE,&matrixMode);
    glPushAttrib(GL_TEXTURE_BIT|GL_ENABLE_BIT|GL_CURRENT_BIT);
    glMatrixMode(GL_TEXTURE);glPushMatrix();glLoadIdentity();glMatrixMode(GL_MODELVIEW);
#ifndef __ANDROID__
    glDisable(GL_TEXTURE_GEN_S);glDisable(GL_TEXTURE_GEN_T);
    glDisable(GL_TEXTURE_GEN_R);glDisable(GL_TEXTURE_GEN_Q);
#endif
    const GLuint beamTexture=lights.beam.visible?textureFor("headlight_single"):0;
    if(beamTexture) {
        glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_TEXTURE_BIT|GL_POLYGON_BIT);
        glDisable(GL_LIGHTING);glDisable(GL_FOG);glDisable(GL_ALPHA_TEST);glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);glBlendFunc(emergencyEmission?GL_SRC_ALPHA:GL_ONE,GL_ONE);glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);glDepthMask(GL_FALSE);glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D,beamTexture);glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
        glColor4f(145.0f/255,145.0f/255,145.0f/255,1);
#ifndef __ANDROID__
        glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(-1,-1);
#endif
        glBegin(GL_TRIANGLES);
        VisitPickupGroundGlow(world,lights.beam,camera,[](const CPickupGlowVertex& vertex) {
            glTexCoord2f(vertex.v,vertex.u);glVertex3fv(vertex.position.data());
        });
        glEnd();glPopAttrib();
    }
    // # Rear lamps are ordinary coronas even when front beams use volumes.
    if(lights.sprites.coronaCount) {
        auto sprites=VisibleVehicleLampSprites(lights,hideLampSprites&&!softGlowOnly);
        for(size_t index=0;index<sprites.coronaCount;++index)sprites.coronas[index].radius*=spriteSize;
        if(sprites.coronaCount)VcsDrawVcsPickupVisuals(std::vector<CVcsPickupVisual>{sprites},
            world,camera,textureFor,fogginess,emergencyEmission,softGlowOnly,texturedCoronas);
    }
    if((!hideEmergencySprites||softGlowOnly)&&lights.emergency.coronaCount) {
        auto sprites=lights.emergency;
        for(size_t index=0;index<sprites.coronaCount;++index)sprites.coronas[index].radius*=spriteSize;
        VcsDrawVcsPickupVisuals(std::vector<CVcsPickupVisual>{sprites},
            world,camera,textureFor,fogginess,emergencyEmission,softGlowOnly,texturedCoronas);
        if(emergencyEmission&&!softGlowOnly) {
            for(size_t index=0;index<sprites.coronaCount;++index) {
                auto& corona=sprites.coronas[index];
                corona.texture=1;corona.radius*=2.6f;
                for(auto& channel:corona.color)channel=uint8_t(float(channel)*.38f);
            }
            VcsDrawVcsPickupVisuals(std::vector<CVcsPickupVisual>{sprites},
                world,camera,textureFor,fogginess,true);
        }
    }
    glMatrixMode(GL_TEXTURE);glPopMatrix();glMatrixMode(GLenum(matrixMode));glPopAttrib();
}

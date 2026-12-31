// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#ifndef __ANDROID__
#ifndef GL_READ_FRAMEBUFFER
#define GL_READ_FRAMEBUFFER 0x8CA8
#endif
#ifndef GL_DRAW_FRAMEBUFFER
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#endif
#ifndef GL_READ_FRAMEBUFFER_BINDING
#define GL_READ_FRAMEBUFFER_BINDING 0x8CAA
#endif
#ifndef GL_DRAW_FRAMEBUFFER_BINDING
#define GL_DRAW_FRAMEBUFFER_BINDING 0x8CA6
#endif
inline bool CaptureVolumeDepth(GLuint texture,GLuint& resolveTarget,const GLint* viewport) {
    GLint read=0,draw=0,samples=0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);
    glGetIntegerv(GL_SAMPLES,&samples);
    glBindFramebuffer(GL_READ_FRAMEBUFFER,GLuint(draw));
    bool ok=true;
    if(samples<=1) {
        glBindTexture(GL_TEXTURE_2D,texture);
        glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,viewport[0],viewport[1],viewport[2],viewport[3]);
    } else {
        if(!resolveTarget)glGenFramebuffers(1,&resolveTarget);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,resolveTarget);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,texture,0);
        glDrawBuffer(GL_NONE);
        ok=resolveTarget && glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
        if(ok) {
            const GLboolean scissor=glIsEnabled(GL_SCISSOR_TEST);
            glDisable(GL_SCISSOR_TEST);
            glBlitFramebuffer(viewport[0],viewport[1],viewport[0]+viewport[2],viewport[1]+viewport[3],
                0,0,viewport[2],viewport[3],GL_DEPTH_BUFFER_BIT,GL_NEAREST);
            if(scissor)glEnable(GL_SCISSOR_TEST);
        }
    }
    ok=ok && glGetError()==GL_NO_ERROR;
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,GLuint(draw));
    glBindFramebuffer(GL_READ_FRAMEBUFFER,GLuint(read));
    return ok;
}
#endif

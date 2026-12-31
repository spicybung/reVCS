// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static void drawVcsCollisionModel(const CColModel& model) {
    const auto vertex = [](const CVector& point) { glVertex3f(point.x, point.y, point.z); };
    const auto surface = [](uint8_t id) {
        if (gCollisionSurfaceFilter >= 0 && id != gCollisionSurfaceFilter) return false;
        const auto color = CollisionSurfaceColor(id); glColor3fv(color.data()); return true;
    };
    glBegin(GL_LINES);
    for (const auto& triangle : model.triangles) {
        if(triangle.vertices[0]>=model.vertices.size()||triangle.vertices[1]>=model.vertices.size()||
            triangle.vertices[2]>=model.vertices.size()||!surface(triangle.surface))continue;
        for (size_t edge = 0; edge < 3; ++edge) {
            vertex(model.vertices[triangle.vertices[edge]]);
            vertex(model.vertices[triangle.vertices[(edge + 1) % 3]]);
        }
    }
    for (const auto& box : model.boxes) {
        if (!surface(box.surface)) continue;
        VcsBoxLines(box.minimum,box.maximum,vertex);
    }
    for (const auto& sphere : model.spheres) {
        if (!surface(sphere.surface)) continue;
        for (size_t axis = 0; axis < 3; ++axis) {
            for (size_t segment = 0; segment < 24; ++segment) {
                for (size_t end = 0; end < 2; ++end) {
                    const float angle = float(segment + end) * 6.28318530718f / 24;
                    auto point = sphere.center;
                    const float a = std::cos(angle)*sphere.radius, b = std::sin(angle)*sphere.radius;
                    if (axis == 0) { point.x += a; point.y += b; }
                    else if (axis == 1) { point.x += a; point.z += b; }
                    else { point.y += a; point.z += b; }
                    vertex(point);
                }
            }
        }
    }
    glEnd();
}

static CVector WorldRenderFocus() {
    const int32_t remoteVehicle=gMissionEnvironment.remoteVehicle;
    if(gActive&&gCamera.initialized&&
        (gMissionEnvironment.camera.active||gMissionEnvironment.cutscene.playing||
            gMissionEnvironment.camera.cutsceneOwned||remoteVehicle>=0)) {
        const auto& eye=gCamera.eye;
        if(std::isfinite(eye.x)&&std::isfinite(eye.y)&&std::isfinite(eye.z))return eye;
    }
    return {gPlayerWorldX,gPlayerWorldY,gPlayerWorldZ};
}

static CVector WorldCameraEye() {
    if(gActive&&gCamera.initialized)return gCamera.eye;
    constexpr float radians=0.0174532925199433f;
    const float yaw=gPlayerCameraYaw*radians,pitch=gPlayerCameraPitch*radians;
    return {gPlayerWorldX-std::cos(yaw)*5.5f,gPlayerWorldY-std::sin(yaw)*5.5f,
        gPlayerWorldZ+1.7f+std::sin(pitch)*5.5f};
}

static void drawVcsIvRainScene() {
    if (true || !gActive || !gStoriesSky.isEnabled() || VcsDx::active() ||
        gFrontendBootPending || gOpeningMovies.active() ||
        !IvRainAllowed(true,gRuntime.visibleArea,gMissionEnvironment.area,
            gRuntime.playerWater.underwater,false,
            gStoriesSky.state().rainIntensity,1.0f)) return;
    const auto eye = WorldCameraEye();
    float waterHeight = 0.0f;
    if (NativeWaterHeight(gDtzArchive.nativeWorld(), eye.x, eye.y, waterHeight) &&
        std::isfinite(waterHeight) && eye.z < waterHeight) return;
    const auto& env = gMissionEnvironment;
    const CVector target = env.camera.active ?
        CVector{env.camera.targetX,env.camera.targetY,env.camera.targetZ} : gCamera.target;
    const bool storm = gStoriesSky.hasNativeTimecycle() && gStoriesSky.nativeWeather() == 5;
    stopStoriesShaderProgram();
    VcsDrawIvRain(gDtzArchive.nativeWorld(), eye, gRuntime.visibleArea, env.area,
        gRuntime.playerWater.underwater, false,
        gStoriesSky.state(), env.gameMilliseconds, storm, target.x-eye.x, target.y-eye.y);
}

static bool WorldSectorOwnerVisible(const CArchiveBrowser& browser,uint32_t level) {
    if(!browser.hasAuthoredSectorLod())return true;
    const uint32_t owner=browser.authoredSectorLevel();
    const uint32_t lastLevel=3u;
    return owner==0||level<1||level>lastLevel||owner==level;
}

static void drawVcsNativeWorldOverlays() {
    auto& roadProbes=VcsDebugRoadProbes();
    roadProbes.enabled=gDebugRoadProbes;
    if (!gCollisionWireframeEnabled && !gNativePathsVisible && !gOpenGlShowBounds &&
        !gDebugBoundingSpheres && !gDebugRoadProbes) {roadProbes.clear();return;}
    const auto& world = gDtzArchive.nativeWorld();
    const auto renderFocus=WorldRenderFocus();
    stopStoriesShaderProgram();
    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_DEPTH_BUFFER_BIT | GL_LINE_BIT | GL_COLOR_BUFFER_BIT);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_LIGHTING);
    glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glLineWidth(1.5f);
    if (gNativePathsVisible) {
        glBegin(GL_LINES);
        for (uint32_t index = 0; index < world.paths.nodes.size(); ++index) {
            const auto& node = world.paths.nodes[index];
            if (gPlayerCameraEnabled) {
                const float x = node.position.x - renderFocus.x, y = node.position.y - renderFocus.y;
                if (x*x + y*y > 500.0f*500.0f) continue;
            }
            for (const auto& link : node.links) {
                if(link.target>=world.paths.nodes.size())continue;
                if (link.crossesRoad) glColor3f(1.0f, 0.85f, 0.15f);
                else if (link.trafficLight) glColor3f(1.0f, 0.25f, 0.2f);
                else if (node.vehicle) glColor3f(0.2f, 0.65f, 1.0f);
                else glColor3f(0.3f, 1.0f, 0.45f);
                glVertex3f(node.position.x, node.position.y, node.position.z + 0.15f);
                const auto& target = world.paths.nodes[link.target].position;
                glVertex3f(target.x, target.y, target.z + 0.15f);
            }
        }
        glEnd();
    }
    if(gDebugRoadProbes) {
        glBegin(GL_LINES);
        for(const auto& probe:roadProbes.probes) {
            if(probe.fraction<1.0f)glColor3f(.2f,1.0f,.35f);
            else glColor3f(1.0f,.25f,.2f);
            glVertex3f(probe.start.x,probe.start.y,probe.start.z);
            glVertex3f(probe.end.x,probe.end.y,probe.end.z);
            if(probe.fraction<1.0f) {
                const float x=probe.start.x+(probe.end.x-probe.start.x)*probe.fraction;
                const float y=probe.start.y+(probe.end.y-probe.start.y)*probe.fraction;
                const float z=probe.start.z+(probe.end.z-probe.start.z)*probe.fraction;
                glVertex3f(x-.12f,y,z);glVertex3f(x+.12f,y,z);
                glVertex3f(x,y-.12f,z);glVertex3f(x,y+.12f,z);
            }
        }
        glEnd();
    }
    roadProbes.clear();
    if (gCollisionWireframeEnabled || gOpenGlShowBounds || gDebugBoundingSpheres) {
        if (gCollisionShowThroughGeometry) glDisable(GL_DEPTH_TEST);
        GLdouble projection[16]{}, modelView[16]{};
        glGetDoublev(GL_PROJECTION_MATRIX, projection);
        glGetDoublev(GL_MODELVIEW_MATRIX, modelView);
        CViewFrustum frustum;
        frustum.set(projection, modelView);
        for (const auto& instance : world.instances) {
            const auto found = world.collisionModels.find(instance.modelId);
            if (found == world.collisionModels.end()) continue;
            const auto& model = found->second;
            if(!world.collisionModelEnabled(model))continue;
            CMeshBounds bounds;
            bounds.minimum = {model.minimum.x, model.minimum.y, model.minimum.z};
            bounds.maximum = {model.maximum.x, model.maximum.y, model.maximum.z};
            bounds.valid = true;
            if (!frustum.visible(bounds, instance.matrix.data())) continue;
            glPushMatrix();
            glMultMatrixf(instance.matrix.data());
            if(gCollisionWireframeEnabled)drawVcsCollisionModel(model);
            if(gOpenGlShowBounds)drawVcsBoundingBox(model.minimum,model.maximum);
            if(gDebugBoundingSpheres)drawVcsBoundingSphere(model.boundingCenter,model.boundingRadius);
            glPopMatrix();
        }
    }
    glPopAttrib();
}

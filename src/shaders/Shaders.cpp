// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Shaders.h"
#include "ShaderSources.h"
// World, skin and vehicle passes keep their own shader pairs.
const char* StoriesVertexShaderSource(bool,eShaderKind kind) {
    switch(kind) {
    case eShaderKind::World:return VcsShaderSources::vcs_world_vertex;
    case eShaderKind::Vehicle:return VcsShaderSources::vcs_vehicle_vertex;
    case eShaderKind::Pedestrian:return VcsShaderSources::vcs_pedestrian_vertex;
    case eShaderKind::Vegetation:return VcsShaderSources::vcs_vegetation_vertex;
    case eShaderKind::Generic:return VcsShaderSources::vcs_generic_vertex;
    }
    return nullptr;
}
const char* StoriesFragmentShaderSource(bool,eShaderKind kind) {
    switch(kind) {
    case eShaderKind::World:return VcsShaderSources::vcs_world_fragment;
    case eShaderKind::Vehicle:return VcsShaderSources::vcs_vehicle_fragment;
    case eShaderKind::Pedestrian:return VcsShaderSources::vcs_pedestrian_fragment;
    case eShaderKind::Vegetation:return VcsShaderSources::vcs_vegetation_fragment;
    case eShaderKind::Generic:return VcsShaderSources::vcs_generic_fragment;
    }
    return nullptr;
}
const char* StoriesHlslSource(bool,eShaderKind kind) {
    switch(kind) {
    case eShaderKind::World:return VcsShaderSources::vcs_world_hlsl;
    case eShaderKind::Vehicle:return VcsShaderSources::vcs_vehicle_hlsl;
    case eShaderKind::Pedestrian:return VcsShaderSources::vcs_pedestrian_hlsl;
    case eShaderKind::Vegetation:return VcsShaderSources::vcs_vegetation_hlsl;
    case eShaderKind::Generic:return VcsShaderSources::vcs_generic_hlsl;
    }
    return nullptr;
}

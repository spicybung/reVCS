// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
enum class eShaderKind { World, Vehicle, Pedestrian, Vegetation, Generic };
const char* StoriesVertexShaderSource(bool vcs=false,eShaderKind kind=eShaderKind::Generic);
const char* StoriesFragmentShaderSource(bool vcs=false,eShaderKind kind=eShaderKind::Generic);
const char* StoriesHlslSource(bool vcs=false,eShaderKind kind=eShaderKind::Generic);

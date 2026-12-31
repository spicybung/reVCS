set(revcs_d3d11_sources "${CMAKE_CURRENT_SOURCE_DIR}/src/shaders/dx11")
set(revcs_d3d11_files
    "${revcs_d3d11_sources}/vcs_neo.hlsl"
    "${revcs_d3d11_sources}/revcs_material.hlsl"
    "${revcs_d3d11_sources}/revcs_ultra_material.hlsli"
    "${revcs_d3d11_sources}/revcs_ultra_probe.hlsli"
    "${revcs_d3d11_sources}/revcs_console_draw.hlsli"
    "${revcs_d3d11_sources}/vcs_psp.hlsl"
    "${revcs_d3d11_sources}/vcs_ps2.hlsl"
    "${revcs_d3d11_sources}/revcs_water.hlsl"
    "${revcs_d3d11_sources}/revcs_water_optics.hlsli"
    "${revcs_d3d11_sources}/revcs_soft_particles.hlsl"
    "${revcs_d3d11_sources}/revcs_particle_compute.hlsl"
    "${revcs_d3d11_sources}/revcs_particle_flow.hlsli"
    "${revcs_d3d11_sources}/revcs_projection.hlsli"
    "${revcs_d3d11_sources}/revcs_shadow_filter.hlsli"
    "${revcs_d3d11_sources}/revcs_weapon_finish.hlsl"
    "${revcs_d3d11_sources}/revcs_lens.hlsl"
    "${revcs_d3d11_sources}/revcs_scene_filter.hlsl"
    "${revcs_d3d11_sources}/revcs_temporal.hlsl"
    "${revcs_d3d11_sources}/revcs_tessellation.hlsl"
    "${revcs_d3d11_sources}/revcs_motion.hlsl"
    "${revcs_d3d11_sources}/revcs_contact_shadow.hlsli"
    "${revcs_d3d11_sources}/revcs_atmosphere.hlsli"
    "${revcs_d3d11_sources}/revcs_volume.hlsl"
    "${revcs_d3d11_sources}/revcs_volume_medium.hlsli")
set(revcs_d3d11_header "${CMAKE_CURRENT_BINARY_DIR}/generated/D3D11Bytecode.h")

set_source_files_properties(${revcs_d3d11_files} PROPERTIES HEADER_FILE_ONLY TRUE)
target_sources(game PRIVATE ${revcs_d3d11_files} "${revcs_d3d11_header}")

file(READ "${revcs_d3d11_sources}/vcs_neo.hlsl" NEO_SOURCE)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/NeoShader.h"
    CONTENT "#pragma once\ninline constexpr char VcsNeoShader[] = R\"VCSNEO(@NEO_SOURCE@)VCSNEO\";\n" @ONLY)

set(revcs_d3d11_layouts "${CMAKE_CURRENT_SOURCE_DIR}/src/renderer/Directx11VertexLayouts.h")
set(revcs_d3d11_inputs ${revcs_d3d11_files} "${revcs_d3d11_layouts}"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/shaders/D3D11Programs.inc"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/shaders/CompileD3d11HLSL.cpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${revcs_d3d11_inputs})
set(revcs_d3d11_digests "")
foreach(shader IN LISTS revcs_d3d11_inputs)
    file(READ "${shader}" source)
    string(SHA256 digest "${source}")
    string(APPEND revcs_d3d11_digests "${digest}\n")
endforeach()
string(SHA256 revcs_d3d11_digest "${revcs_d3d11_digests}")

# Keep the Windows build and the cross build on the same shaders.
set(revcs_d3d11_supplied "${CMAKE_CURRENT_SOURCE_DIR}/src/shaders/D3D11Compiled.h")
if(CMAKE_CROSSCOMPILING AND NOT CMAKE_CROSSCOMPILING_EMULATOR)
    file(STRINGS "${revcs_d3d11_supplied}" inputs LIMIT_COUNT 1)
    if(NOT inputs STREQUAL "// Shader inputs ${revcs_d3d11_digest}")
        message(FATAL_ERROR "DirectX 11 shaders changed. Build the update_d3d11_shaders target on Windows first.")
    endif()
    configure_file("${revcs_d3d11_supplied}" "${revcs_d3d11_header}" COPYONLY)
    return()
endif()

add_executable(revcs_compile_d3d11_hlsl
    src/shaders/CompileD3d11HLSL.cpp "${revcs_d3d11_layouts}")
target_include_directories(revcs_compile_d3d11_hlsl PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
if(MINGW)
    target_link_options(revcs_compile_d3d11_hlsl PRIVATE -municode -static)
endif()
target_compile_definitions(revcs_compile_d3d11_hlsl PRIVATE
    "REVCS_D3D11_INPUTS=\"${revcs_d3d11_digest}\"")
target_link_libraries(revcs_compile_d3d11_hlsl PRIVATE d3d11 d3dcompiler dxguid)
add_custom_command(OUTPUT "${revcs_d3d11_header}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/generated"
    COMMAND revcs_compile_d3d11_hlsl "${revcs_d3d11_sources}" "${revcs_d3d11_header}"
    DEPENDS revcs_compile_d3d11_hlsl ${revcs_d3d11_inputs}
    COMMENT "Compiling Direct3D 11 shaders"
    VERBATIM)
add_custom_target(revcs_d3d11_shaders DEPENDS "${revcs_d3d11_header}")
add_dependencies(game revcs_d3d11_shaders)
add_custom_target(update_d3d11_shaders
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${revcs_d3d11_header}" "${revcs_d3d11_supplied}"
    DEPENDS revcs_d3d11_shaders
    VERBATIM)

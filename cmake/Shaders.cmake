file(READ "${CMAKE_CURRENT_SOURCE_DIR}/cmake/shader_sources.json" REVCS_SHADER_CATALOG)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/shader_sources.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/shaders/ShaderSources.h.in")

function(revcs_shader_path output_name source_name)
    string(JSON relative_path ERROR_VARIABLE lookup_error
        GET "${REVCS_SHADER_CATALOG}" sources "${source_name}")
    if(NOT lookup_error STREQUAL "NOTFOUND")
        message(FATAL_ERROR "Unknown reVCS shader source: ${source_name}")
    endif()
    set(source_path "${CMAKE_CURRENT_SOURCE_DIR}/${relative_path}")
    if(NOT EXISTS "${source_path}")
        message(FATAL_ERROR "Missing reVCS shader source: ${relative_path}")
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source_path}")
    set(${output_name} "${source_path}" PARENT_SCOPE)
endfunction()

# Keep the file notice out of shader strings and their size limits.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/src/shaders/ShaderSources.h.in" shader_template)
string(FIND "${shader_template}" "*/" notice_end)
if(notice_end LESS 0)
    message(FATAL_ERROR "Missing reVCS shader license")
endif()
math(EXPR notice_size "${notice_end} + 2")
string(SUBSTRING "${shader_template}" 0 ${notice_size} revcs_shader_notice)
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/revcs_shader_notice.inc"
    CONTENT "R\"NOTICE(@revcs_shader_notice@)NOTICE\"" @ONLY)

function(revcs_read_shader output_name source_name)
    revcs_shader_path(source_path "${source_name}")
    file(READ "${source_path}" shader_text)
    string(REPLACE "${revcs_shader_notice}\n\n" "" shader_text "${shader_text}")
    set(${output_name} "${shader_text}" PARENT_SCOPE)
endfunction()

# Keep each literal below the MSVC limit and pass separate parts to the
# shader assembler. Never rely on compiler-side concatenation of large shaders.
function(revcs_shader_literals output_name shader_text)
    string(LENGTH "${shader_text}" shader_length)
    set(offset 0)
    set(literals "")
    while(offset LESS shader_length)
        string(SUBSTRING "${shader_text}" ${offset} 8000 part)
        string(LENGTH "${part}" part_length)
        # A checkout using CRLF must not split the pair between literals.
        if(part_length EQUAL 8000)
            string(SUBSTRING "${part}" 7999 1 last_character)
            if(last_character STREQUAL "\r")
                string(SUBSTRING "${part}" 0 7999 part)
                set(part_length 7999)
            endif()
        endif()
        string(FIND "${part}" ")STORYGLSL\"" delimiter_position)
        if(NOT delimiter_position EQUAL -1)
            message(FATAL_ERROR "Shader contains the embedded raw-string delimiter")
        endif()
        string(APPEND literals "R\"STORYGLSL(${part})STORYGLSL\",\n")
        math(EXPR offset "${offset} + ${part_length}")
    endwhile()
    if(shader_length EQUAL 0)
        set(literals "\"\",")
    endif()
    set(${output_name} "${literals}" PARENT_SCOPE)
endfunction()

revcs_read_shader(REVCS_VOLUME_MEDIUM "revcs_volume_medium.hlsli")
revcs_shader_literals(REVCS_VOLUME_MEDIUM_LITERALS "${REVCS_VOLUME_MEDIUM}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/revcs_volume_medium_literal.inc"
    CONTENT "@REVCS_VOLUME_MEDIUM_LITERALS@" @ONLY)

revcs_read_shader(REVCS_WATER_OPTICS "revcs_water_optics.hlsli")
revcs_shader_literals(REVCS_WATER_OPTICS_LITERALS "${REVCS_WATER_OPTICS}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/revcs_water_optics_literal.inc"
    CONTENT "@REVCS_WATER_OPTICS_LITERALS@" @ONLY)

revcs_read_shader(REVCS_PARTICLE_FLOW "revcs_particle_flow.hlsli")
revcs_shader_literals(REVCS_PARTICLE_FLOW_LITERALS "${REVCS_PARTICLE_FLOW}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/revcs_particle_flow_literal.inc"
    CONTENT "@REVCS_PARTICLE_FLOW_LITERALS@" @ONLY)

revcs_read_shader(REVCS_ATMOSPHERE "revcs_atmosphere.hlsli")
revcs_shader_literals(REVCS_ATMOSPHERE_LITERALS "${REVCS_ATMOSPHERE}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/revcs_atmosphere_literal.inc"
    CONTENT "@REVCS_ATMOSPHERE_LITERALS@" @ONLY)

revcs_read_shader(REVCS_SHADOW_FILTER "revcs_shadow_filter.hlsli")
revcs_shader_literals(REVCS_SHADOW_FILTER_LITERALS "${REVCS_SHADOW_FILTER}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/revcs_shadow_filter_literal.inc"
    CONTENT "@REVCS_SHADOW_FILTER_LITERALS@" @ONLY)

foreach(ultra_helper IN ITEMS material probe)
    revcs_read_shader(REVCS_ULTRA_HELPER "revcs_ultra_${ultra_helper}.hlsli")
    revcs_shader_literals(REVCS_ULTRA_HELPER_LITERALS "${REVCS_ULTRA_HELPER}")
    file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/revcs_ultra_${ultra_helper}_literal.inc"
        CONTENT "@REVCS_ULTRA_HELPER_LITERALS@" @ONLY)
endforeach()

foreach(game IN ITEMS vcs)
    string(TOUPPER "${game}" game_upper)
    foreach(kind IN ITEMS world vehicle pedestrian vegetation generic)
        string(TOUPPER "${kind}" kind_upper)
        
        revcs_read_shader(REVCS_${game_upper}_${kind_upper}_HLSL "${game}_${kind}.hlsl")
        revcs_read_shader(REVCS_${game_upper}_${kind_upper}_VERTEX "${game}_${kind}.vert.glsl")
        revcs_read_shader(REVCS_${game_upper}_${kind_upper}_FRAGMENT "${game}_${kind}.frag.glsl")
    endforeach()
endforeach()
foreach(stage IN ITEMS vertex fragment)
    set(shader_path "vcs_psp_${stage}.glsl")
    
    revcs_read_shader(REVCS_VCS_PSP_${stage} "${shader_path}")
    set(ps2_shader_path "ps2_${stage}.glsl")
    
    revcs_read_shader(REVCS_PS2_${stage} "${ps2_shader_path}")
endforeach()
foreach(profile IN ITEMS vcs_ps2 vcs_psp)
    foreach(kind IN ITEMS world vehicle pedestrian vegetation generic)
        foreach(stage IN ITEMS vert frag)
            set(shader_path "${profile}_${kind}.${stage}.glsl")
            
            revcs_read_shader(REVCS_${profile}_${kind}_${stage} "${shader_path}")
            if(profile STREQUAL "vcs_psp")
                string(REPLACE "// @vcs_psp_vertex@" "${REVCS_VCS_PSP_vertex}"
                    REVCS_${profile}_${kind}_${stage} "${REVCS_${profile}_${kind}_${stage}}")
                string(REPLACE "// @vcs_psp_fragment@" "${REVCS_VCS_PSP_fragment}"
                    REVCS_${profile}_${kind}_${stage} "${REVCS_${profile}_${kind}_${stage}}")
            endif()
            if(profile STREQUAL "vcs_ps2")
                string(REPLACE "// @ps2_vertex@" "${REVCS_PS2_vertex}"
                    REVCS_${profile}_${kind}_${stage} "${REVCS_${profile}_${kind}_${stage}}")
                string(REPLACE "// @ps2_fragment@" "${REVCS_PS2_fragment}"
                    REVCS_${profile}_${kind}_${stage} "${REVCS_${profile}_${kind}_${stage}}")
            endif()
        endforeach()
    endforeach()
endforeach()

foreach(stage IN ITEMS vert frag)
    
    revcs_read_shader(REVCS_AERO_${stage} "aero.${stage}.glsl")
endforeach()
revcs_read_shader(REVCS_NEO_VERTEX "skygfx.vert.glsl")
revcs_read_shader(REVCS_NEO_WORLD "skygfx.frag.glsl")
set(REVCS_NEO_VEHICLE "${REVCS_NEO_WORLD}")

foreach(stage IN ITEMS vert frag)
 
 revcs_read_shader(REVCS_DEFERRED_${stage} "aero_deferred.${stage}.glsl")
endforeach()

revcs_read_shader(REVCS_BLOOM_FRAGMENT "aero_bloom.frag.glsl")
# OpenGL 2.1 has no shader includes. Put the lamp code into both fragments here.

revcs_read_shader(REVCS_AERO_CLUSTER "aero_cluster.glsl")
revcs_shader_literals(REVCS_AERO_CLUSTER_LITERALS "${REVCS_AERO_CLUSTER}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/revcs_aero_cluster_literal.inc"
    CONTENT "@REVCS_AERO_CLUSTER_LITERALS@" @ONLY)
revcs_read_shader(REVCS_AERO_LIGHT "aero_light.glsl")
revcs_read_shader(REVCS_AERO_SHAFTS "aero_shafts.glsl")
revcs_shader_literals(REVCS_AERO_SHAFT_LITERALS "${REVCS_AERO_SHAFTS}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/revcs_aero_shafts_literal.inc"
    CONTENT "@REVCS_AERO_SHAFT_LITERALS@" @ONLY)
string(REPLACE "// @aero_shafts@" "${REVCS_AERO_SHAFTS}" REVCS_DEFERRED_frag "${REVCS_DEFERRED_frag}")
revcs_read_shader(REVCS_AERO_MATERIAL "aero_material.glsl")
revcs_read_shader(REVCS_AERO_MATERIAL_STATE "aero_material_state.glsl")
string(REPLACE "// @aero_material@" "${REVCS_AERO_MATERIAL}\n${REVCS_AERO_MATERIAL_STATE}" REVCS_AERO_LIGHT "${REVCS_AERO_LIGHT}")
string(REPLACE "// @aero_cluster@" "${REVCS_AERO_CLUSTER}" REVCS_AERO_LIGHT "${REVCS_AERO_LIGHT}")
revcs_read_shader(REVCS_AERO_SURFACE_POM "aero_surface_pom.glsl")
string(REPLACE "// @aero_surface_pom@" "${REVCS_AERO_SURFACE_POM}" REVCS_AERO_frag "${REVCS_AERO_frag}")
revcs_read_shader(REVCS_AERO_MOON_SHADOW "aero_moon_shadow.glsl")
string(REPLACE "// @aero_moon_shadow@" "${REVCS_AERO_MOON_SHADOW}" REVCS_AERO_frag "${REVCS_AERO_frag}")
string(REPLACE "// @aero_light@" "${REVCS_AERO_LIGHT}" REVCS_AERO_frag "${REVCS_AERO_frag}")
string(REPLACE "// @aero_light@" "${REVCS_AERO_LIGHT}" REVCS_DEFERRED_frag "${REVCS_DEFERRED_frag}")
revcs_shader_literals(REVCS_AERO_frag_LITERALS "${REVCS_AERO_frag}")
revcs_shader_literals(REVCS_DEFERRED_frag_LITERALS "${REVCS_DEFERRED_frag}")
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/src/shaders/ShaderSources.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/ShaderSources.h" @ONLY)

foreach(temporal_stage IN ITEMS vert frag)
    revcs_read_shader(REVCS_TEMPORAL "aero_temporal.${temporal_stage}.glsl")
    if(temporal_stage STREQUAL "frag")
        revcs_read_shader(REVCS_CONTACT "aero_contact_shadow.glsl")
        string(REPLACE "// @aero_atmosphere@" "${REVCS_ATMOSPHERE}" REVCS_TEMPORAL "${REVCS_TEMPORAL}")
        string(REPLACE "// @aero_contact@" "${REVCS_CONTACT}" REVCS_TEMPORAL "${REVCS_TEMPORAL}")
    endif()
    revcs_shader_literals(REVCS_TEMPORAL_LITERALS "${REVCS_TEMPORAL}")
    file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/revcs_aero_temporal_${temporal_stage}_literal.inc"
        CONTENT "@REVCS_TEMPORAL_LITERALS@" @ONLY)
    revcs_read_shader(REVCS_MOTION "aero_motion.${temporal_stage}.glsl")
    revcs_shader_literals(REVCS_MOTION_LITERALS "${REVCS_MOTION}")
    file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/revcs_aero_motion_${temporal_stage}_literal.inc"
        CONTENT "@REVCS_MOTION_LITERALS@" @ONLY)
endforeach()

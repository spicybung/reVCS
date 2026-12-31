include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

# Keep each library in the build folder. Only SDL needs its own CMake project.
function(revcs_library name url digest)
    FetchContent_Declare(${name}
        URL "${url}"
        URL_HASH "SHA256=${digest}"
        TLS_VERIFY ON
        SOURCE_SUBDIR "revcs-source-only")
    FetchContent_MakeAvailable(${name})
    set(${name}_SOURCE_DIR "${${name}_SOURCE_DIR}" PARENT_SCOPE)
    set(${name}_BINARY_DIR "${${name}_BINARY_DIR}" PARENT_SCOPE)
endfunction()

revcs_library(imgui
    "https://codeload.github.com/ocornut/imgui/tar.gz/126d004f9e1eef062bf4b044b3b2faaf58d48c51"
    b73361a6bc3936a497fbc64366ab25d364235d2bc17c4a93b562891787ca5128)
revcs_library(mikktspace
    "https://codeload.github.com/mmikk/MikkTSpace/tar.gz/3e895b49d05ea07e4c2133156cfa94369e19e409"
    aeba65ddee85a679133d510d71d00b108f603752f90b15b9ecf7777033f6e351)
revcs_library(json
    "https://codeload.github.com/nlohmann/json/tar.gz/refs/tags/v3.11.3"
    0d8ef5af7f9794e3263480193c491549b2ba6cc74bb018906202ada498a79406)
revcs_library(opensubdiv
    "https://codeload.github.com/PixarAnimationStudios/OpenSubdiv/tar.gz/refs/tags/v3_6_1"
    e9d99a480d80e999667643747c76eb0138d36c418fc154fd71b4bd65be103d52)

if(WIN32)
    revcs_library(sdl2
        "https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-2.32.10.zip"
        12b2dc2eb8f2836100a7916b5d394a0c82f1f7e32693f95f98305403af242f08)
    revcs_library(zlib
        "https://codeload.github.com/madler/zlib/tar.gz/refs/tags/v1.3.1"
        17e88863f3600672ab49182f217281b6fc4d3c762bde361935e436a95214d05c)
    revcs_library(ffmpeg
        "https://github.com/FFmpeg-Builds/FFmpeg-Builds/releases/download/autobuild-2026-11-30-12-45/ffmpeg-n9.1-7-gb19b76de55-win64-lgpl-shared-9.1.zip"
        6a8af335105d39a89a4314b03d913e5e2d37a54301ba3c88e9d4a02b04fdced7)

    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL2_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
    add_subdirectory("${sdl2_SOURCE_DIR}" "${sdl2_BINARY_DIR}" EXCLUDE_FROM_ALL)

    set(deflate_files adler32.c compress.c crc32.c deflate.c gzclose.c gzlib.c
        gzread.c gzwrite.c infback.c inffast.c inflate.c inftrees.c trees.c uncompr.c zutil.c)
    list(TRANSFORM deflate_files PREPEND "${zlib_SOURCE_DIR}/")
    add_library(revcs_deflate STATIC ${deflate_files})
    target_include_directories(revcs_deflate PUBLIC "${zlib_SOURCE_DIR}")
    target_compile_definitions(revcs_deflate PRIVATE _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS)
    add_library(ZLIB::ZLIB ALIAS revcs_deflate)

    add_library(revcs_ffmpeg INTERFACE)
    add_library(vcs::ffmpeg ALIAS revcs_ffmpeg)
    target_include_directories(revcs_ffmpeg SYSTEM INTERFACE "${ffmpeg_SOURCE_DIR}/include")
    foreach(component IN ITEMS avformat avcodec swscale swresample avutil)
        target_link_libraries(revcs_ffmpeg INTERFACE "${ffmpeg_SOURCE_DIR}/lib/${component}.lib")
    endforeach()
else()
    find_package(ZLIB REQUIRED)
endif()

add_library(revcs_imgui STATIC
    "${imgui_SOURCE_DIR}/imgui.cpp"
    "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp"
    "${imgui_SOURCE_DIR}/imgui_widgets.cpp")
add_library(imgui::imgui ALIAS revcs_imgui)
target_include_directories(revcs_imgui PRIVATE . PUBLIC src/renderer
    "${imgui_SOURCE_DIR}" "${imgui_SOURCE_DIR}/backends")
target_compile_definitions(revcs_imgui PUBLIC IMGUI_USER_CONFIG="revcs_imgui_config.h")
if(WIN32)
    target_sources(revcs_imgui PRIVATE "${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp"
        src/renderer/ImGuiRenderer.cpp)
    target_link_libraries(revcs_imgui PUBLIC opengl32 user32 gdi32 dwmapi shell32 imm32)
else()
    target_sources(revcs_imgui PRIVATE "${imgui_SOURCE_DIR}/backends/imgui_impl_sdl2.cpp"
        "${imgui_SOURCE_DIR}/backends/imgui_impl_opengl2.cpp")
    target_link_libraries(revcs_imgui PUBLIC SDL2::SDL2 OpenGL::GL)
endif()

file(GLOB subdiv_files CONFIGURE_DEPENDS
    "${opensubdiv_SOURCE_DIR}/opensubdiv/far/*.cpp"
    "${opensubdiv_SOURCE_DIR}/opensubdiv/sdc/*.cpp"
    "${opensubdiv_SOURCE_DIR}/opensubdiv/vtr/*.cpp")
add_library(subdiv STATIC ${subdiv_files} src/renderer/Subdivision.cpp)
target_include_directories(subdiv PRIVATE . PUBLIC "${opensubdiv_SOURCE_DIR}")
target_compile_definitions(subdiv PUBLIC _USE_MATH_DEFINES)

set(media_files avcodec-63.dll avformat-63.dll avutil-61.dll swresample-7.dll swscale-10.dll)
list(TRANSFORM media_files PREPEND "${ffmpeg_SOURCE_DIR}/bin/")
add_custom_target(revcs_media
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:gta_vcs>"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${media_files} "$<TARGET_FILE_DIR:gta_vcs>"
    VERBATIM)
add_dependencies(gta_vcs revcs_media)
install(FILES ${media_files} DESTINATION bin)

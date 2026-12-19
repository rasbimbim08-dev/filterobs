cmake_minimum_required(VERSION 3.16)
project(beauty-camera VERSION 1.0.0 LANGUAGES C)

find_package(libobs REQUIRED)

add_library(beauty-camera MODULE src/plugin-main.c)
target_link_libraries(beauty-camera PRIVATE OBS::libobs)
set_target_properties(beauty-camera PROPERTIES PREFIX "")

# Salin effect ke folder data plugin
install(TARGETS beauty-camera
        RUNTIME DESTINATION obs-plugins/64bit
        LIBRARY DESTINATION obs-plugins/64bit)
install(FILES data/beauty.effect
        DESTINATION data/obs-plugins/beauty-camera)

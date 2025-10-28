cmake_minimum_required(VERSION 3.21)
project(rhombuse-pentagon-hexagon-disk-opengl-sdl3-c)
add_executable(app)

target_include_directories(app PRIVATE H:/libs/cglm-0.9.6/include)

target_sources(app
PRIVATE
    src/main.c
)

if (WIN32)
    target_include_directories(app PRIVATE H:/libs/glad-2.0.8/include)

    target_sources(app
    PRIVATE
        H:/libs/glad-2.0.8/src/glad.c
    )

    target_link_libraries(app PRIVATE opengl32)

    target_link_options(app PRIVATE -static)
endif()

find_package(SDL3)
target_link_libraries(app PRIVATE SDL3::SDL3)

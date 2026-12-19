cmake_minimum_required(VERSION 3.20)
project(projet LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(glfw3 REQUIRED)
find_package(glm REQUIRED)
find_package(assimp REQUIRED)

# Dear ImGui (debug panel: live sliders / toggles for every effect)
include(FetchContent)
FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git GIT_TAG v1.91.0)
FetchContent_MakeAvailable(imgui)
add_library(imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui PUBLIC glfw)

add_library(glad STATIC external/glad/src/glad.c)
target_include_directories(glad PUBLIC external/glad/include)

file(GLOB SRC CONFIGURE_DEPENDS src/*.cpp)
add_executable(projet ${SRC})
target_include_directories(projet PRIVATE external/stb)
target_link_libraries(projet PRIVATE glad imgui glfw glm::glm assimp::assimp)
# shaders/ and assets/ are read from the source tree, so the exe runs from any folder
target_compile_definitions(projet PRIVATE ROOT_DIR="${CMAKE_SOURCE_DIR}/" GL_SILENCE_DEPRECATION)
if(MSVC)
  target_compile_options(projet PRIVATE /utf-8)  # sources contain UTF-8 comments (é, ×)
endif()

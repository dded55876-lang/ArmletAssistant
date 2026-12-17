cmake_minimum_required(VERSION 3.20)
project(DotaHelperByPeell LANGUAGES CXX RC)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(FetchContent)
FetchContent_Declare(imgui
  GIT_REPOSITORY https://github.com/ocornut/imgui.git
  GIT_TAG v1.91.9b
)
FetchContent_MakeAvailable(imgui)
add_executable(DotaHelperByPeell WIN32
  src/main.cpp
  app.rc
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp
)
target_include_directories(DotaHelperByPeell PRIVATE ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(DotaHelperByPeell PRIVATE d3d11 dxgi d3dcompiler ws2_32 shell32 comdlg32 ole32)
target_compile_definitions(DotaHelperByPeell PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)

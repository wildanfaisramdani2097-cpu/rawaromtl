cmake_minimum_required(VERSION 3.20)
project(RawaRontok CXX C)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
include(FetchContent)
FetchContent_Declare(minhook GIT_REPOSITORY https://github.com/TsudaKageyu/minhook GIT_TAG v1.3.3)
FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui GIT_TAG v1.91.5)
FetchContent_MakeAvailable(minhook imgui)
set(MH ${minhook_SOURCE_DIR})
set(IG ${imgui_SOURCE_DIR})
add_library(KillEfekRawaRontok SHARED
  src/main.cpp src/effects.cpp src/gui.cpp
  ${MH}/src/buffer.c ${MH}/src/hook.c ${MH}/src/trampoline.c ${MH}/src/hde/hde32.c
  ${IG}/imgui.cpp ${IG}/imgui_draw.cpp ${IG}/imgui_tables.cpp ${IG}/imgui_widgets.cpp
  ${IG}/backends/imgui_impl_dx9.cpp ${IG}/backends/imgui_impl_win32.cpp)
target_include_directories(KillEfekRawaRontok PRIVATE ${IG} ${IG}/backends ${MH}/include)
target_compile_definitions(KillEfekRawaRontok PRIVATE NOMINMAX)
target_link_libraries(KillEfekRawaRontok PRIVATE d3d9 winmm)
set_target_properties(KillEfekRawaRontok PROPERTIES SUFFIX ".asi")

cmake_minimum_required(VERSION 3.28)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(LIBRARY_TYPE STATIC)
set(ROOT ${CMAKE_CURRENT_SOURCE_DIR})

project(foidcraft C CXX)

# -- Executable

add_executable(${PROJECT_NAME}
  src/game.c
  src/log.c
  src/render.c
  src/script.c
  src/world.c
)
target_include_directories(${PROJECT_NAME} PUBLIC ${ROOT}/include)
target_compile_options(${PROJECT_NAME} PRIVATE
  -Wall
  -Wextra
  -Wpedantic
  -Werror
  -Wconversion
  -Wsign-conversion
  -Wshadow
  -Wstrict-prototypes
  -Wmissing-prototypes
  -Wformat=2
  -Wundef
  -Wnull-dereference
  -Wno-unused-function
  -Wno-format-truncation
  $<$<CONFIG:Release>:-O3>
)
set_target_properties(${PROJECT_NAME} PROPERTIES
  MACOSX_BUNDLE TRUE
  MACOSX_BUNDLE_GUI_IDENTIFIER "com.septumfunk.foidcraft"
)
add_compile_definitions(_USE_MATH_DEFINES _CRT_SECURE_NO_WARNINGS)

# -- Fetch Dependencies
if(IOS)
  set(SDL_SHARED OFF)
  set(SDL_STATIC ON)
  set(BUILD_SHARED_LIBS OFF)
  set(SDLTTF_VENDORED ON)
  set_target_properties(foidcraft PROPERTIES
    MACOSX_BUNDLE ON
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/Info.plist.in
    MACOSX_BUNDLE_GUI_IDENTIFIER com.septumfunk.foidcraft
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER com.septumfunk.foidcraft
    XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "2"
  )
endif()

include(FetchContent)
# sf-std
FetchContent_Declare(
  sf-std
  GIT_REPOSITORY https://github.com/septumfunk/sf-std.git
  GIT_TAG master
)
FetchContent_MakeAvailable(sf-std)
# gamma
FetchContent_Declare(
  gamma
  GIT_REPOSITORY https://github.com/septumfunk/gamma.git
  GIT_TAG master
)
FetchContent_MakeAvailable(gamma)
# gamma static shaders
target_compile_definitions(gamma PRIVATE
  GM_STATIC_SHADERS=fc_atlas_shader,fc_light_shader
  GM_STATIC_HEADER="shaders.h"
)
target_include_directories(gamma PRIVATE ${ROOT}/include/pub)

# ini
add_library(ini STATIC src/ini.c)
target_include_directories(ini PUBLIC ${ROOT}/include)

# SDL3
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
  SDL3
  GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
  GIT_TAG release-3.4.20
  GIT_SHALLOW TRUE
  EXCLUDE_FROM_ALL
)
FetchContent_MakeAvailable(SDL3)

set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(SDLTTF_HARFBUZZ OFF CACHE BOOL "" FORCE)
set(SDLTTF_WERROR OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
  SDL3_ttf
  GIT_REPOSITORY https://github.com/libsdl-org/SDL_ttf.git
  GIT_TAG release-3.2.2
  GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(SDL3_ttf)
FetchContent_Declare(SDL3_mixer
    GIT_REPOSITORY https://github.com/libsdl-org/SDL_mixer.git
    GIT_TAG release-3.2.0
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(SDL3_mixer)

# luau
include(FetchContent)
set(LUAU_BUILD_CLI OFF CACHE BOOL "" FORCE)
set(LUAU_BUILD_TESTS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(luau
  GIT_REPOSITORY https://github.com/luau-lang/luau.git
  GIT_TAG 0.748
  GIT_SHALLOW TRUE
  EXCLUDE_FROM_ALL
  SYSTEM
)
FetchContent_MakeAvailable(luau)
target_compile_definitions(Luau.VM PRIVATE "LUA_API=extern \"C\"" LUA_USE_LONGJMP=1)
target_compile_definitions(Luau.Compiler PRIVATE "LUACODE_API=extern \"C\"")

target_link_libraries(${PROJECT_NAME} PRIVATE
  sf-std gamma ini
  SDL3::SDL3 SDL3_ttf::SDL3_ttf SDL3_mixer::SDL3_mixer
  Luau.VM Luau.Compiler
)

# Sanitizer suite
option(ENABLE_SANITIZERS "Enable sanitizers" OFF)
if (ENABLE_SANITIZERS)
  message(STATUS "Sanitizers enabled")
  set(SANITIZER_COMPILE_FLAGS
    -fsanitize=address,undefined
    -fno-omit-frame-pointer
    -g
    -O0
  )

  target_compile_options(sf-std PRIVATE ${SANITIZER_COMPILE_FLAGS})
  target_compile_options(gamma PRIVATE ${SANITIZER_COMPILE_FLAGS})
  target_compile_options(gamma_test PRIVATE ${SANITIZER_COMPILE_FLAGS})
endif()

if (CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
  set(CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS_RELEASE} -march=x86-64-v3 -mtune=generic -fno-math-errno")
endif()
if(APPLE)
    add_custom_command(TARGET foidcraft POST_BUILD
        COMMAND dsymutil $<TARGET_FILE:foidcraft> -o $<TARGET_FILE:foidcraft>.dSYM
        COMMAND_EXPAND_LISTS)
endif()

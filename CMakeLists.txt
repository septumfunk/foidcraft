cmake_minimum_required(VERSION 3.28)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(LIBRARY_TYPE STATIC)
set(ROOT ${CMAKE_CURRENT_SOURCE_DIR})

project(foidcraft C)

# Fetch Dependencies
include(FetchContent)
FetchContent_Declare(
  sf-std
  GIT_REPOSITORY https://github.com/septumfunk/sf-std.git
  GIT_TAG master
)
FetchContent_MakeAvailable(sf-std)
FetchContent_Declare(
  gamma
  GIT_REPOSITORY https://github.com/septumfunk/gamma.git
  GIT_TAG master
)
FetchContent_MakeAvailable(gamma)
find_package(raylib CONFIG REQUIRED)

add_library(ini_parser STATIC ${ROOT}/src/ini_parser.c)

add_compile_options(
  -Wall -Wextra -Werror
  -Wpedantic -Wconversion -Wuninitialized
  -Wsign-conversion -Wnull-dereference
  $<$<CONFIG:Release>:-O3>
)

add_executable(${PROJECT_NAME}
  src/main.c
  src/world.c
  src/render.c
)
target_include_directories(${PROJECT_NAME} PUBLIC ${ROOT}/include)
target_link_libraries(${PROJECT_NAME} PUBLIC sf-std gamma raylib ini_parser)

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

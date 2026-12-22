include(qpm_defines.cmake)

cmake_minimum_required(VERSION 3.21)
project(${COMPILE_ID})

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED 20)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE)

set(SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src)
set(INCLUDE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/include)
set(VENDOR_DIR ${CMAKE_CURRENT_SOURCE_DIR}/vendor)

add_compile_options(-frtti -fexceptions -fvisibility=hidden -fvisibility-inlines-hidden -O3)
add_compile_definitions(VERSION="${MOD_VERSION}")
add_compile_definitions(MOD_ID="${MOD_ID}")
string(LENGTH "${CMAKE_CURRENT_LIST_DIR}/" FOLDER_LENGTH)
add_compile_definitions("PAPER_ROOT_FOLDER_LENGTH=${FOLDER_LENGTH}")

recurse_files(cpp_file_list ${SOURCE_DIR}/*.cpp)
recurse_files(inline_hook_c ${EXTERN_DIR}/includes/beatsaber-hook/shared/inline-hook/*.c)
recurse_files(inline_hook_cpp ${EXTERN_DIR}/includes/beatsaber-hook/shared/inline-hook/*.cpp)

add_library(${COMPILE_ID} SHARED ${cpp_file_list} ${inline_hook_c} ${inline_hook_cpp})

target_include_directories(${COMPILE_ID} PRIVATE ${INCLUDE_DIR})
# Qounters++ headers/library, fetched by scripts/fetch-qounters.sh
target_include_directories(${COMPILE_ID} PRIVATE ${VENDOR_DIR}/includes)
target_link_libraries(${COMPILE_ID} PRIVATE -llog ${VENDOR_DIR}/libs/libqountersplusplus.so)

include(extern.cmake)

# embeds assets/ and writes include/assets.hpp
include(extern/includes/metacore/shared/assets.cmake)

add_custom_command(TARGET ${COMPILE_ID} POST_BUILD
    COMMAND ${CMAKE_STRIP} -d --strip-all "lib${COMPILE_ID}.so" -o "stripped_lib${COMPILE_ID}.so"
    COMMAND ${CMAKE_COMMAND} -E make_directory debug
    COMMAND ${CMAKE_COMMAND} -E rename lib${COMPILE_ID}.so debug/lib${COMPILE_ID}.so
    COMMAND ${CMAKE_COMMAND} -E rename stripped_lib${COMPILE_ID}.so lib${COMPILE_ID}.so
    COMMENT "Strip debug symbols")

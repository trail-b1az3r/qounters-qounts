cmake_minimum_required(VERSION 3.22)
include(cmake/qpm2.cmake)

# what QPM1 made it from the name
set(MOD_ID "QountersQounts")

project(${COMPILE_ID})

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE)

set(SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src)
set(INCLUDE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/include)

add_compile_options(-frtti -fexceptions -fvisibility=hidden -fvisibility-inlines-hidden -O3)
add_compile_definitions(VERSION="${MOD_VERSION}")
add_compile_definitions(MOD_ID="${MOD_ID}")
string(LENGTH "${CMAKE_CURRENT_LIST_DIR}/" FOLDER_LENGTH)
add_compile_definitions("PAPER_ROOT_FOLDER_LENGTH=${FOLDER_LENGTH}")

recurse_files(cpp_file_list ${SOURCE_DIR}/*.cpp)

add_library(${COMPILE_ID} SHARED ${cpp_file_list})

target_include_directories(${COMPILE_ID} PRIVATE ${INCLUDE_DIR})
target_link_libraries(${COMPILE_ID} PRIVATE -llog)

qpm2_link_dependencies(${COMPILE_ID})

# embeds assets/ and writes include/assets.hpp
include(extern/includes/metacore/assets.cmake)
add_included_assets(TARGET ${COMPILE_ID} NAMESPACE IncludedAssets)

add_custom_command(TARGET ${COMPILE_ID} POST_BUILD
    COMMAND ${CMAKE_STRIP} -d --strip-all "lib${COMPILE_ID}.so" -o "stripped_lib${COMPILE_ID}.so"
    COMMAND ${CMAKE_COMMAND} -E make_directory debug
    COMMAND ${CMAKE_COMMAND} -E rename lib${COMPILE_ID}.so debug/lib${COMPILE_ID}.so
    COMMAND ${CMAKE_COMMAND} -E rename stripped_lib${COMPILE_ID}.so lib${COMPILE_ID}.so
    COMMENT "Strip debug symbols")

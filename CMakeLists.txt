cmake_minimum_required(VERSION 3.22.1)
project(olyze_test_tone_module)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(olyze_test_tone SHARED
    src/TestToneModule.cpp
)

target_include_directories(olyze_test_tone PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

find_library(log-lib log)
target_link_libraries(olyze_test_tone ${log-lib})

target_compile_options(olyze_test_tone PRIVATE -Wall -Wextra)

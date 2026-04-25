cmake_minimum_required(VERSION 3.20)
project(Spictify VERSION 2.4.1 LANGUAGES CXX CSharp)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(SpictifyCore SHARED
    core/SpictifyCore.cpp
    patches/AdPatcher.cpp
    patches/PremiumUnlocker.cpp
    themes/ThemeEngine.cpp
)

target_include_directories(SpictifyCore PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/core
    ${CMAKE_CURRENT_SOURCE_DIR}/../shared/utils
)

target_compile_options(SpictifyCore PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4 /O2 /GL>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -O3 -march=native>
)

add_executable(SpictifyInstaller installer/SpictifyInstaller.cs)

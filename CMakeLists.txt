cmake_minimum_required(VERSION 3.25)

project(
    UniversalEngine
    VERSION 0.0.1
    DESCRIPTION "A minimal, universal and extensible computing engine"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(CTest)

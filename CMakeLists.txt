cmake_minimum_required(VERSION 3.16)
project(MiniCAD LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Widgets)
# OpenCascade CMake targets are not used: on Ubuntu they needlessly require
# libtbb-dev. The shared libraries are linked directly instead.
set(OpenCASCADE_INCLUDE_DIR /usr/include/opencascade)
set(OCCT_LIBS TKernel TKMath TKG2d TKG3d TKGeomBase TKBRep TKTopAlgo TKPrim
              TKService TKV3d TKOpenGl)
set(OCCT_LIB_FILES)
foreach(lib ${OCCT_LIBS})
  find_library(${lib}_FILE NAMES ${lib} REQUIRED)
  list(APPEND OCCT_LIB_FILES ${${lib}_FILE})
endforeach()

add_executable(minicad
  src/main.cpp
  src/MainWindow.cpp src/MainWindow.h
  src/Viewer.cpp     src/Viewer.h
  src/Model.cpp      src/Model.h
  src/Icons.cpp      src/Icons.h
)

target_include_directories(minicad SYSTEM PRIVATE ${OpenCASCADE_INCLUDE_DIR})
target_link_libraries(minicad PRIVATE
  Qt6::Widgets
  ${OCCT_LIB_FILES}
)

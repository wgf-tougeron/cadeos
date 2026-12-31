cmake_minimum_required(VERSION 3.16)
project(Cadeos VERSION 0.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
# "Dev" build type (used by dev.sh): no optimization, compiles about twice as
# fast. The heavy computations run in the OpenCascade libraries, which are
# optimized anyway. Release stays the default for deployment.
set(CMAKE_CXX_FLAGS_DEV "-O0" CACHE STRING "Flags of the Dev build type")

find_package(Qt6 REQUIRED COMPONENTS Widgets Sql Network)
# OpenCascade CMake targets are not used: on Ubuntu they needlessly require
# libtbb-dev. The shared libraries are linked directly instead.
set(OpenCASCADE_INCLUDE_DIR /usr/include/opencascade)
set(OCCT_LIBS TKernel TKMath TKG2d TKG3d TKGeomBase TKBRep TKTopAlgo TKPrim
              TKGeomAlgo TKMesh TKShHealing TKOffset TKFillet TKBO TKBool TKService TKV3d TKOpenGl
              TKXSBase TKSTEPBase TKSTEPAttr TKSTEP209 TKSTEP TKIGES
              TKCDF TKLCAF TKCAF TKVCAF TKXCAF TKXDESTEP)
set(OCCT_LIB_FILES)
foreach(lib ${OCCT_LIBS})
  find_library(${lib}_FILE NAMES ${lib} REQUIRED)
  list(APPEND OCCT_LIB_FILES ${${lib}_FILE})
endforeach()

add_executable(cadeos
  fonts/fonts.qrc
  src/defaults.qrc
  src/main.cpp
  src/MainWindow.cpp src/MainWindow.h
  src/MainWindowUndo.cpp
  src/MainWindowVideo.cpp
  src/Viewer.cpp     src/Viewer.h
  src/Model.cpp      src/Model.h
  src/Icons.cpp      src/Icons.h
  src/PixelIcons.cpp src/PixelIcons.h
  src/MeshExport.cpp src/MeshExport.h
  src/AdaptiveMesh.cpp src/AdaptiveMesh.h
  src/MeshView.cpp   src/MeshView.h
  src/Archive.cpp    src/Archive.h
  src/Sketch.cpp     src/Sketch.h
  src/Study.cpp      src/Study.h
  src/Build.cpp      src/Build.h
  src/Surfacing.cpp  src/Surfacing.h
  src/ShapeIO.cpp    src/ShapeIO.h
  src/KeyboardLayout.cpp src/KeyboardLayout.h
  src/OpPanel.cpp src/OpPanel.h
  src/NumberEdit.cpp src/NumberEdit.h src/Palette.h src/Log.cpp src/Log.h src/Splash.cpp src/Splash.h
  src/OperationPanel.h
  src/MainWindowJournal.cpp src/MainWindowParametric.cpp src/Expression.cpp src/Expression.h src/MainWindowParameters.cpp src/MainWindowLibrary.cpp src/MainWindowPartFile.cpp src/MainWindowTreeFilter.cpp src/LineageGutter.cpp src/LineageGutter.h
  src/MainWindowAgent.cpp src/AgentServer.cpp src/AgentServer.h
  src/AgentGuide.cpp src/AgentGuide.h src/Cli.cpp src/Cli.h src/MeshImport.cpp src/MeshImport.h src/MainWindowHelp.cpp src/Assembly.cpp src/Assembly.h src/MainWindowAssembly.cpp src/MainWindowShared.h src/MainWindowMenus.cpp src/MainWindowTree.cpp src/MainWindowCameras.cpp src/MainWindowObjects.cpp src/MainWindowSelection.cpp src/MainWindowOperations.cpp src/MainWindowGrab.cpp src/MainWindowDisplay.cpp src/MainWindowStudy.cpp src/MainWindowWindow.cpp src/MainWindowSketch.cpp src/MainWindowMeshes.cpp src/MainWindowIncludes.h src/MainWindowSetup.h src/MainWindowSetupConstruct.cpp src/MainWindowSetupShapes.cpp src/MainWindowSetupModify.cpp src/MainWindowSetupAnalysis.cpp src/MainWindowSetupAssembly.cpp src/MainWindowSetupLooks.cpp src/MainWindowComputeConstruct.cpp src/MainWindowComputeShapes.cpp src/MainWindowComputeModify.cpp src/MainWindowComputeAnalysis.cpp src/MainWindowComputeAssembly.cpp src/ToolTabs.cpp src/ToolTabs.h
  docs/docs.qrc
  docs/demos/demos.qrc
  docs/library/library.qrc
)
# Our own code: its warnings shown (missing field initializers and unused parameters are on purpose).
target_compile_options(cadeos PRIVATE -Wall -Wextra -Wno-missing-field-initializers -Wno-unused-parameter)

# The assembly solver is pure arithmetic: optimized in every build (the Dev build has none: a drag was seconds long).
set_source_files_properties(src/Assembly.cpp PROPERTIES COMPILE_OPTIONS "-O2")
# The version shown by the application (splash screen, About, --version): the date of
# the last commit, its number in that day and its short hash (2026-12-02.7 (5ecb6da)),
# worked out again at every build (cmake/Version.cmake).
add_custom_target(cadeos_version
  COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR} -DOUTPUT=${CMAKE_BINARY_DIR}/generated/CadeosVersion.h
          -P ${CMAKE_SOURCE_DIR}/cmake/Version.cmake
  BYPRODUCTS ${CMAKE_BINARY_DIR}/generated/CadeosVersion.h
  COMMENT "Version")
add_dependencies(cadeos cadeos_version)
target_include_directories(cadeos PRIVATE ${CMAKE_BINARY_DIR}/generated)

target_include_directories(cadeos SYSTEM PRIVATE ${OpenCASCADE_INCLUDE_DIR})

# MEFISTO2 (third_party/mefisto2, LGPL 2.1): the "Mefisto" mesher's planar triangulation.
add_library(mefisto2 STATIC third_party/mefisto2/trte.c third_party/mefisto2/aptrte.cpp)
target_include_directories(mefisto2 SYSTEM PUBLIC third_party/mefisto2 ${OpenCASCADE_INCLUDE_DIR})
target_compile_options(mefisto2 PRIVATE -w)  # foreign code: its warnings are not ours

# Precompiled headers: the OpenCascade and Qt headers amount to ~200,000 lines
# per source file; parsing them once speeds up every rebuild.
target_precompile_headers(cadeos PRIVATE
  <QtCore/QString>
  <QtCore/QJsonObject>
  <QtCore/QTimer>
  <QtGui/QIcon>
  <QtGui/QPainter>
  <QtWidgets/QApplication>
  <QtWidgets/QMainWindow>
  <QtWidgets/QTreeWidget>
  <QtWidgets/QWidget>
  <AIS_InteractiveContext.hxx>
  <AIS_Shape.hxx>
  <BRep_Builder.hxx>
  <BRep_Tool.hxx>
  <Quantity_Color.hxx>
  <Standard_Failure.hxx>
  <TopExp.hxx>
  <TopExp_Explorer.hxx>
  <TopTools_IndexedMapOfShape.hxx>
  <TopoDS.hxx>
  <TopoDS_Shape.hxx>
  <V3d_View.hxx>
  <V3d_Viewer.hxx>
)
target_link_libraries(cadeos PRIVATE
  mefisto2
  Qt6::Widgets
  Qt6::Sql
  Qt6::Network
  X11
  ${OCCT_LIB_FILES}
)

# Installation (install.sh: cmake --install, ~/.local by default).
install(TARGETS cadeos RUNTIME DESTINATION bin)

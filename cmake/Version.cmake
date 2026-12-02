# The version shown by Cadeos: the date of the last commit and its short hash
# ("2026-12-02 5ecb6da"), "(modified)" with uncommitted changes. Run at every
# build (script mode): SOURCE_DIR, OUTPUT.
#   - a git clone: asked to git;
#   - a ZIP / tarball made by GitHub (git archive): src/version.txt, whose
#     $Format$ placeholder git filled in (export-subst, .gitattributes);
#   - neither: "unknown version".
set(version "")
find_package(Git QUIET)
if(GIT_FOUND AND EXISTS "${SOURCE_DIR}/.git")
  execute_process(COMMAND "${GIT_EXECUTABLE}" log -1 "--format=%cs %h"
                  WORKING_DIRECTORY "${SOURCE_DIR}" OUTPUT_VARIABLE version
                  OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if(version)
    execute_process(COMMAND "${GIT_EXECUTABLE}" status --porcelain --untracked-files=no
                    WORKING_DIRECTORY "${SOURCE_DIR}" OUTPUT_VARIABLE changes ERROR_QUIET)
    if(changes)
      set(version "${version} (modified)")
    endif()
  endif()
endif()
if(NOT version AND EXISTS "${SOURCE_DIR}/src/version.txt")
  file(READ "${SOURCE_DIR}/src/version.txt" archived)
  string(STRIP "${archived}" archived)
  if(archived AND NOT archived MATCHES "Format")
    set(version "${archived}")
  endif()
endif()
if(NOT version)
  set(version "unknown version")
endif()
set(content "// Generated at build time by cmake/Version.cmake.\n#define CADEOS_VERSION \"${version}\"\n")
# Written only when it changes: no recompilation otherwise.
if(EXISTS "${OUTPUT}")
  file(READ "${OUTPUT}" previous)
endif()
if(NOT previous STREQUAL content)
  file(WRITE "${OUTPUT}" "${content}")
endif()

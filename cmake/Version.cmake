# The version shown by Cadeos: the date of the last commit, its number in that
# day and its short hash ("2026-12-02.7 (5ecb6da)": the 7th commit of December 2;
# the number to tell, the hash to find that state), "modified" with uncommitted
# changes ("2026-12-02.7 (5ecb6da, modified)"). Run at every build (script mode): SOURCE_DIR, OUTPUT.
#   - a git clone: asked to git;
#   - a ZIP / tarball made by GitHub (git archive): src/version.txt, whose
#     $Format$ placeholder git filled in (export-subst, .gitattributes): the date
#     and the short hash, no number (git cannot count there);
#   - neither: "unknown version".
set(version "")
find_package(Git QUIET)
if(GIT_FOUND AND EXISTS "${SOURCE_DIR}/.git")
  # The commit dates, newest first: the last commit's date, and how many have it.
  execute_process(COMMAND "${GIT_EXECUTABLE}" log "--format=%cs"
                  WORKING_DIRECTORY "${SOURCE_DIR}" OUTPUT_VARIABLE dates
                  OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if(dates)
    string(REPLACE "\n" ";" dates "${dates}")
    list(GET dates 0 day)
    set(number 0)
    foreach(d IN LISTS dates)
      if(d STREQUAL day)
        math(EXPR number "${number} + 1")
      endif()
    endforeach()
    execute_process(COMMAND "${GIT_EXECUTABLE}" log -1 "--format=%h"
                    WORKING_DIRECTORY "${SOURCE_DIR}" OUTPUT_VARIABLE hash
                    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    execute_process(COMMAND "${GIT_EXECUTABLE}" status --porcelain --untracked-files=no
                    WORKING_DIRECTORY "${SOURCE_DIR}" OUTPUT_VARIABLE changes ERROR_QUIET)
    if(changes)
      set(hash "${hash}, modified")
    endif()
    set(version "${day}.${number} (${hash})")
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

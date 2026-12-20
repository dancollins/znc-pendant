execute_process(
  COMMAND git -C ${SRC} rev-parse --short=7 HEAD
  OUTPUT_VARIABLE hash
  OUTPUT_STRIP_TRAILING_WHITESPACE
  RESULT_VARIABLE hash_status
  ERROR_QUIET
)
if(NOT hash_status EQUAL 0 OR hash STREQUAL "")
  set(hash "unknown")
endif()

execute_process(
  COMMAND git -C ${SRC} diff --quiet HEAD --
  RESULT_VARIABLE dirty_status
  ERROR_QUIET
)
if(dirty_status EQUAL 1)
  string(APPEND hash "+")
endif()

set(content "#define APP_GIT_VERSION \"${hash}\"\n")
if(EXISTS ${OUT})
  file(READ ${OUT} old)
else()
  set(old "")
endif()
if(NOT old STREQUAL content)
  file(WRITE ${OUT} "${content}")
endif()

# Synchronize the build-tree private libmpv runtime directory to the current
# pinned archive's library list, pruning retired managed libraries while
# preserving any unrelated files outside the managed deployment.

if(NOT DEFINED DEST_DIR OR DEST_DIR STREQUAL "")
  message(FATAL_ERROR "DEST_DIR is required")
endif()
if(NOT DEFINED MANIFEST_SRC OR NOT EXISTS "${MANIFEST_SRC}")
  message(FATAL_ERROR "MANIFEST_SRC is required")
endif()

file(MAKE_DIRECTORY "${DEST_DIR}")
file(STRINGS "${MANIFEST_SRC}" _desired_sources)

set(_desired_names "")
foreach(_src IN LISTS _desired_sources)
  if(_src STREQUAL "")
    continue()
  endif()
  get_filename_component(_name "${_src}" NAME)
  list(APPEND _desired_names "${_name}")
endforeach()

set(_state_file "${DEST_DIR}/.mikai-mpv-managed.txt")
if(EXISTS "${_state_file}")
  file(STRINGS "${_state_file}" _previous_names)
  foreach(_old IN LISTS _previous_names)
    if(_old STREQUAL "")
      continue()
    endif()
    list(FIND _desired_names "${_old}" _idx)
    if(_idx EQUAL -1 AND EXISTS "${DEST_DIR}/${_old}")
      file(REMOVE "${DEST_DIR}/${_old}")
    endif()
  endforeach()
endif()

foreach(_src IN LISTS _desired_sources)
  if(_src STREQUAL "")
    continue()
  endif()
  get_filename_component(_name "${_src}" NAME)
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${_src}" "${DEST_DIR}/${_name}"
    RESULT_VARIABLE _copy_rc)
  if(NOT _copy_rc EQUAL 0)
    message(FATAL_ERROR "Failed to copy ${_src} to ${DEST_DIR}/${_name}")
  endif()
endforeach()

string(JOIN "\n" _state_content ${_desired_names})
if(NOT _state_content STREQUAL "")
  string(APPEND _state_content "\n")
endif()
file(WRITE "${_state_file}" "${_state_content}")

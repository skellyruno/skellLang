if(NOT DEFINED PROGRAM)
  message(FATAL_ERROR "Missing adaptive profile test executable")
endif()
# Separate processes: only the versioned serialized hint crosses the pipe.
execute_process(
  COMMAND "${PROGRAM}" --emit
  COMMAND "${PROGRAM}" --reuse
  RESULTS_VARIABLE statuses
  OUTPUT_VARIABLE output
  ERROR_VARIABLE errors
  TIMEOUT 30)
foreach(status IN LISTS statuses)
  if(NOT status STREQUAL "0")
    message(FATAL_ERROR "Profile process failed: ${statuses}\n${errors}\n${output}")
  endif()
endforeach()
if(NOT output MATCHES "PASS: cross-process profile")
  message(FATAL_ERROR "Missing profile qualification result: ${output}")
endif()
message(STATUS "${output}")

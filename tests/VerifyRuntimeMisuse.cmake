set(accessors packages contexts navigation sensors settings controls recordings values preferences userColor)
if(EDITOR)
  list(APPEND accessors editors)
endif()

foreach(stage IN ITEMS before-init shutdown)
  foreach(qualifier IN ITEMS mutable const)
    set(current_accessors ${accessors})
    if(qualifier STREQUAL "mutable")
      list(APPEND current_accessors setUserColor)
    endif()
    foreach(accessor IN LISTS current_accessors)
      execute_process(
        COMMAND "${TEST_EXE}" "${stage}" "${qualifier}" "${accessor}"
        RESULT_VARIABLE result
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
        TIMEOUT 8)
      if(NOT result STREQUAL "73")
        message(FATAL_ERROR "${stage} ${qualifier} ${accessor}: expected precondition termination, got ${result}\n${output}\n${error}")
      endif()
    endforeach()
  endforeach()
endforeach()

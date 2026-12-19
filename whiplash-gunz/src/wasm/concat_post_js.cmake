if(NOT DEFINED OUTPUT)
    message(FATAL_ERROR "OUTPUT is required")
endif()

if(NOT DEFINED INPUTS)
    message(FATAL_ERROR "INPUTS is required")
endif()

file(WRITE "${OUTPUT}" "")

foreach(input IN LISTS INPUTS)
    if(NOT EXISTS "${input}")
        message(FATAL_ERROR "Missing post-js input: ${input}")
    endif()

    file(READ "${input}" content)
    file(APPEND "${OUTPUT}" "${content}\n")
endforeach()

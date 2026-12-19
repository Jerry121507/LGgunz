cmake_minimum_required(VERSION 3.10)
project(D3D9WrapperPoC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Source files
set(SOURCES
    main.cpp
    d3d9.cpp
)

# Create executable
add_executable(d3d9-poc ${SOURCES})

# Emscripten-specific settings
if(EMSCRIPTEN)
    # Emscripten flags for WebGL 2.0
    set(EMSCRIPTEN_LINK_FLAGS
        "-s USE_WEBGL2=1"
        "-s FULL_ES3=1"
        "-s WASM=1"
        "-s ALLOW_MEMORY_GROWTH=1"
        "--shell-file ${CMAKE_CURRENT_SOURCE_DIR}/shell.html"
    )
    
    # Join flags into a single string
    string(REPLACE ";" " " EMSCRIPTEN_LINK_FLAGS_STR "${EMSCRIPTEN_LINK_FLAGS}")
    
    set_target_properties(d3d9-poc PROPERTIES
        LINK_FLAGS "${EMSCRIPTEN_LINK_FLAGS_STR}"
        SUFFIX ".html"
    )
    
    message(STATUS "Configuring for Emscripten/WebAssembly build")
endif()

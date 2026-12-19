cmake_minimum_required(VERSION 3.0)
project(GunZMatchServer)

# Forward to the main src/ build tree.
# Variables like USE_WEBSOCKET are passed via -D on the cmake command line.
set(CMAKE_INSTALL_PREFIX "${CMAKE_CURRENT_LIST_DIR}" CACHE PATH "" FORCE)

# Include the main source CMakeLists (same dir-level trick: use add_subdirectory)
get_filename_component(SRC_DIR "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
add_subdirectory("${SRC_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/src_build")

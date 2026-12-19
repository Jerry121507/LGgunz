file(GLOB src
    "Include/*.h"
    "Source/*.cpp"
)

add_target(NAME CSCommon TYPE STATIC SOURCES "${src}")

target_include_directories(CSCommon PUBLIC
	.
	Include
	../SafeUDP/Include
	../RealSpace2/Include
	../sdk/dx9/Include
	../sdk
	../sdk/asio/include
	../MCountryFilter/Include
	../sdk/rapidxml/include
	../cml/Include
	${LIBSODIUM_INCLUDE_DIRS}
)

target_link_libraries(CSCommon PUBLIC
	cml
	rapidxml
	sodium)

if (USE_WEBSOCKET)
    target_compile_definitions(CSCommon PUBLIC USE_WEBSOCKET)

    # websocketpp and standalone Asio headers
    target_include_directories(CSCommon PUBLIC
        ../sdk/websocketpp
        ../sdk/asio/include
    )

    # Windows: apply _WIN32_WINNT=0x0600 only to WebSocketListener.cpp
    # (targetver.h sets 0x0501 which is too low for websocketpp)
    if (WIN32)
        set_source_files_properties(
            "${CMAKE_CURRENT_SOURCE_DIR}/Source/WebSocketListener.cpp"
            PROPERTIES COMPILE_DEFINITIONS "_WIN32_WINNT=0x0600;WINVER=0x0600"
        )
    endif()
endif()

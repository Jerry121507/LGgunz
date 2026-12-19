file(GLOB src
    "Include/*.h"
    "source/*.cpp"
    "source/*.c"
)

add_target(NAME cml TYPE STATIC SOURCES "${src}")

target_include_directories(cml PUBLIC
	.
	Include
	${ZLIB_INCLUDE_DIR}
)

if (NOT EMSCRIPTEN)
	target_include_directories(cml PUBLIC
		${OPENSSL_INCLUDE_DIR}
		../sdk/curl/include
	)
endif()

target_include_directories(cml PUBLIC
	../sdk/rapidxml/include
	../sdk/rapidjson/include
)


if (WIN32)
	target_link_libraries(cml PUBLIC
		rpcrt4.lib
	)
endif()

if (UNIX)
	target_include_directories(cml PUBLIC ../sdk/pevents/src)
	target_link_libraries(cml PUBLIC pthread pevents)
endif()


target_link_libraries(cml PUBLIC
	${ZLIB_LIBRARY}
)

if (NOT EMSCRIPTEN)
	target_link_libraries(cml PUBLIC
		${OPENSSL_LIBRARIES}
		curl
	)
endif()
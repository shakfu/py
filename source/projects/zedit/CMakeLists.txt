include(${CMAKE_CURRENT_SOURCE_DIR}/../../max-sdk-base/script/max-pretarget.cmake)

if(WIN32)
	message(STATUS "zedit: skipped, spore does not serve static files on Windows")
	return()
endif()

set(SPORE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/spore)

python3_external(
    PROJECT_NAME ${PROJECT_NAME}
    BUILD_VARIANT ${BUILD_VARIANT}
    OTHER_SOURCE
        ${SPORE_DIR}/src/buf.c
        ${SPORE_DIR}/src/http.c
        ${SPORE_DIR}/src/json.c
        ${SPORE_DIR}/src/server.c
        ${SPORE_DIR}/src/static.c
    INCLUDE_DIRS
        ${CMAKE_CURRENT_SOURCE_DIR}/../mamba # py.h
        ${SPORE_DIR}/include
)

if(APPLE AND NOT BUILD_VARIANT STREQUAL local)
	# serve the page from the bundle, not from the source folder
	target_compile_definitions(${PROJECT_NAME} PRIVATE RELEASE)

	# the copy below only runs on a relink
	file(GLOB_RECURSE WEB_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/web/public/*)
	set_property(TARGET ${PROJECT_NAME} APPEND PROPERTY LINK_DEPENDS ${WEB_FILES})

	set(RESOURCES "${CMAKE_LIBRARY_OUTPUT_DIRECTORY}/${${PROJECT_NAME}_EXTERN_OUTPUT_NAME}.mxo/Contents/Resources")

	add_custom_command(
		TARGET ${PROJECT_NAME}
		POST_BUILD
		COMMAND mkdir -p ${RESOURCES}
		COMMAND cp -rf web/public ${RESOURCES}
		WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
		COMMENT "Generating public web directory"
	)
endif()

if(APPLE AND BUILD_VARIANT STREQUAL static-ext)
	# other externals' extension modules would bind to an exported Python C API
	target_link_options(${PROJECT_NAME} PRIVATE -Wl,-exported_symbol,_ext_main)
endif()

# py.h and the web server without Max; skipped (77) without python3-config
add_test(NAME zedit_harness
	COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/run.sh ${CMAKE_CURRENT_BINARY_DIR}/harness)
set_tests_properties(zedit_harness PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../max-sdk-base/script/max-posttarget.cmake)

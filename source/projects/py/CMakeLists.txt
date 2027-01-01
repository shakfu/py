include(${CMAKE_CURRENT_SOURCE_DIR}/../../max-sdk-base/script/max-pretarget.cmake)

include(${CMAKE_SOURCE_DIR}/source/scripts/cmake/fn_python3_external.cmake)


option(INCLUDE_NUMPY "include numpy headers if available")
option(INCLUDE_API_MODULE "include api c module" ON)
option(REGEN_API_MODULE "enable cython regen of api.c if api.pyx is modified")
option(RESTRICTED_PYTHON "use the prelude that replaces eval with name lookup")

set(SCRIPTS ${CMAKE_CURRENT_SOURCE_DIR}/scripts)
set(API_PYX_FILE ${CMAKE_CURRENT_SOURCE_DIR}/api.pyx)
set(API_C_FILE ${CMAKE_CURRENT_SOURCE_DIR}/api.c)

set(PROJECT_SOURCE
	${CMAKE_CURRENT_SOURCE_DIR}/py.c
	${CMAKE_CURRENT_SOURCE_DIR}/py_editor.c
	$<$<BOOL:${INCLUDE_API_MODULE}>:${API_C_FILE}>
)

# Info.plist.in takes PACKAGE_VERSION
set(VERSION_FILE ${CMAKE_CURRENT_SOURCE_DIR}/py_version.h)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${VERSION_FILE})
file(STRINGS ${VERSION_FILE} PACKAGE_VERSION REGEX "define PY_MXO_VERSION")
string(REGEX REPLACE ".*\"(.*)\".*" "\\1" PACKAGE_VERSION "${PACKAGE_VERSION}")

python3_external(
    PROJECT_NAME ${PROJECT_NAME}
    BUILD_VARIANT ${BUILD_VARIANT}
    PROJECT_SOURCE ${PROJECT_SOURCE}
    COMPILE_DEFINITIONS
    	$<$<BOOL:${RESTRICTED_PYTHON}>:RESTRICTED_PYTHON>
)

if(INCLUDE_NUMPY)
	# optionally add numpy_header
	execute_process(
		COMMAND ${Python3_EXECUTABLE} ${SCRIPTS}/check_numpy.py --include
		OUTPUT_VARIABLE NUMPY_HEADERS
		RESULT_VARIABLE NUMPY_HEADERS_RESULT
	)

	if (NUMPY_HEADERS_RESULT EQUAL 0) # 0 == SUCCESS
		message(STATUS "INCLUDING NUMPY_HEADERS")
		message(STATUS "NUMPY_HEADERS: " ${NUMPY_HEADERS})
		include_directories("${NUMPY_HEADERS}")
		add_compile_definitions(INCLUDE_NUMPY=1)
	else()
		message(STATUS "NOT INCLUDING NUMPY_HEADERS: NUMPY NOT FOUND")
	endif()
endif()


if(INCLUDE_API_MODULE AND REGEN_API_MODULE)

	add_custom_command(
		OUTPUT ${API_C_FILE}
		DEPENDS ${API_PYX_FILE}
		COMMAND cython -3 --timestamps -E INCLUDE_NUMPY=${CYTHON_INCL_NUMPY} ${API_PYX_FILE}
		WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
		COMMENT "Generating api.c"
	)

	add_custom_target(api_c
		ALL
		DEPENDS ${API_C_FILE}
	)

	add_dependencies(${PROJECT_NAME} api_c)

endif()


if(INCLUDE_API_MODULE)
	# Type stub for the built-in `api` module: py_code passes it to its language server.
	set(API_STUB_DIR $<TARGET_BUNDLE_DIR:${PROJECT_NAME}>/Contents/Resources/stubs)
	add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E make_directory ${API_STUB_DIR}
		COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_SOURCE_DIR}/api.pyi ${API_STUB_DIR}/api.pyi
	)
endif()

# clocking, sequencer and music: py_init adds this folder to sys.path.
set(MODULES_DIR $<TARGET_BUNDLE_DIR:${PROJECT_NAME}>/Contents/Resources/modules)
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E make_directory ${MODULES_DIR}
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		${CMAKE_CURRENT_SOURCE_DIR}/modules/clocking.py
		${CMAKE_CURRENT_SOURCE_DIR}/modules/music.py
		${CMAKE_CURRENT_SOURCE_DIR}/modules/sequencer.py
		${MODULES_DIR}
)

# api.pyi must match api.pyx; skipped (77) without Cython.
find_program(CYTHON_PROGRAM cython)
if(CYTHON_PROGRAM)
	file(STRINGS ${CYTHON_PROGRAM} CYTHON_SHEBANG LIMIT_COUNT 1)
	string(REGEX REPLACE "^#! *" "" CYTHON_PYTHON "${CYTHON_SHEBANG}")
	add_test(NAME py_api_stub
		COMMAND ${CYTHON_PYTHON} ${SCRIPTS}/gen_api_stub.py --check ${API_PYX_FILE} ${CMAKE_CURRENT_SOURCE_DIR}/api.pyi)
	set_tests_properties(py_api_stub PROPERTIES SKIP_RETURN_CODE 77)
endif()

# py_repl_support.py, py_ext_support.py and their embedded headers; plain Python, no pytest needed
find_program(PY_TEST_PYTHON python3)
if(PY_TEST_PYTHON)
	add_test(NAME py_repl_support
		COMMAND ${PY_TEST_PYTHON} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_py_repl_support.py)
	add_test(NAME py_ext_support
		COMMAND ${PY_TEST_PYTHON} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_py_ext_support.py)
	add_test(NAME py_modules
		COMMAND ${PY_TEST_PYTHON} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_module_tests.py)
endif()

# py.c's A_CANT repl methods against embedded CPython; skipped (77) without python3-config
add_test(NAME py_repl_harness
	COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/repl_harness/run.sh ${CMAKE_CURRENT_BINARY_DIR}/repl_harness)
set_tests_properties(py_repl_harness PROPERTIES SKIP_RETURN_CODE 77)

# py.c and api.c in a fake Max; skipped (77) without python3-config
add_test(NAME py_host_harness
	COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/host_harness/run.sh ${CMAKE_CURRENT_BINARY_DIR}/host_harness)
set_tests_properties(py_host_harness PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)

# The same with the leak-check option of py_config.h
add_test(NAME py_host_harness_finalize
	COMMAND ${CMAKE_COMMAND} -E env CFLAGS=-DPY_FINALIZE_ON_LAST_FREE=1
		sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/host_harness/run.sh ${CMAKE_CURRENT_BINARY_DIR}/host_harness_finalize)
set_tests_properties(py_host_harness_finalize PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../max-sdk-base/script/max-posttarget.cmake)

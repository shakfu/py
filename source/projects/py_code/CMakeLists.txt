# py_code: Python editor for [py] on mxcode, tree-sitter highlighting, LSP client.
# Links neither Python nor MSP: it emits `exec`/`eval` messages.

# OFF builds lsp/process_none.cpp: no language server, local completion only.
option(PYC_LSP "Language server support" ON)
if (NOT PYC_LSP)
    set(PYC_PROCESS process_none)
elseif (WIN32)
    set(PYC_PROCESS process_win)
else ()
    set(PYC_PROCESS process_posix)
endif ()

# Headless: syntax, LSP client, Python environment lookup.
file(GLOB PY_CODE_CORE_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/core/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/lsp/*.cpp)
foreach (backend process_none process_win process_posix)
    if (NOT backend STREQUAL PYC_PROCESS)
        list(REMOVE_ITEM PY_CODE_CORE_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/lsp/${backend}.cpp)
    endif ()
endforeach ()

file(GLOB PY_CODE_TESTS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/*_test.cpp)
list(FILTER PY_CODE_TESTS EXCLUDE REGEX "integration_test\\.cpp$") # own main(), below
if (PYC_LSP)
    list(REMOVE_ITEM PY_CODE_TESTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/lsp_none_test.cpp)
else ()
    list(REMOVE_ITEM PY_CODE_TESTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/lsp_fake_test.cpp)
endif ()

mxcode_add_external(
    SOURCES py_code.cpp
    CORE_SOURCES py_syntax.cpp ${PY_CODE_CORE_SOURCES}
    GRAMMARS ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/tree-sitter-python/src
    TESTS ${PY_CODE_TESTS})
target_include_directories(py_code_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../../thirdparty/nlohmann/include)

# Windows has python.exe, not python3: run tests/fake_lsp.py with the interpreter CMake finds.
find_package(Python3 COMPONENTS Interpreter)
if (NOT Python3_EXECUTABLE)
    set(Python3_EXECUTABLE python3)
endif ()
file(TO_CMAKE_PATH "${Python3_EXECUTABLE}" PY_CODE_TEST_PYTHON)
target_compile_definitions(py_code_tests PRIVATE
    PY_CODE_TEST_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests"
    PY_CODE_TEST_PYTHON="${PY_CODE_TEST_PYTHON}")

# Real-server integration (pylsp through the login shell); exits 77 when absent.
# Needs the api stub of the py host, so it builds only there.
if (PYC_LSP AND NOT WIN32 AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../py/api.pyi)
    get_property(MXCODE_TESTS_DIR GLOBAL PROPERTY MXCODE_TESTS_DIR)
    add_executable(py_code_lsp_integration tests/lsp_integration_test.cpp)
    target_include_directories(py_code_lsp_integration PRIVATE ${MXCODE_TESTS_DIR})
    target_link_libraries(py_code_lsp_integration PRIVATE py_code_core)
    set_target_properties(py_code_lsp_integration PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
    target_compile_definitions(py_code_lsp_integration PRIVATE
        PY_API_STUB="${CMAKE_CURRENT_SOURCE_DIR}/../py/api.pyi")
    add_test(NAME py_code_lsp_integration COMMAND py_code_lsp_integration)
    set_tests_properties(py_code_lsp_integration PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
endif ()

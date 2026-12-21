# CMake generated Testfile for 
# Source directory: /Users/sa/projects/personal/py/source/projects/py_code
# Build directory: /Users/sa/projects/personal/py/build-mxlocal/source/projects/py_code
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test("py_code_tests" "/Users/sa/projects/personal/py/build-mxlocal/source/projects/py_code/py_code_tests")
set_tests_properties("py_code_tests" PROPERTIES  _CMAKE_TEST_BUILD_DEPENDS "/Users/sa/projects/personal/py/build-mxlocal/source/projects/py_code/py_code_tests" _BACKTRACE_TRIPLES "/Users/sa/projects/personal/mx-code/cmake/mxcode.cmake;96;add_test;/Users/sa/projects/personal/mx-code/cmake/mxcode.cmake;27;_mxcode_external_targets;/Users/sa/projects/personal/py/source/projects/py_code/CMakeLists.txt;32;mxcode_add_external;/Users/sa/projects/personal/py/source/projects/py_code/CMakeLists.txt;0;")
add_test("py_code_lsp_integration" "/Users/sa/projects/personal/py/build-mxlocal/source/projects/py_code/py_code_lsp_integration")
set_tests_properties("py_code_lsp_integration" PROPERTIES  SKIP_RETURN_CODE "77" TIMEOUT "120" _CMAKE_TEST_BUILD_DEPENDS "/Users/sa/projects/personal/py/build-mxlocal/source/projects/py_code/py_code_lsp_integration" _BACKTRACE_TRIPLES "/Users/sa/projects/personal/py/source/projects/py_code/CMakeLists.txt;59;add_test;/Users/sa/projects/personal/py/source/projects/py_code/CMakeLists.txt;0;")

# CMake generated Testfile for 
# Source directory: /Users/sa/projects/personal/py/source/projects/py
# Build directory: /Users/sa/projects/personal/py/build-mxlocal/source/projects/py
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test("py_api_stub" "/opt/homebrew/opt/python@3.14/bin/python3.14" "/Users/sa/projects/personal/py/source/projects/py/scripts/gen_api_stub.py" "--check" "/Users/sa/projects/personal/py/source/projects/py/api.pyx" "/Users/sa/projects/personal/py/source/projects/py/api.pyi")
set_tests_properties("py_api_stub" PROPERTIES  SKIP_RETURN_CODE "77" _CMAKE_TEST_BUILD_DEPENDS "" _BACKTRACE_TRIPLES "/Users/sa/projects/personal/py/source/projects/py/CMakeLists.txt;81;add_test;/Users/sa/projects/personal/py/source/projects/py/CMakeLists.txt;0;")
add_test("py_repl_support" "/opt/homebrew/bin/python3" "-B" "/Users/sa/projects/personal/py/source/projects/py/tests/test_py_repl_support.py")
set_tests_properties("py_repl_support" PROPERTIES  _CMAKE_TEST_BUILD_DEPENDS "" _BACKTRACE_TRIPLES "/Users/sa/projects/personal/py/source/projects/py/CMakeLists.txt;89;add_test;/Users/sa/projects/personal/py/source/projects/py/CMakeLists.txt;0;")
add_test("py_repl_harness" "sh" "/Users/sa/projects/personal/py/source/projects/py/tests/repl_harness/run.sh" "/Users/sa/projects/personal/py/build-mxlocal/source/projects/py/repl_harness")
set_tests_properties("py_repl_harness" PROPERTIES  SKIP_RETURN_CODE "77" _CMAKE_TEST_BUILD_DEPENDS "" _BACKTRACE_TRIPLES "/Users/sa/projects/personal/py/source/projects/py/CMakeLists.txt;94;add_test;/Users/sa/projects/personal/py/source/projects/py/CMakeLists.txt;0;")

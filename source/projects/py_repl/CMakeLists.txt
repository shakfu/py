# py_repl: interactive console box for [py] (docs/dev/py_repl-spec.md), on mx-code's console (mxrepl.h).
# Runs code in a linked py object through its A_CANT repl methods (py_repl_abi.h);
# links neither Python nor MSP. The console's core and its tests are in mx-code.
mxcode_add_external(SOURCES py_repl.cpp REPL)
target_include_directories(py_repl PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../py) # py_repl_abi.h
target_link_libraries(py_repl PRIVATE py_code_core) # PySyntax, Python names

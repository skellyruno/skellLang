cmake_minimum_required(VERSION 3.16)
project(SkellyCodexSmoke LANGUAGES CXX)
find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
enable_testing()
set(root "${CMAKE_CURRENT_LIST_DIR}/../..")
set(generated "${CMAKE_CURRENT_BINARY_DIR}/Codex.cpp")
add_custom_command(OUTPUT "${generated}"
  COMMAND "${CMAKE_COMMAND}" -E rm -f "${generated}"
  COMMAND "${Python3_EXECUTABLE}" -B -m skelllang.codex "${root}/examples/Codex.skell" "${generated}"
  WORKING_DIRECTORY "${root}"
  DEPENDS "${root}/skelllang/codex.py" "${root}/examples/Codex.skell" VERBATIM)
add_executable(CodexSmoke "${generated}")
target_compile_features(CodexSmoke PRIVATE cxx_std_17)
add_test(NAME CodexSmoke COMMAND "${Python3_EXECUTABLE}" "${root}/tests/native/check_codex.py" $<TARGET_FILE:CodexSmoke>)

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
  DEPENDS "${root}/skelllang/codex.py" "${root}/skelllang/codex_expr.py" "${root}/skelllang/typed_ir.py" "${root}/examples/Codex.skell" VERBATIM)
add_executable(CodexSmoke "${generated}")
target_compile_features(CodexSmoke PRIVATE cxx_std_17)
add_test(NAME CodexSmoke COMMAND "${Python3_EXECUTABLE}" "${root}/tests/native/check_codex.py" $<TARGET_FILE:CodexSmoke>)

set(signal "${CMAKE_CURRENT_BINARY_DIR}/Signal.inc")
add_custom_command(OUTPUT "${signal}"
  COMMAND "${CMAKE_COMMAND}" -E rm -f "${signal}"
  COMMAND "${Python3_EXECUTABLE}" -B -m skelllang.signal "${root}/examples/Nocturne.signal.skell" "${root}/examples/Nocturne.controls.skell" "${signal}"
  WORKING_DIRECTORY "${root}"
  DEPENDS "${root}/skelllang/signal.py" "${root}/skelllang/talk.py" "${root}/skelllang/native_controls.py"
    "${root}/examples/Nocturne.signal.skell" "${root}/examples/Nocturne.controls.skell" VERBATIM)
add_executable(SignalSmoke signal_smoke.cpp "${signal}")
target_include_directories(SignalSmoke PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_features(SignalSmoke PRIVATE cxx_std_17)
add_test(NAME SignalSmoke COMMAND SignalSmoke)

set(flow "${CMAKE_CURRENT_BINARY_DIR}/CodexFlow.cpp")
add_custom_command(OUTPUT "${flow}"
  COMMAND "${CMAKE_COMMAND}" -E rm -f "${flow}"
  COMMAND "${Python3_EXECUTABLE}" -B -m skelllang.codex "${root}/examples/CodexGame.skell" "${flow}"
  WORKING_DIRECTORY "${root}"
  DEPENDS "${root}/skelllang/codex.py" "${root}/skelllang/codex_expr.py" "${root}/skelllang/typed_ir.py" "${root}/examples/CodexGame.skell" VERBATIM)
add_executable(CodexFlow "${flow}")
target_compile_features(CodexFlow PRIVATE cxx_std_17)
add_test(NAME CodexFlow COMMAND "${Python3_EXECUTABLE}" "${root}/tests/native/check_flow.py" $<TARGET_FILE:CodexFlow>)

set(soul "${CMAKE_CURRENT_BINARY_DIR}/CodexSoul.cpp")
add_custom_command(OUTPUT "${soul}"
  COMMAND "${CMAKE_COMMAND}" -E rm -f "${soul}"
  COMMAND "${Python3_EXECUTABLE}" -B -m skelllang.codex "${root}/examples/CodexSoul.skell" "${soul}"
  WORKING_DIRECTORY "${root}"
  DEPENDS "${root}/skelllang/codex.py" "${root}/skelllang/codex_expr.py" "${root}/skelllang/typed_ir.py" "${root}/skelllang/soul.py" "${root}/examples/CodexSoul.skell" VERBATIM)
add_executable(CodexSoul "${soul}")
target_compile_features(CodexSoul PRIVATE cxx_std_17)
add_test(NAME CodexSoul COMMAND "${Python3_EXECUTABLE}" "${root}/tests/native/check_soul.py" $<TARGET_FILE:CodexSoul>)

set(relic "${CMAKE_CURRENT_BINARY_DIR}/CodexRelic.cpp")
add_custom_command(OUTPUT "${relic}"
  COMMAND "${CMAKE_COMMAND}" -E rm -f "${relic}"
  COMMAND "${Python3_EXECUTABLE}" -B -m skelllang.codex "${root}/examples/CodexRelic.skell" "${relic}" --relic-root "${root}/examples/crypts"
  WORKING_DIRECTORY "${root}"
  DEPENDS "${root}/skelllang/codex.py" "${root}/skelllang/codex_expr.py" "${root}/skelllang/typed_ir.py" "${root}/skelllang/soul.py" "${root}/skelllang/relic.py"
    "${root}/examples/CodexRelic.skell" "${root}/examples/crypts/vitality.skell" VERBATIM)
add_executable(CodexRelic "${relic}")
target_compile_features(CodexRelic PRIVATE cxx_std_17)
add_test(NAME CodexRelic COMMAND "${Python3_EXECUTABLE}" "${root}/tests/native/check_relic.py" $<TARGET_FILE:CodexRelic>)

find_package(Threads REQUIRED)
set(phantom "${CMAKE_CURRENT_BINARY_DIR}/CodexPhantom.cpp")
add_custom_command(OUTPUT "${phantom}"
  COMMAND "${CMAKE_COMMAND}" -E rm -f "${phantom}"
  COMMAND "${Python3_EXECUTABLE}" -B -m skelllang.codex "${root}/examples/CodexPhantom.skell" "${phantom}"
  WORKING_DIRECTORY "${root}"
  DEPENDS "${root}/skelllang/codex.py" "${root}/skelllang/codex_expr.py" "${root}/skelllang/typed_ir.py" "${root}/skelllang/soul.py" "${root}/skelllang/relic.py"
    "${root}/examples/CodexPhantom.skell" VERBATIM)
add_executable(CodexPhantom "${phantom}")
target_compile_features(CodexPhantom PRIVATE cxx_std_17)
target_link_libraries(CodexPhantom PRIVATE Threads::Threads)
add_test(NAME CodexPhantom COMMAND "${Python3_EXECUTABLE}" "${root}/tests/native/check_phantom.py" $<TARGET_FILE:CodexPhantom>)

set(lingo "${CMAKE_CURRENT_BINARY_DIR}/SkelleneseLingo.cpp")
add_custom_command(OUTPUT "${lingo}"
  COMMAND "${CMAKE_COMMAND}" -E rm -f "${lingo}"
  COMMAND "${Python3_EXECUTABLE}" -B -m skelllang.skellenese compile "${root}/examples/SkelleneseLingo.skell" "${lingo}"
  WORKING_DIRECTORY "${root}"
  DEPENDS "${root}/skelllang/skellenese.py" "${root}/skelllang/codex.py"
    "${root}/skelllang/soul.py" "${root}/skelllang/relic.py" "${root}/examples/SkelleneseLingo.skell" VERBATIM)
add_executable(SkelleneseLingo "${lingo}")
target_compile_features(SkelleneseLingo PRIVATE cxx_std_17)
add_test(NAME SkelleneseLingo COMMAND "${Python3_EXECUTABLE}" "${root}/tests/native/check_lingo.py" $<TARGET_FILE:SkelleneseLingo>)

set(rune "${CMAKE_CURRENT_BINARY_DIR}/Rune.hpp")
add_custom_command(OUTPUT "${rune}"
  COMMAND "${CMAKE_COMMAND}" -E rm -f "${rune}"
  COMMAND "${Python3_EXECUTABLE}" -B -m skelllang.rune "${root}/examples/SkellRune.skell" "${rune}" --target cpp
  WORKING_DIRECTORY "${root}"
  DEPENDS "${root}/skelllang/rune.py" "${root}/skelllang/typed_ir.py" "${root}/skelllang/rune_ir.py" "${root}/skelllang/rune_wasm.py" "${root}/examples/SkellRune.skell" VERBATIM)
add_executable(RuneSmoke rune_smoke.cpp "${rune}")
target_include_directories(RuneSmoke PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_features(RuneSmoke PRIVATE cxx_std_17)
add_test(NAME RuneSmoke COMMAND RuneSmoke)

set(rt "${CMAKE_CURRENT_BINARY_DIR}/RuneAudioRT.hpp")
set(rawrt "${CMAKE_CURRENT_BINARY_DIR}/RuneAudioRaw.hpp")
add_custom_command(OUTPUT "${rt}" "${rawrt}"
  COMMAND "${CMAKE_COMMAND}" -E rm -f "${rt}" "${rawrt}"
  COMMAND "${Python3_EXECUTABLE}" -B -m skelllang.rune "${root}/examples/RuneAudio.skell" "${rt}" --target realtime
  COMMAND "${Python3_EXECUTABLE}" -B -m skelllang.rune "${root}/examples/RuneAudio.skell" "${rawrt}" --target realtime --no-opt
  WORKING_DIRECTORY "${root}"
  DEPENDS "${root}/skelllang/rune.py" "${root}/skelllang/typed_ir.py" "${root}/skelllang/rune_ir.py" "${root}/skelllang/rune_parser.py" "${root}/skelllang/rune_realtime.py" "${root}/examples/RuneAudio.skell" VERBATIM)
add_executable(RuneRealtimeSmoke rune_realtime_smoke.cpp "${rt}" "${rawrt}")
target_include_directories(RuneRealtimeSmoke PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_features(RuneRealtimeSmoke PRIVATE cxx_std_17)
if(MSVC)
  target_compile_options(RuneRealtimeSmoke PRIVATE /W4 /WX /EHs-c-)
else()
  target_compile_options(RuneRealtimeSmoke PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-exceptions -fno-fast-math)
endif()
add_test(NAME RuneRealtimeSmoke COMMAND RuneRealtimeSmoke)

set(vec "${CMAKE_CURRENT_BINARY_DIR}/RuneVector.hpp")
set(vecrt "${CMAKE_CURRENT_BINARY_DIR}/RuneVectorRT.hpp")
add_custom_command(OUTPUT "${vec}" "${vecrt}"
  COMMAND "${CMAKE_COMMAND}" -E rm -f "${vec}" "${vecrt}"
  COMMAND "${Python3_EXECUTABLE}" -B -m skelllang.rune "${root}/examples/RuneVector.skell" "${vec}" --target vector
  COMMAND "${Python3_EXECUTABLE}" -B -m skelllang.rune "${root}/examples/RuneVector.skell" "${vecrt}" --target realtime
  WORKING_DIRECTORY "${root}"
  DEPENDS "${root}/skelllang/rune.py" "${root}/skelllang/typed_ir.py" "${root}/skelllang/rune_ir.py" "${root}/skelllang/rune_parser.py" "${root}/skelllang/rune_vector.py" "${root}/skelllang/rune_realtime.py" "${root}/examples/RuneVector.skell" VERBATIM)
foreach(target RuneVectorSmoke RuneVectorScalarSmoke)
  add_executable(${target} rune_vector_smoke.cpp "${vec}" "${vecrt}")
  target_compile_features(${target} PRIVATE cxx_std_17)
  target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /WX /fp:strict)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-exceptions -fno-fast-math -ffp-contract=off)
  endif()
  add_test(NAME ${target} COMMAND ${target})
endforeach()
add_dependencies(RuneVectorScalarSmoke RuneVectorSmoke)
target_compile_definitions(RuneVectorScalarSmoke PRIVATE SKELLY_RUNE_SCALAR=1)

foreach(graph Echo2 Contour2)
  add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${graph}.hpp"
    COMMAND "${CMAKE_COMMAND}" -E rm -f "${CMAKE_CURRENT_BINARY_DIR}/${graph}.hpp"
    COMMAND "${Python3_EXECUTABLE}" -B -m skelllang.signal2
      "${root}/examples/${graph}.signal.skell" "${root}/examples/${graph}.controls.skell"
      "${CMAKE_CURRENT_BINARY_DIR}/${graph}.hpp"
    WORKING_DIRECTORY "${root}"
    DEPENDS "${root}/skelllang/signal2.py" "${root}/skelllang/talk.py" "${root}/skelllang/native_controls.py"
      "${root}/examples/${graph}.signal.skell" "${root}/examples/${graph}.controls.skell" VERBATIM)
endforeach()
add_executable(Signal2Smoke signal2_smoke.cpp "${CMAKE_CURRENT_BINARY_DIR}/Echo2.hpp" "${CMAKE_CURRENT_BINARY_DIR}/Contour2.hpp")
target_compile_features(Signal2Smoke PRIVATE cxx_std_17)
target_include_directories(Signal2Smoke PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
if(MSVC)
  target_compile_options(Signal2Smoke PRIVATE /W4 /WX /fp:strict)
else()
  target_compile_options(Signal2Smoke PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-fast-math -ffp-contract=off)
endif()
add_test(NAME Signal2Smoke COMMAND Signal2Smoke)

set(vault "${CMAKE_CURRENT_BINARY_DIR}/CodexVault.cpp")
add_custom_command(OUTPUT "${vault}"
  COMMAND "${CMAKE_COMMAND}" -E rm -f "${vault}"
  COMMAND "${Python3_EXECUTABLE}" -B -m skelllang.codex "${root}/examples/CodexVault.skell" "${vault}"
  WORKING_DIRECTORY "${root}"
  DEPENDS "${root}/skelllang/codex.py" "${root}/skelllang/codex_expr.py" "${root}/skelllang/typed_ir.py" "${root}/skelllang/soul.py" "${root}/examples/CodexVault.skell" VERBATIM)
add_executable(CodexVault "${vault}")
target_compile_features(CodexVault PRIVATE cxx_std_17)
add_test(NAME CodexVault COMMAND "${Python3_EXECUTABLE}" "${root}/tests/native/check_vault.py" $<TARGET_FILE:CodexVault>)

set(library "${CMAKE_CURRENT_BINARY_DIR}/CodexLibrary.cpp")
add_custom_command(OUTPUT "${library}"
  COMMAND "${CMAKE_COMMAND}" -E rm -f "${library}"
  COMMAND "${Python3_EXECUTABLE}" -B -m skelllang.codex "${root}/examples/CodexLibrary.skell" "${library}"
  WORKING_DIRECTORY "${root}"
  DEPENDS "${root}/skelllang/codex.py" "${root}/skelllang/codex_expr.py" "${root}/skelllang/typed_ir.py" "${root}/skelllang/codex_expr.py"
    "${root}/skelllang/typed_ir.py" "${root}/skelllang/soul.py" "${root}/examples/CodexLibrary.skell" VERBATIM)
add_executable(CodexLibrary "${library}")
target_compile_features(CodexLibrary PRIVATE cxx_std_17)
add_test(NAME CodexLibrary COMMAND "${Python3_EXECUTABLE}" "${root}/tests/native/check_library.py" $<TARGET_FILE:CodexLibrary>)

set(gainblock "${CMAKE_CURRENT_BINARY_DIR}/RuneGainBlock.hpp")
add_custom_command(OUTPUT "${gainblock}"
  COMMAND "${CMAKE_COMMAND}" -E rm -f "${gainblock}"
  COMMAND "${Python3_EXECUTABLE}" -B -m skelllang.rune "${root}/examples/RuneGainBlock.skell" "${gainblock}" --target audio-f32
  WORKING_DIRECTORY "${root}"
  DEPENDS "${root}/skelllang/rune.py" "${root}/skelllang/rune_ir.py" "${root}/skelllang/rune_audio.py"
    "${root}/skelllang/typed_ir.py" "${root}/examples/RuneGainBlock.skell" VERBATIM)
foreach(target RuneAudioF32Smoke RuneAudioF32ScalarSmoke)
  add_executable(${target} rune_audio_f32_smoke.cpp "${gainblock}")
  target_compile_features(${target} PRIVATE cxx_std_17)
  target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /WX /fp:strict)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-exceptions -fno-fast-math -ffp-contract=off)
  endif()
  add_test(NAME ${target} COMMAND ${target})
endforeach()
add_dependencies(RuneAudioF32ScalarSmoke RuneAudioF32Smoke)
target_compile_definitions(RuneAudioF32ScalarSmoke PRIVATE SKELLY_RUNE_SCALAR=1)

set(magic "${CMAKE_CURRENT_BINARY_DIR}/SkellMagic.hpp")
add_custom_command(OUTPUT "${magic}"
  COMMAND "${CMAKE_COMMAND}" -E rm -f "${magic}"
  COMMAND "${Python3_EXECUTABLE}" -B -m skelllang.rune "${root}/examples/SkellMagic.skell" "${magic}" --target magic-f32
  WORKING_DIRECTORY "${root}"
  DEPENDS "${root}/skelllang/rune.py" "${root}/skelllang/rune_ir.py" "${root}/skelllang/rune_parser.py"
    "${root}/skelllang/kult.py" "${root}/skelllang/rune_magic.py" "${root}/skelllang/typed_ir.py" "${root}/examples/SkellMagic.skell" VERBATIM)
foreach(target SkellMagicSmoke SkellMagicScalarSmoke)
  add_executable(${target} magic_smoke.cpp "${magic}")
  target_compile_features(${target} PRIVATE cxx_std_17)
  target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /WX /fp:strict)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-exceptions -fno-fast-math -ffp-contract=off)
  endif()
  add_test(NAME ${target} COMMAND ${target})
endforeach()
add_dependencies(SkellMagicScalarSmoke SkellMagicSmoke)
target_compile_definitions(SkellMagicScalarSmoke PRIVATE SKELLY_RUNE_SCALAR=1)

# Compile and execute an AVX2 variant only on hosts whose CPU/OS and compiler
# support it. Baseline remains SSE2/scalar; no global compiler flag changes.
if(NOT CMAKE_CROSSCOMPILING AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(AMD64|amd64|x86_64|i.86|x86)$")
  include(CheckCXXSourceRuns)
  set(saved_required_flags "${CMAKE_REQUIRED_FLAGS}")
  if(MSVC)
    set(magic_avx2_flag /arch:AVX2)
  else()
    set(magic_avx2_flag -mavx2)
  endif()
  set(CMAKE_REQUIRED_FLAGS "${CMAKE_REQUIRED_FLAGS} ${magic_avx2_flag}")
  check_cxx_source_runs([=[
#if !defined(__AVX2__)
#error AVX2 macro not available
#endif
#if defined(_MSC_VER)
#include <intrin.h>
#endif
int main(){
#if defined(_MSC_VER)
    int info[4]={}; __cpuid(info,0);
    if(info[0]<7)return 1;
    __cpuid(info,1);
    if((info[2] & ((1<<27)|(1<<28)))!=((1<<27)|(1<<28)))return 1;
    if((_xgetbv(0)&6)!=6)return 1;
    __cpuidex(info,7,0);
    return (info[1]&(1<<5))?0:1;
#elif defined(__GNUC__) || defined(__clang__)
    return __builtin_cpu_supports("avx2")?0:1;
#else
    return 1;
#endif
}
]=] SKELLY_HOST_AVX2)
  set(CMAKE_REQUIRED_FLAGS "${saved_required_flags}")
  if(SKELLY_HOST_AVX2)
    add_executable(SkellMagicAVX2Smoke magic_smoke.cpp "${magic}")
    add_dependencies(SkellMagicAVX2Smoke SkellMagicSmoke)
    target_compile_features(SkellMagicAVX2Smoke PRIVATE cxx_std_17)
    target_include_directories(SkellMagicAVX2Smoke PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_compile_definitions(SkellMagicAVX2Smoke PRIVATE SKELLY_EXPECT_AVX2=1)
    if(MSVC)
      target_compile_options(SkellMagicAVX2Smoke PRIVATE /W4 /WX /fp:strict ${magic_avx2_flag})
    else()
      target_compile_options(SkellMagicAVX2Smoke PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-exceptions -fno-fast-math -ffp-contract=off ${magic_avx2_flag})
    endif()
    add_test(NAME SkellMagicAVX2Smoke COMMAND SkellMagicAVX2Smoke)
  endif()
endif()

include("${root}/cmake/SkellMagicDispatch.cmake")
skell_magic_library(SkellMagicAuto "${root}" "${root}/examples/SkellMagic.skell")
add_executable(SkellMagicDispatchSmoke magic_dispatch_smoke.cpp)
target_link_libraries(SkellMagicDispatchSmoke PRIVATE SkellMagicAuto)
add_test(NAME SkellMagicDispatchSmoke COMMAND SkellMagicDispatchSmoke)

add_test(NAME CodexAppDriver COMMAND "${Python3_EXECUTABLE}" "${root}/tests/native/check_app.py" "${root}" "${CMAKE_COMMAND}")
set_tests_properties(CodexAppDriver PROPERTIES TIMEOUT 420)

# Optional local cross-language diagnostic; no downloads. All four kernels
# execute the same 4096-sample dataset, 128 repetitions, three timed trials.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING)
  find_program(SKELLY_RUSTC rustc)
  find_program(SKELLY_NODE node)
  if(SKELLY_RUSTC AND SKELLY_NODE)
    add_executable(SkellMagicCrossLanguageKernel magic_crosslang.cpp)
    target_link_libraries(SkellMagicCrossLanguageKernel PRIVATE SkellMagicAuto)
    target_compile_options(SkellMagicCrossLanguageKernel PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-fast-math -ffp-contract=off)
    add_test(NAME SkellMagicCrossLanguage COMMAND "${Python3_EXECUTABLE}"
      "${root}/tests/native/check_magic_crosslang.py" $<TARGET_FILE:SkellMagicCrossLanguageKernel>
      "${root}" "${SKELLY_RUSTC}" "${SKELLY_NODE}")
    set_tests_properties(SkellMagicCrossLanguage PROPERTIES TIMEOUT 360)
  else()
    message(STATUS "Cross-language diagnostic omitted: installed rustc and node required")
  endif()
endif()

set(scheduled "${CMAKE_CURRENT_BINARY_DIR}/MagicScheduled.hpp")
set(reference "${CMAKE_CURRENT_BINARY_DIR}/MagicReference.hpp")
set(default_magic "${CMAKE_CURRENT_BINARY_DIR}/MagicDefault.hpp")
add_custom_command(OUTPUT "${scheduled}" "${reference}" "${default_magic}"
  COMMAND "${CMAKE_COMMAND}" -E rm -f "${scheduled}" "${reference}" "${default_magic}"
  COMMAND "${CMAKE_COMMAND}" -E env "PYTHONPATH=${root}" "${Python3_EXECUTABLE}" -B
    "${root}/tests/native/generate_magic_schedule.py" "${root}/examples/MagicSchedule.skell" "${scheduled}" "${reference}" "${default_magic}"
  WORKING_DIRECTORY "${root}"
  DEPENDS "${root}/tests/native/generate_magic_schedule.py" "${root}/examples/MagicSchedule.skell"
    "${root}/skelllang/rune_magic.py" "${root}/skelllang/rune_ir.py" "${root}/skelllang/rune_parser.py" VERBATIM)
foreach(target SkellMagicScheduleSmoke SkellMagicScheduleScalarSmoke)
  add_executable(${target} magic_schedule_smoke.cpp "${scheduled}" "${reference}" "${default_magic}")
  target_compile_features(${target} PRIVATE cxx_std_17)
  target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /WX /fp:strict)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-exceptions -fno-fast-math -ffp-contract=off)
  endif()
  add_test(NAME ${target} COMMAND ${target})
endforeach()
add_dependencies(SkellMagicScheduleScalarSmoke SkellMagicScheduleSmoke)
target_compile_definitions(SkellMagicScheduleScalarSmoke PRIVATE SKELLY_RUNE_SCALAR=1)
if(SKELLY_HOST_AVX2)
  add_executable(SkellMagicScheduleAVX2Smoke magic_schedule_smoke.cpp "${scheduled}" "${reference}" "${default_magic}")
  add_dependencies(SkellMagicScheduleAVX2Smoke SkellMagicScheduleSmoke)
  target_compile_features(SkellMagicScheduleAVX2Smoke PRIVATE cxx_std_17)
  target_include_directories(SkellMagicScheduleAVX2Smoke PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
  if(MSVC)
    target_compile_options(SkellMagicScheduleAVX2Smoke PRIVATE /W4 /WX /fp:strict ${magic_avx2_flag})
  else()
    target_compile_options(SkellMagicScheduleAVX2Smoke PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-exceptions -fno-fast-math -ffp-contract=off ${magic_avx2_flag})
  endif()
  add_test(NAME SkellMagicScheduleAVX2Smoke COMMAND SkellMagicScheduleAVX2Smoke)
endif()

# The baseline scheduling test must really be baseline, even on a native-tuned runner.
if(NOT MSVC AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(AMD64|amd64|x86_64|i.86|x86)$")
  target_compile_options(SkellMagicScheduleSmoke PRIVATE -mno-avx -mno-avx2)
endif()

# Prepared small-block path: same generated sources as scheduling comparison.
foreach(target SkellMagicPreparedSmoke SkellMagicPreparedScalarSmoke)
  add_executable(${target} magic_prepared_smoke.cpp "${default_magic}" "${reference}")
  add_dependencies(${target} SkellMagicScheduleSmoke)
  target_compile_features(${target} PRIVATE cxx_std_17)
  target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /WX /fp:strict)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-exceptions -fno-fast-math -ffp-contract=off)
  endif()
  add_test(NAME ${target} COMMAND ${target})
endforeach()
target_compile_definitions(SkellMagicPreparedScalarSmoke PRIVATE SKELLY_RUNE_SCALAR=1)
if(NOT MSVC AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(AMD64|amd64|x86_64|i.86|x86)$")
  target_compile_options(SkellMagicPreparedSmoke PRIVATE -mno-avx -mno-avx2)
endif()
if(SKELLY_HOST_AVX2)
  add_executable(SkellMagicPreparedAVX2Smoke magic_prepared_smoke.cpp "${default_magic}" "${reference}")
  add_dependencies(SkellMagicPreparedAVX2Smoke SkellMagicScheduleSmoke)
  target_compile_features(SkellMagicPreparedAVX2Smoke PRIVATE cxx_std_17)
  target_include_directories(SkellMagicPreparedAVX2Smoke PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
  if(MSVC)
    target_compile_options(SkellMagicPreparedAVX2Smoke PRIVATE /W4 /WX /fp:strict ${magic_avx2_flag})
  else()
    target_compile_options(SkellMagicPreparedAVX2Smoke PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-exceptions -fno-fast-math -ffp-contract=off ${magic_avx2_flag})
  endif()
  add_test(NAME SkellMagicPreparedAVX2Smoke COMMAND SkellMagicPreparedAVX2Smoke)
endif()

add_executable(SkellMagicPreparedDispatchSmoke magic_prepared_dispatch_smoke.cpp)
target_link_libraries(SkellMagicPreparedDispatchSmoke PRIVATE SkellMagicAuto)
add_test(NAME SkellMagicPreparedDispatchSmoke COMMAND SkellMagicPreparedDispatchSmoke)

set(ordered32 "${CMAKE_CURRENT_BINARY_DIR}/OrderedF32.hpp")
set(ordered64 "${CMAKE_CURRENT_BINARY_DIR}/OrderedF64.hpp")
foreach(precision f32 f64)
  if(precision STREQUAL "f32")
    set(output "${ordered32}")
  else()
    set(output "${ordered64}")
  endif()
  add_custom_command(OUTPUT "${output}"
    COMMAND "${CMAKE_COMMAND}" -E rm -f "${output}"
    COMMAND "${Python3_EXECUTABLE}" -B -m skelllang.rune "${root}/examples/OrderedKernel.skell" "${output}" --target kernel-${precision}
    WORKING_DIRECTORY "${root}"
    DEPENDS "${root}/examples/OrderedKernel.skell" "${root}/skelllang/rune.py" "${root}/skelllang/rune_kernel.py" "${root}/skelllang/rune_ir.py" VERBATIM)
endforeach()
add_executable(SkellOrderedKernelSmoke ordered_kernel_smoke.cpp "${ordered32}" "${ordered64}")
target_include_directories(SkellOrderedKernelSmoke PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_features(SkellOrderedKernelSmoke PRIVATE cxx_std_17)
if(MSVC)
  target_compile_options(SkellOrderedKernelSmoke PRIVATE /W4 /WX /fp:strict)
else()
  target_compile_options(SkellOrderedKernelSmoke PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-fast-math -ffp-contract=off)
endif()
add_test(NAME SkellOrderedKernelSmoke COMMAND SkellOrderedKernelSmoke)

set(ordered4 "${CMAKE_CURRENT_BINARY_DIR}/OrderedF32x4.hpp")
add_custom_command(OUTPUT "${ordered4}"
  COMMAND "${CMAKE_COMMAND}" -E rm -f "${ordered4}"
  COMMAND "${Python3_EXECUTABLE}" -B -m skelllang.rune "${root}/examples/OrderedKernel.skell" "${ordered4}" --target kernel-f32x4
  WORKING_DIRECTORY "${root}"
  DEPENDS "${root}/examples/OrderedKernel.skell" "${root}/skelllang/rune.py" "${root}/skelllang/rune_kernel.py" "${root}/skelllang/rune_ir.py" VERBATIM)
foreach(target SkellOrderedFourSmoke SkellOrderedFourScalarSmoke)
  add_executable(${target} ordered_four_smoke.cpp "${ordered4}" "${ordered32}")
  add_dependencies(${target} SkellOrderedKernelSmoke)
  target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
  target_compile_features(${target} PRIVATE cxx_std_17)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /WX /fp:strict)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-fast-math -ffp-contract=off)
  endif()
  add_test(NAME ${target} COMMAND ${target})
endforeach()
add_dependencies(SkellOrderedFourScalarSmoke SkellOrderedFourSmoke)
target_compile_definitions(SkellOrderedFourScalarSmoke PRIVATE SKELLY_KERNEL_SCALAR=1)

set(orderedarray "${CMAKE_CURRENT_BINARY_DIR}/OrderedF32Array.hpp")
add_custom_command(OUTPUT "${orderedarray}"
  COMMAND "${CMAKE_COMMAND}" -E rm -f "${orderedarray}"
  COMMAND "${Python3_EXECUTABLE}" -B -m skelllang.rune "${root}/examples/OrderedKernel.skell" "${orderedarray}" --target kernel-f32-array
  WORKING_DIRECTORY "${root}"
  DEPENDS "${root}/examples/OrderedKernel.skell" "${root}/skelllang/rune.py" "${root}/skelllang/rune_kernel.py" "${root}/skelllang/rune_ir.py" VERBATIM)
add_executable(SkellOrderedArraySmoke ordered_array_smoke.cpp "${orderedarray}" "${ordered32}")
add_dependencies(SkellOrderedArraySmoke SkellOrderedKernelSmoke)
target_include_directories(SkellOrderedArraySmoke PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_features(SkellOrderedArraySmoke PRIVATE cxx_std_17)
if(MSVC)
  target_compile_options(SkellOrderedArraySmoke PRIVATE /W4 /WX /fp:strict)
else()
  target_compile_options(SkellOrderedArraySmoke PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-fast-math -ffp-contract=off)
endif()
add_test(NAME SkellOrderedArraySmoke COMMAND SkellOrderedArraySmoke)

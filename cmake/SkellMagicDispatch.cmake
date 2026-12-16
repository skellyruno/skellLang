# Build generated Magic as an ordinary static library, selecting ISA off callback.
# source_root is the exact SkellLang checkout; caller provides a Python interpreter.
function(skell_magic_library target source_root source_file)
  set(dir "${CMAKE_CURRENT_BINARY_DIR}/${target}_generated")
  set(parts kernel.hpp dispatch.hpp scalar.cpp baseline.cpp avx2.cpp dispatch.cpp)
  set(outputs "")
  foreach(part IN LISTS parts)
    list(APPEND outputs "${dir}/${part}")
  endforeach()
  add_custom_command(OUTPUT ${outputs}
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${dir}"
    COMMAND "${CMAKE_COMMAND}" -E rm -f ${outputs}
    COMMAND "${Python3_EXECUTABLE}" -B -m skelllang.magic_bundle "${source_file}" "${dir}" --existing-directory
    WORKING_DIRECTORY "${source_root}"
    DEPENDS "${source_file}" "${source_root}/skelllang/magic_bundle.py"
      "${source_root}/skelllang/rune_magic.py" "${source_root}/skelllang/rune_ir.py"
      "${source_root}/skelllang/rune_parser.py" "${source_root}/skelllang/kult.py"
      "${source_root}/skelllang/typed_ir.py" VERBATIM)
  add_library(${target} STATIC "${dir}/dispatch.cpp" "${dir}/scalar.cpp" "${dir}/baseline.cpp" "${dir}/kernel.hpp" "${dir}/dispatch.hpp")
  target_include_directories(${target} PUBLIC "${dir}")
  target_compile_features(${target} PUBLIC cxx_std_17)
  set_target_properties(${target} PROPERTIES INTERPROCEDURAL_OPTIMIZATION FALSE)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /WX /fp:strict /GL-)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-fast-math -ffp-contract=off -fno-lto)
  endif()
  if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(AMD64|amd64|x86_64|i.86|x86)$")
    include(CheckCXXCompilerFlag)
    if(MSVC)
      set(flag /arch:AVX2)
    else()
      set(flag -mavx2)
      target_compile_options(${target} PRIVATE -mno-avx -mno-avx2)
    endif()
    check_cxx_compiler_flag("${flag}" SKELLY_COMPILER_AVX2)
    if(SKELLY_COMPILER_AVX2)
      # Per-source options are appended after baseline options. No cross-ISA LTO.
      target_sources(${target} PRIVATE "${dir}/avx2.cpp")
      set_source_files_properties("${dir}/avx2.cpp" PROPERTIES COMPILE_OPTIONS "${flag}")
      target_compile_definitions(${target} PRIVATE SKELLY_MAGIC_HAS_AVX2=1)
    endif()
  endif()
endfunction()

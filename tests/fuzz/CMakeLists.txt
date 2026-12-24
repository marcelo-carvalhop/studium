# Fuzzing with libFuzzer, AddressSanitizer and UndefinedBehaviorSanitizer (clang): bash tools/fuzz.sh
foreach(name json tar manifesto org bibtex csv datas texto teclas resultados agenda limpeza)
  add_executable(fuzz_${name} fuzz_${name}.cpp)
  target_link_libraries(fuzz_${name} PRIVATE studium_core)
  target_link_options(fuzz_${name} PRIVATE -fsanitize=fuzzer)
endforeach()

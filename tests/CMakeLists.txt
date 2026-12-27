foreach(name base core panels design bibliotheca notae scriptorium compositio investigatio memoria praesentatio diarium copia integridade compatibilidade tutela ordinatio scientia eruditio editio dicionario exemplaria)
  add_executable(test_${name} test_${name}.cpp)
  target_link_libraries(test_${name} PRIVATE studium_core)
  target_compile_definitions(test_${name} PRIVATE STUDIUM_SOURCE="${CMAKE_SOURCE_DIR}" STUDIUM_BINARY="$<TARGET_FILE:studium>")
  add_test(NAME ${name} COMMAND test_${name})
endforeach()
add_dependencies(test_panels studium)
add_dependencies(test_design studium)
add_dependencies(test_ordinatio studium)
add_dependencies(test_scientia studium)
add_dependencies(test_eruditio studium)

add_dependencies(test_investigatio studium)
add_dependencies(test_praesentatio studium)

find_program(STUDIUM_PYTHON3 python3)
if(NOT STUDIUM_PYTHON3)
  message(FATAL_ERROR "Python 3 is required to test resource embedding")
endif()
add_test(NAME embedding COMMAND ${STUDIUM_PYTHON3} ${CMAKE_CURRENT_SOURCE_DIR}/test_embedding.py
         ${CMAKE_SOURCE_DIR} ${CMAKE_CXX_COMPILER})

# Field checks use only synthetic data. The removable-media test is opt-in.
add_executable(studium_campo campo.cpp)
target_link_libraries(studium_campo PRIVATE studium_core)
add_test(NAME campo_recuperacao COMMAND studium_campo recuperacao)
add_test(NAME campo_roteiro COMMAND ${STUDIUM_PYTHON3} ${CMAKE_CURRENT_SOURCE_DIR}/test_homologacao.py
         ${CMAKE_SOURCE_DIR}/tools/homologacao.py $<TARGET_FILE:studium>)
set_tests_properties(campo_recuperacao campo_roteiro PROPERTIES TIMEOUT 120)

# Test the Elisp integration itself whenever Emacs is installed (also in CI).
find_program(STUDIUM_EMACS emacs)
if(STUDIUM_EMACS)
  add_test(NAME emacs_integracao COMMAND ${STUDIUM_EMACS} -Q --batch
           -L ${CMAKE_SOURCE_DIR}/editors/emacs
           -l ${CMAKE_CURRENT_SOURCE_DIR}/test_emacs.el
           -f ert-run-tests-batch-and-exit)
  set_tests_properties(emacs_integracao PROPERTIES TIMEOUT 30)
endif()

# Exercise both native editors with the real executable, on temporary research.
foreach(editor vim nvim)
  find_program(STUDIUM_DICTIONARY_${editor} ${editor})
  if(STUDIUM_DICTIONARY_${editor})
    add_test(NAME dicionario_${editor} COMMAND ${STUDIUM_PYTHON3}
             ${CMAKE_CURRENT_SOURCE_DIR}/test_dicionario_editores.py
             ${STUDIUM_DICTIONARY_${editor}} $<TARGET_FILE:studium> ${CMAKE_SOURCE_DIR})
    set_tests_properties(dicionario_${editor} PROPERTIES TIMEOUT 60)
  endif()
endforeach()

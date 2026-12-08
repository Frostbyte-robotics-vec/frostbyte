# F-17: lokale Roboterwahl (robot.local.mk) im Makefile, geprüft mit "make -n" (Probelauf, baut nichts).
# Aufruf: cmake -DMAKE=<make> -DREPO=<Wurzel> -DOUT=<Arbeitsordner> -P makefile_local.cmake
file(REMOVE_RECURSE ${OUT})
file(MAKE_DIRECTORY ${OUT})
file(WRITE ${OUT}/runner.local.mk "ROBOT ?= runner\n")

function(dry_run local_mk code_var text_var)
  # -o: bin/<roboter> hat in common.mk keine Regel und entsteht erst beim echten Bau; ohne -o scheiterte der Probelauf
  # auf frischem Stand (CI).
  execute_process(COMMAND ${CMAKE_COMMAND} -E env --unset=ROBOT --unset=MAKEFLAGS --unset=MAKELEVEL
                          ${MAKE} -n -C ${REPO} -o bin/stacker -o bin/runner FB_LOCAL_MK=${local_mk} ${ARGN}
                  RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
  set(${code_var} "${code}" PARENT_SCOPE)
  set(${text_var} "${out}${err}" PARENT_SCOPE)
endfunction()

function(expect text needle wanted what)
  string(FIND "${text}" "${needle}" pos)
  if((wanted AND pos EQUAL -1) OR (NOT wanted AND NOT pos EQUAL -1))
    message(FATAL_ERROR "${what}\n--- Ausgabe ---\n${text}")
  endif()
endfunction()

set(copy_runner "cp ./bin/runner/monolith.bin ./bin/monolith.bin")
set(copy_stacker "cp ./bin/stacker/monolith.bin ./bin/monolith.bin")

dry_run(${OUT}/fehlt.mk code text)
if(code EQUAL 0)
  message(FATAL_ERROR "ohne Datei und ohne ROBOT muss make abbrechen:\n${text}")
endif()
expect("${text}" "ROBOT muss stacker oder runner sein" TRUE "Meldung ohne ROBOT fehlt")

dry_run(${OUT}/fehlt.mk code text ROBOT=stacker)
if(NOT code EQUAL 0)
  message(FATAL_ERROR "ROBOT=stacker ohne Datei: ${text}")
endif()
expect("${text}" "bin/monolith.bin" FALSE "ohne Datei darf bin/monolith.bin nicht entstehen")

dry_run(${OUT}/runner.local.mk code text)
if(NOT code EQUAL 0)
  message(FATAL_ERROR "mit Datei muss make ohne ROBOT laufen: ${text}")
endif()
expect("${text}" "${copy_runner}" TRUE "mit Datei fehlt die Kopie des gewählten Roboters")

dry_run(${OUT}/runner.local.mk code text ROBOT=stacker)
expect("${text}" "${copy_stacker}" TRUE "ROBOT auf der Kommandozeile muss die Datei übersteuern")
expect("${text}" "${copy_runner}" FALSE "falscher Roboter kopiert")

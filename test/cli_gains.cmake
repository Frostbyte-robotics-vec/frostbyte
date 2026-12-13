# SIM-52: frostbyte_sim --gains. Leere Überschreibung = byte-gleich zu ohne --gains; geänderte Werte = andere Logs;
# Tippfehler in der Datei = Fehler (Exit != 0).
# Aufruf: cmake -DSIM=<frostbyte_sim> -DFIXTURES=<test/fixtures> -DOUT=<Arbeitsordner> -P cli_gains.cmake
set(ARGS --robot-a "${FIXTURES}/route_meet_robot_a.route" --robot-b "${FIXTURES}/route_meet_robot_b.route"
         --params "${FIXTURES}/sim_params_min.json" --field "${FIXTURES}/field_route.json" --noise realistic
         --runs 2 --seed 3)

function(run name)
    file(REMOVE_RECURSE "${OUT}/${name}")
    execute_process(COMMAND "${SIM}" ${ARGS} --out "${OUT}/${name}" ${ARGN}
                    RESULT_VARIABLE rc OUTPUT_QUIET ERROR_VARIABLE err)
    set(rc_${name} ${rc} PARENT_SCOPE)
endfunction()

function(same a b expect)
    file(GLOB files RELATIVE "${OUT}/${a}" "${OUT}/${a}/*.csv")
    list(LENGTH files n)
    if(NOT n EQUAL 4)
        message(FATAL_ERROR "${a}: erwartet 4 CSV-Dateien, gefunden: ${n}")
    endif()
    set(all_same TRUE)
    foreach(f ${files})
        execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUT}/${a}/${f}" "${OUT}/${b}/${f}"
                        RESULT_VARIABLE diff)
        if(NOT diff EQUAL 0)
            set(all_same FALSE)
        endif()
    endforeach()
    if(NOT all_same STREQUAL expect)
        message(FATAL_ERROR "${a} gegen ${b}: byte-gleich=${all_same}, erwartet ${expect}")
    endif()
endfunction()

run(plain)
run(empty --gains "${FIXTURES}/gains_empty.json")
run(turn --gains "${FIXTURES}/gains_turn.json")
foreach(n plain empty turn)
    if(NOT rc_${n} EQUAL 0)
        message(FATAL_ERROR "${n}: frostbyte_sim fehlgeschlagen (${rc_${n}})")
    endif()
endforeach()
same(plain empty TRUE)
same(plain turn FALSE)

# D-16: Bremsmodus off = wie bisher, hold = andere Logs (sim_params_brake.json hat die Bremswerte).
# Eine Drehung auf leerem Feld: nach done rollt der Roboter ohne Bremse nach (nach einer Fahrt steht er oft schon).
set(ARGS --robot-a "${FIXTURES}/turn_short.route" --robot-b "${FIXTURES}/empty.route"
         --params "${FIXTURES}/sim_params_brake.json" --field "${FIXTURES}/field_drive.json" --noise realistic
         --runs 2 --seed 3)
run(bplain)
run(boff --gains "${FIXTURES}/gains_brake_off.json")
run(bhold --gains "${FIXTURES}/gains_brake_hold.json")
foreach(n bplain boff bhold)
    if(NOT rc_${n} EQUAL 0)
        message(FATAL_ERROR "${n}: frostbyte_sim fehlgeschlagen (${rc_${n}})")
    endif()
endforeach()
same(bplain boff TRUE)
same(bplain bhold FALSE)

file(WRITE "${OUT}/typo.json" "{\"robot_a\": {\"angular\": {\"kP\": 1}}}")
run(typo --gains "${OUT}/typo.json")
if(rc_typo EQUAL 0)
    message(FATAL_ERROR "typo: Tippfehler in --gains wurde nicht gemeldet")
endif()

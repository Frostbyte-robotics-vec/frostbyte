# SIM-50: Fehlerquellen. Block fehlt = Block mit aktiv=false (byte-gleich); aktiv=true = andere Logs.
# Aufruf: cmake -DSIM=<frostbyte_sim> -DFIXTURES=<test/fixtures> -DOUT=<Arbeitsordner> -P cli_faults.cmake
set(ARGS --robot-a "${FIXTURES}/route_meet_robot_a.route" --robot-b "${FIXTURES}/route_meet_robot_b.route"
         --field "${FIXTURES}/field_route.json" --noise realistic --runs 2 --seed 3)

function(run name params)
    file(REMOVE_RECURSE "${OUT}/${name}")
    execute_process(COMMAND "${SIM}" ${ARGS} --params "${FIXTURES}/${params}" --out "${OUT}/${name}"
                    RESULT_VARIABLE rc OUTPUT_QUIET ERROR_VARIABLE err)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "${name}: frostbyte_sim fehlgeschlagen (${rc}): ${err}")
    endif()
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

run(plain sim_params_min.json)
run(off sim_params_faults_off.json)
run(on sim_params_faults_on.json)
same(plain off TRUE)
same(plain on FALSE)

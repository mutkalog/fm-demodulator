function(fm_add_test name)
    add_executable(test_${name} test_${name}.c)
    target_link_libraries(test_${name} PRIVATE ${ARGN})
    target_compile_options(test_${name} PRIVATE -Wall -Wextra -Werror)
    add_test(NAME ${name} COMMAND test_${name})
    set_tests_properties(${name} PROPERTIES TIMEOUT 30)
endfunction()

fm_add_test(spsc_queue fm_utils)
fm_add_test(source fm_core fm_devices)
fm_add_test(hackrf_read fm_devices)
fm_add_test(sink fm_core fm_devices)
fm_add_test(alsa_recovery fm_devices)
fm_add_test(dsp fm_core)
fm_add_test(pipeline fm_core)

target_link_options(test_alsa_recovery PRIVATE
    -Wl,--wrap=snd_pcm_writei
    -Wl,--wrap=snd_pcm_wait
    -Wl,--wrap=snd_pcm_prepare
    -Wl,--wrap=snd_pcm_resume
    -Wl,--wrap=snd_pcm_drain
)
target_link_options(test_pipeline PRIVATE -Wl,--wrap=pthread_create)

find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME cli
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_cli.py
                $<TARGET_FILE:demodulator>
    )
    set_tests_properties(cli PROPERTIES TIMEOUT 60)
    add_test(NAME tui
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_tui.py
                $<TARGET_FILE:demodulator>
    )
    set_tests_properties(tui PROPERTIES TIMEOUT 30)
endif()

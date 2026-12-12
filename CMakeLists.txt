cmake_minimum_required(VERSION 3.16)

project(demodulator)

find_package(Threads REQUIRED)
find_library(SOAPYSDR_LIB SoapySDR REQUIRED)
find_library(ALSA_LIB asound REQUIRED)
find_library(LIQUIDSDR_LIB liquid REQUIRED)

set(CMAKE_C_FLAGS_RELEASE "-O3 -march=native -ffast-math")

if(NOT SOAPYSDR_LIB)
    message(FATAL_ERROR "SoapySDR library not found")
endif()

if(NOT ALSA_LIB)
    message(FATAL_ERROR "alsa library not found")
endif()

if(NOT LIQUIDSDR_LIB)
    message(FATAL_ERROR "liquid library not found")
endif()

message(${LIQUIDSDR_LIB} here)

add_executable(demodulator 
    src/main.c
    src/iq_file_dev.c
    src/hackrf_one_dev.c
    src/spsc_q.c
    src/fm_thread.c
    src/fm_receiver.c
    src/fm_sink.c
    src/wav_file_sink.c
    src/alsa_sink.c
    src/fm_dsp.c
    src/fm_dsp_thread.c
    src/fm_pipeline.c
)
target_include_directories(${PROJECT_NAME} PRIVATE include)
target_compile_features(demodulator PRIVATE c_std_11)
target_compile_options(demodulator PRIVATE -Wall -Wextra -Werror)

target_link_libraries(demodulator PRIVATE 
    ${SOAPYSDR_LIB} 
    ${LIQUIDSDR_LIB} 
    m
    ${ALSA_LIB} 
    Threads::Threads
)

include(CTest)
if(BUILD_TESTING)
    add_executable(test_spsc_queue tests/test_spsc_queue.c src/spsc_q.c)
    target_include_directories(test_spsc_queue PRIVATE include)
    target_link_libraries(test_spsc_queue PRIVATE Threads::Threads)
    target_compile_features(test_spsc_queue PRIVATE c_std_11)
    target_compile_options(test_spsc_queue PRIVATE -Wall -Wextra -Werror)
    add_test(NAME spsc_queue COMMAND test_spsc_queue)
    set_tests_properties(spsc_queue PROPERTIES TIMEOUT 30)

    add_executable(test_source
        tests/test_source.c
        src/fm_receiver.c
        src/fm_thread.c
        src/iq_file_dev.c
        src/spsc_q.c
    )
    target_include_directories(test_source PRIVATE include)
    target_link_libraries(test_source PRIVATE Threads::Threads)
    target_compile_features(test_source PRIVATE c_std_11)
    target_compile_options(test_source PRIVATE -Wall -Wextra -Werror)
    add_test(NAME source COMMAND test_source)
    set_tests_properties(source PROPERTIES TIMEOUT 30)

    add_executable(test_hackrf_read tests/test_hackrf_read.c src/hackrf_one_dev.c)
    target_include_directories(test_hackrf_read PRIVATE include)
    target_link_libraries(test_hackrf_read PRIVATE ${SOAPYSDR_LIB})
    target_compile_features(test_hackrf_read PRIVATE c_std_11)
    target_compile_options(test_hackrf_read PRIVATE -Wall -Wextra -Werror)
    add_test(NAME hackrf_read COMMAND test_hackrf_read)
    set_tests_properties(hackrf_read PROPERTIES TIMEOUT 30)

    add_executable(test_sink
        tests/test_sink.c
        src/fm_sink.c
        src/wav_file_sink.c
        src/alsa_sink.c
        src/fm_thread.c
        src/spsc_q.c
    )
    target_include_directories(test_sink PRIVATE include)
    target_link_libraries(test_sink PRIVATE Threads::Threads ${ALSA_LIB})
    target_compile_features(test_sink PRIVATE c_std_11)
    target_compile_options(test_sink PRIVATE -Wall -Wextra -Werror)
    add_test(NAME sink COMMAND test_sink)
    set_tests_properties(sink PROPERTIES TIMEOUT 30)

    add_executable(test_alsa_recovery tests/test_alsa_recovery.c src/alsa_sink.c)
    target_include_directories(test_alsa_recovery PRIVATE include)
    target_link_libraries(test_alsa_recovery PRIVATE ${ALSA_LIB})
    target_compile_features(test_alsa_recovery PRIVATE c_std_11)
    target_compile_options(test_alsa_recovery PRIVATE -Wall -Wextra -Werror)
    target_link_options(test_alsa_recovery PRIVATE
        -Wl,--wrap=snd_pcm_writei
        -Wl,--wrap=snd_pcm_wait
        -Wl,--wrap=snd_pcm_prepare
        -Wl,--wrap=snd_pcm_resume
        -Wl,--wrap=snd_pcm_drain
    )
    add_test(NAME alsa_recovery COMMAND test_alsa_recovery)
    set_tests_properties(alsa_recovery PROPERTIES TIMEOUT 30)

    add_executable(test_dsp tests/test_dsp.c src/fm_dsp.c)
    target_include_directories(test_dsp PRIVATE include)
    target_link_libraries(test_dsp PRIVATE ${LIQUIDSDR_LIB} m)
    target_compile_features(test_dsp PRIVATE c_std_11)
    target_compile_options(test_dsp PRIVATE -Wall -Wextra -Werror)
    add_test(NAME dsp COMMAND test_dsp)
    set_tests_properties(dsp PROPERTIES TIMEOUT 30)

    add_executable(test_pipeline
        tests/test_pipeline.c
        src/fm_pipeline.c
        src/fm_dsp.c
        src/fm_dsp_thread.c
        src/fm_receiver.c
        src/fm_sink.c
        src/fm_thread.c
        src/spsc_q.c
    )
    target_include_directories(test_pipeline PRIVATE include)
    target_link_libraries(test_pipeline PRIVATE Threads::Threads ${LIQUIDSDR_LIB} m)
    target_compile_features(test_pipeline PRIVATE c_std_11)
    target_compile_options(test_pipeline PRIVATE -Wall -Wextra -Werror)
    target_link_options(test_pipeline PRIVATE -Wl,--wrap=pthread_create)
    add_test(NAME pipeline COMMAND test_pipeline)
    set_tests_properties(pipeline PROPERTIES TIMEOUT 30)

    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME cli
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cli.py
                    $<TARGET_FILE:demodulator>
        )
        set_tests_properties(cli PROPERTIES TIMEOUT 60)
    endif()
endif()

include(GNUInstallDirs)
install(TARGETS demodulator
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

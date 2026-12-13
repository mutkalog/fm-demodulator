cmake_minimum_required(VERSION 3.16)

project(demodulator)

find_package(Threads REQUIRED)
find_library(SOAPYSDR_LIB SoapySDR REQUIRED)
find_library(ALSA_LIB asound REQUIRED)
find_library(LIQUIDSDR_LIB liquid REQUIRED)
find_library(NCURSESW_LIB ncursesw REQUIRED)
find_program(GENGETOPT_EXECUTABLE NAMES gengetopt REQUIRED)

include(CTest)

set(FM_ARCH "" CACHE STRING "Target CPU architecture (-march); empty uses compiler defaults")
if(FM_ARCH)
    add_compile_options("-march=${FM_ARCH}")
endif()

set(CMAKE_C_FLAGS_RELEASE "-O3")
if(BUILD_TESTING)
    add_compile_options(-UNDEBUG -fno-fast-math)
else()
    string(APPEND CMAKE_C_FLAGS_RELEASE " -DNDEBUG -ffast-math")
endif()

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

add_library(fm_utils STATIC
    src/fm_utils/fm_spsc_q.c
    src/fm_utils/fm_thread.c
)
target_include_directories(fm_utils PUBLIC include/fm_utils)
target_link_libraries(fm_utils PUBLIC Threads::Threads)

add_library(fm_devices STATIC
    src/fm_devices/fm_iq_file_dev.c
    src/fm_devices/fm_hackrf_one_dev.c
    src/fm_devices/fm_wav_file_sink.c
    src/fm_devices/fm_alsa_sink.c
)
target_include_directories(fm_devices PUBLIC include/fm_devices)
target_link_libraries(fm_devices PRIVATE ${SOAPYSDR_LIB} ${ALSA_LIB})

add_library(fm_core STATIC
    src/fm_core/fm_receiver.c
    src/fm_core/fm_sink.c
    src/fm_core/fm_dsp.c
    src/fm_core/fm_dsp_thread.c
    src/fm_core/fm_pipeline.c
)
target_include_directories(fm_core PUBLIC include/fm_core include/fm_devices)
target_link_libraries(fm_core PUBLIC fm_utils PRIVATE ${LIQUIDSDR_LIB} m)

set(FM_CLI_SPEC "${CMAKE_CURRENT_SOURCE_DIR}/src/cli/fm_cli.ggo")
set(FM_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
add_custom_command(
    OUTPUT
        "${FM_GENERATED_DIR}/fm_cmdline.c"
        "${FM_GENERATED_DIR}/fm_cmdline.h"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${FM_GENERATED_DIR}"
    COMMAND "${GENGETOPT_EXECUTABLE}"
        "--input=${FM_CLI_SPEC}"
        "--output-dir=${FM_GENERATED_DIR}"
        --file-name=fm_cmdline
        --func-name=fm_cmdline_parser
        --arg-struct-name=fm_cmdline_args
        --unnamed-opts
        --no-handle-help
        --no-handle-error
        --no-version
    DEPENDS "${FM_CLI_SPEC}"
    VERBATIM
)

add_executable(demodulator
    src/fm_main.c
    src/cli/fm_cli.c
    src/tui/fm_tui.c
    "${FM_GENERATED_DIR}/fm_cmdline.c"
    "${FM_GENERATED_DIR}/fm_cmdline.h"
)
target_include_directories(demodulator PRIVATE include/cli include/tui "${FM_GENERATED_DIR}")
set_source_files_properties(src/cli/fm_cli.c src/tui/fm_tui.c PROPERTIES
    COMPILE_OPTIONS "-fno-finite-math-only"
)
target_link_libraries(demodulator PRIVATE fm_core fm_devices ${NCURSESW_LIB} ${LIQUIDSDR_LIB} m)

foreach(target fm_utils fm_devices fm_core demodulator)
    target_compile_features(${target} PUBLIC c_std_11)
    target_compile_options(${target} PRIVATE -Wall -Wextra -Werror)
endforeach()

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

include(GNUInstallDirs)
install(TARGETS demodulator
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

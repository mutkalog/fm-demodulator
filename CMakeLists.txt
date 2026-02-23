cmake_minimum_required(VERSION 3.16)

project(demodulator LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Multimedia Core)

find_library(SOAPYSDR_LIB SoapySDR REQUIRED)
find_package(KFR CONFIG REQUIRED)
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -march=native -ffast-math")

if(NOT SOAPYSDR_LIB)
    message(FATAL_ERROR "SoapySDR library not found")
endif()

add_executable(demodulator 
    samplerprocesser.h
    main.cpp
    receiver.h receiver.cpp
    receiverthread.h
    samplerprocesser.cpp
)


target_link_libraries(demodulator PRIVATE 
    ${SOAPYSDR_LIB} 
    kfr kfr_dsp kfr_dft kfr_io kfr_audio
    Qt6::Core
    Qt6::Multimedia
    Qt6::Core
)

include(GNUInstallDirs)
install(TARGETS demodulator
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

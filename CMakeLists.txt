cmake_minimum_required(VERSION 3.16)

project(demodulator LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_library(SOAPYSDR_LIB SoapySDR REQUIRED)
find_package(KFR CONFIG REQUIRED)

if(NOT SOAPYSDR_LIB)
    message(FATAL_ERROR "SoapySDR library not found")
endif()

add_executable(demodulator main.cpp
    receiver.h receiver.cpp)

target_link_libraries(demodulator PRIVATE 
    ${SOAPYSDR_LIB} 
    kfr kfr_dsp kfr_dft kfr_io kfr_audio
)

include(GNUInstallDirs)
install(TARGETS demodulator
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

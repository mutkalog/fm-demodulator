# CMake generated Testfile for 
# Source directory: /home/alexander/projects/fm-demodulator
# Build directory: /home/alexander/projects/fm-demodulator/build-clean
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test(core "/home/alexander/projects/fm-demodulator/build-clean/test_core")
set_tests_properties(core PROPERTIES  _BACKTRACE_TRIPLES "/home/alexander/projects/fm-demodulator/CMakeLists.txt;33;add_test;/home/alexander/projects/fm-demodulator/CMakeLists.txt;0;")
add_test(file_pipeline "/usr/bin/python3" "/home/alexander/projects/fm-demodulator/tests/test_pipeline.py" "/home/alexander/projects/fm-demodulator/build-clean/demodulator")
set_tests_properties(file_pipeline PROPERTIES  _BACKTRACE_TRIPLES "/home/alexander/projects/fm-demodulator/CMakeLists.txt;36;add_test;/home/alexander/projects/fm-demodulator/CMakeLists.txt;0;")

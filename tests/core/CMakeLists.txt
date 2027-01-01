file(GLOB_RECURSE PULSE_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

add_executable(pulse_core_tests ${PULSE_TEST_SOURCES}
    "${CMAKE_SOURCE_DIR}/src/modules/catalog/CatalogPulse.cpp"
    "${CMAKE_SOURCE_DIR}/src/modules/catalog/CatalogSession.cpp"
)
target_link_libraries(pulse_core_tests PRIVATE pulse_core)
target_include_directories(pulse_core_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

if (MSVC)
    target_compile_options(pulse_core_tests PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(pulse_core_tests PRIVATE -Wall -Wextra -Wpedantic -Wno-unused-parameter)
endif()

add_test(NAME pulse_core_tests COMMAND pulse_core_tests)

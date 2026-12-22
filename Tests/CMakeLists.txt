include(Catch)

# DSP tests of the JUCE-independent library.
add_executable(zyrepair_tests
    Support/AllocationCounter.cpp
    Unit/CoreTests.cpp
    Unit/EngineTests.cpp
    Unit/ImpulseTests.cpp
    Unit/NoiseTests.cpp
)
target_include_directories(zyrepair_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(zyrepair_tests PRIVATE zygote_repair_dsp Catch2::Catch2WithMain)
zygote_apply_compiler_options(zyrepair_tests)
set_target_properties(zyrepair_tests PROPERTIES FOLDER "ZYGOTE/Tests")
catch_discover_tests(zyrepair_tests DISCOVERY_MODE PRE_TEST)

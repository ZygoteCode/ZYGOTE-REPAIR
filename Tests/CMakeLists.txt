include(Catch)

# DSP tests of the JUCE-independent library.
add_executable(zyrepair_tests
    Support/AllocationCounter.cpp
    Unit/ClipTests.cpp
    Unit/CoreTests.cpp
    Unit/AssistantTests.cpp
    Unit/EngineTests.cpp
    Unit/HumTests.cpp
    Unit/ImpulseTests.cpp
    Unit/NeuralTests.cpp
    Unit/NoiseTests.cpp
    Unit/ReverbTests.cpp
    Unit/SoakTests.cpp
    Unit/SpectralRepairTests.cpp
    Unit/VoiceEventTests.cpp
)
target_include_directories(zyrepair_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(zyrepair_tests PRIVATE zygote_repair_dsp Catch2::Catch2WithMain)
zygote_apply_compiler_options(zyrepair_tests)
set_target_properties(zyrepair_tests PROPERTIES FOLDER "ZYGOTE/Tests")
catch_discover_tests(zyrepair_tests DISCOVERY_MODE PRE_TEST)

# Plug-in integration tests: processor, parameters, state, bus layouts, presets (JUCE side).
if (ZYGOTE_BUILD_PLUGIN)
    add_executable(zyrepair_plugin_tests Integration/PluginTests.cpp)
    target_include_directories(zyrepair_plugin_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(zyrepair_plugin_tests PRIVATE zyrepair_plugin_shared Catch2::Catch2WithMain)
    set_target_properties(zyrepair_plugin_tests PROPERTIES FOLDER "ZYGOTE/Tests")
    catch_discover_tests(zyrepair_plugin_tests DISCOVERY_MODE PRE_TEST)
endif()

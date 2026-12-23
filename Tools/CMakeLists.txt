# zyrepair_render: offline renderer driven by the validation harness (Benchmarks/).
add_executable(zyrepair_render RenderTool/Main.cpp RenderTool/WavFile.cpp)
target_include_directories(zyrepair_render PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(zyrepair_render PRIVATE zygote_repair_dsp)
zygote_apply_compiler_options(zyrepair_render)
set_target_properties(zyrepair_render PROPERTIES FOLDER "ZYGOTE")

# zyrepair_bench_host: minimal offline VST3 host. Loads the built bundle and other installed VST3 plug-ins through the
# same code path (stability checks, comparisons at equal settings).
if (ZYGOTE_BUILD_PLUGIN)
    add_executable(zyrepair_bench_host BenchHost/Main.cpp RenderTool/WavFile.cpp)
    target_include_directories(zyrepair_bench_host PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_include_directories(zyrepair_bench_host SYSTEM PRIVATE
        "${ZYGOTE_JUCE_DIR}/modules/juce_audio_processors_headless/format_types/VST3_SDK")
    target_compile_definitions(zyrepair_bench_host PRIVATE
        JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(zyrepair_bench_host PRIVATE
        juce::juce_audio_processors juce::juce_recommended_config_flags)
    set_target_properties(zyrepair_bench_host PROPERTIES FOLDER "ZYGOTE")

    # zyrepair_ui_snapshot: draws the editor off-screen after some seconds of audio (documentation, review).
    add_executable(zyrepair_ui_snapshot UISnapshot/Main.cpp RenderTool/WavFile.cpp)
    target_include_directories(zyrepair_ui_snapshot PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(zyrepair_ui_snapshot PRIVATE zyrepair_plugin_shared)
    set_target_properties(zyrepair_ui_snapshot PROPERTIES FOLDER "ZYGOTE")
endif()

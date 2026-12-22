# zyrepair_render: offline renderer driven by the validation harness (Benchmarks/).
add_executable(zyrepair_render RenderTool/Main.cpp RenderTool/WavFile.cpp)
target_include_directories(zyrepair_render PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(zyrepair_render PRIVATE zygote_repair_dsp)
zygote_apply_compiler_options(zyrepair_render)
set_target_properties(zyrepair_render PROPERTIES FOLDER "ZYGOTE")

# JUCE-independent DSP library: every signal-processing algorithm of the plug-in lives here, so it can be
# tested and rendered offline without the plug-in framework.
add_library(zygote_repair_dsp STATIC
    Analysis/VoiceAnalyzer.cpp
    Engine/ModuleFactory.cpp
    Engine/Parameters.cpp
    Engine/RepairEngine.cpp
    Impulse/ImpulseRepair.cpp
    Modules/DeBleed.cpp
    Modules/DeBreath.cpp
    Modules/DeClick.cpp
    Modules/DeClip.cpp
    Modules/DeEss.cpp
    Modules/DeHum.cpp
    Modules/DeNoise.cpp
    Modules/DePlosive.cpp
    Modules/DeReverb.cpp
    Modules/DeWind.cpp
    Modules/MouthDeClick.cpp
    Spectral/FramePredictor.cpp
)
target_include_directories(zygote_repair_dsp PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
zygote_apply_compiler_options(zygote_repair_dsp)
if(ZYGOTE_TUNING)
    target_compile_definitions(zygote_repair_dsp PUBLIC ZYGOTE_TUNING=1)
endif()
set_target_properties(zygote_repair_dsp PROPERTIES FOLDER "ZYGOTE")

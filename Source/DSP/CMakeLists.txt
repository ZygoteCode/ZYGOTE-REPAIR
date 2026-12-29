# JUCE-independent DSP library: every signal-processing algorithm of the plug-in lives here, so it can be
# tested and rendered offline without the plug-in framework.
add_library(zygote_repair_dsp STATIC
    Analysis/VoiceAnalyzer.cpp
    Assistant/RepairAssistant.cpp
    Core/Kernels.cpp
    Core/KernelsAvx2.cpp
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
    Modules/SpectralDePlosive.cpp
    Neural/Grid.cpp
    Neural/Network.cpp
    Neural/NeuralStage.cpp
    Spectral/FramePredictor.cpp
    # Sibilance engine of ZYGOTE DEESS 0.6.0 (same author and licence), see Zyda/README.md
    Zyda/Engine/ZNSE/Models/LiveNet.cpp
    Zyda/Engine/ZNSE/Models/NeuralModels.cpp
    Zyda/Engine/ZNSE/Models/StudioNet.cpp
    Zyda/Engine/ZSCI/ParameterSpecs.cpp
    Zyda/Engine/ZSCI/ZydaParameters.cpp
    Zyda/Engine/ZSCI/ZydaProcessor.cpp
)
target_include_directories(zygote_repair_dsp PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
zygote_apply_compiler_options(zygote_repair_dsp)
# One file is compiled for AVX2; it runs only on processors that have it (checked at start-up). Everything else needs SSE2.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "AMD64|x86_64")
    set_source_files_properties(Core/KernelsAvx2.cpp PROPERTIES COMPILE_OPTIONS "$<IF:$<CXX_COMPILER_ID:MSVC>,/arch:AVX2,-mavx2;-mfma>")
    set_source_files_properties(Core/Kernels.cpp PROPERTIES COMPILE_DEFINITIONS ZYGOTE_HAS_AVX2=1)
else()
    set_source_files_properties(Core/KernelsAvx2.cpp PROPERTIES HEADER_FILE_ONLY TRUE)
endif()
if(ZYGOTE_TUNING)
    target_compile_definitions(zygote_repair_dsp PUBLIC ZYGOTE_TUNING=1)
endif()
set_target_properties(zygote_repair_dsp PROPERTIES FOLDER "ZYGOTE")

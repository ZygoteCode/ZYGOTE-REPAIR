# ------------------------------------------------------------------------------
#  Shared plugin code: an INTERFACE library holding the processor, editor, parameter and preset
#  sources, so that the plugin target and the integration tests compile exactly the same code.
# ------------------------------------------------------------------------------
add_library(zyrepair_plugin_shared INTERFACE)

# Factory presets are embedded in the binary so the plugin never depends on installed files.
file(GLOB_RECURSE ZYGOTE_FACTORY_PRESET_FILES CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/Presets/Factory/*.json")
if (ZYGOTE_FACTORY_PRESET_FILES)
    juce_add_binary_data(zyrepair_factory_presets
        HEADER_NAME ZygoteRepairFactoryPresets.h
        NAMESPACE ZygoteRepairFactoryPresets
        SOURCES ${ZYGOTE_FACTORY_PRESET_FILES})
    set_target_properties(zyrepair_factory_presets PROPERTIES FOLDER "ZYGOTE")
    target_link_libraries(zyrepair_plugin_shared INTERFACE zyrepair_factory_presets)
endif()

# The trained networks are part of the binary too (Models/README.md).
file(GLOB ZYGOTE_MODEL_FILES CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/Models/*.zrn")
if (ZYGOTE_MODEL_FILES)
    juce_add_binary_data(zyrepair_models
        HEADER_NAME ZygoteRepairModels.h
        NAMESPACE ZygoteRepairModels
        SOURCES ${ZYGOTE_MODEL_FILES})
    set_target_properties(zyrepair_models PROPERTIES FOLDER "ZYGOTE")
    target_link_libraries(zyrepair_plugin_shared INTERFACE zyrepair_models)
endif()

target_sources(zyrepair_plugin_shared INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/PluginProcessor/PluginProcessor.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/PluginEditor/PluginEditor.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Assistant/AssistantSession.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/UI/Assistant.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Models/ModelStore.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/UI/Controls.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/UI/Displays.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/UI/Models.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/UI/PresetBar.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/UI/Rack.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/UI/Routing.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/UI/SignalFeed.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/UI/ZygoteLookAndFeel.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Parameters/ParameterHelp.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Parameters/ParameterLayout.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Presets/PresetManager.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/Utilities/EditHistory.cpp"
)

target_include_directories(zyrepair_plugin_shared INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}")

target_compile_definitions(zyrepair_plugin_shared INTERFACE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_MODAL_LOOPS_PERMITTED=0
    ZYGOTE_VERSION_STRING="${PROJECT_VERSION}"
)

target_link_libraries(zyrepair_plugin_shared INTERFACE
    zygote_repair_dsp
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

# ------------------------------------------------------------------------------
#  Plugin target: VST3 only (no AU, AAX, LV2 or standalone, by specification).
# ------------------------------------------------------------------------------
juce_add_plugin(ZygoteRepair
    COMPANY_NAME                "ZygoteCode"
    COMPANY_WEBSITE             "https://github.com/ZygoteCode/ZYGOTE-REPAIR"
    BUNDLE_ID                   "com.zygotecode.zygoterepair"
    PLUGIN_MANUFACTURER_CODE    Zygt
    PLUGIN_CODE                 ZgRp
    PRODUCT_NAME                "ZYGOTE REPAIR"
    PLUGIN_NAME                 "ZYGOTE REPAIR"
    DESCRIPTION                 "Coordinated audio restoration"
    VERSION                     "${PROJECT_VERSION}"
    FORMATS                     VST3
    VST3_CATEGORIES             Fx Restoration
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     ${ZYGOTE_COPY_PLUGIN}
    VST3_AUTO_MANIFEST          TRUE
)

target_link_libraries(ZygoteRepair PRIVATE zyrepair_plugin_shared)
set_target_properties(ZygoteRepair PROPERTIES FOLDER "ZYGOTE")

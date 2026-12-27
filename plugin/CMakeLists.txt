# Loop Master: the Loop Draft engine as an instrument plugin (VST3, AU, LV2) and a standalone app.
#
#   cmake -S plugin -B plugin/build -DCMAKE_BUILD_TYPE=Release
#   cmake --build plugin/build --config Release
#
# JUCE is fetched at configure time. It is dual-licensed: AGPLv3, or the JUCE licence (free "Starter" tier).
cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Oldest macOS the plugin runs on")
project(LoopMaster VERSION 0.10.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")   # no separate runtime to install
  add_compile_options(/utf-8)
endif()

include(FetchContent)
FetchContent_Declare(JUCE
  GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG 8.0.9
  GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

# The engine, exactly the sources the phone apps use.
file(GLOB LD_ENGINE_SRC CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/../engine/src/*.cpp)
add_library(loopdraft_engine STATIC ${LD_ENGINE_SRC})
target_include_directories(loopdraft_engine
  PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../engine/include
  PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../engine/src ${CMAKE_CURRENT_SOURCE_DIR}/../engine/third_party)
if(MSVC)
  target_compile_definitions(loopdraft_engine PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# The presets, drum kits and grooves, inside the plugin.
file(GLOB_RECURSE LD_LIBRARY_JSON CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/../content/library/*.json)
juce_add_binary_data(LoopMasterData NAMESPACE LibraryData SOURCES ${LD_LIBRARY_JSON})

# The techno database: all its MIDI files in one block, and the list that says what is where.
juce_add_binary_data(LoopMasterTechno HEADER_NAME TechnoData.h NAMESPACE TechnoData SOURCES
  ${CMAKE_CURRENT_SOURCE_DIR}/../content/techno/pack/techno.json
  ${CMAKE_CURRENT_SOURCE_DIR}/../content/techno/pack/techno.pack)

# What needs the real instruments (its own block: some of these grooves have the name of the one they replace), and the styles.
file(GLOB LD_STUDIO_JSON CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/../content/studio/*/*.json)
juce_add_binary_data(LoopMasterStudioContent HEADER_NAME StudioContent.h NAMESPACE StudioContent SOURCES
  ${LD_STUDIO_JSON} ${CMAKE_CURRENT_SOURCE_DIR}/../content/styles/styles.json)

# The recordings of the real instruments and drums, about 29 MB. They are part of every plugin file and of the app, so
# each of them works alone. On macOS they lie in the bundles instead: the program is in there twice, once for each
# kind of processor, and the recordings would be too.
file(GLOB LD_STUDIO_PACKS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/../content/studio/*.lds)
if(NOT APPLE)
  juce_add_binary_data(LoopMasterStudio HEADER_NAME StudioData.h NAMESPACE StudioData SOURCES ${LD_STUDIO_PACKS})
  set(LM_STUDIO LoopMasterStudio)
endif()
function(loop_bundle_recordings target)
  if(APPLE)
    set_source_files_properties(${LD_STUDIO_PACKS} PROPERTIES HEADER_FILE_ONLY ON MACOSX_PACKAGE_LOCATION "Resources/studio")
    foreach(format VST3 AU Standalone)
      if(TARGET ${target}_${format})
        target_sources(${target}_${format} PRIVATE ${LD_STUDIO_PACKS})
      endif()
    endforeach()
  endif()
endfunction()

set(LM_FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND LM_FORMATS AU)
endif()
if(UNIX AND NOT APPLE)
  list(APPEND LM_FORMATS LV2)
endif()

juce_add_plugin(LoopMaster
  PRODUCT_NAME "Loop Master"
  COMPANY_NAME "Loop Draft"
  BUNDLE_ID com.loopdraft.loopmaster
  PLUGIN_MANUFACTURER_CODE Lpdr
  PLUGIN_CODE Lpms
  FORMATS ${LM_FORMATS}
  IS_SYNTH TRUE
  NEEDS_MIDI_INPUT TRUE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE
  VST3_CATEGORIES Instrument Drum Synth
  AU_MAIN_TYPE kAudioUnitType_MusicDevice
  LV2URI "https://github.com/friweber/Loop-Draft/loop-master")

target_sources(LoopMaster PRIVATE src/Processor.cpp src/Editor.cpp src/Content.cpp)
loop_bundle_recordings(LoopMaster)
target_compile_definitions(LoopMaster PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_DISPLAY_SPLASH_SCREEN=0
  JUCE_REPORT_APP_USAGE=0)
target_link_libraries(LoopMaster
  PRIVATE loopdraft_engine LoopMasterData LoopMasterTechno LoopMasterStudioContent ${LM_STUDIO} juce::juce_audio_utils
  PUBLIC juce::juce_recommended_config_flags)

# Loop Live: Loop Master with the hardware on the table wired in (a bass synth played by MIDI, two inputs, a looper).
# The same sources, built with LOOP_LIVE=1; an effect, so a DAW gives it the inputs.
juce_add_plugin(LoopLive
  PRODUCT_NAME "Loop Live"
  COMPANY_NAME "Loop Draft"
  BUNDLE_ID com.loopdraft.looplive
  PLUGIN_MANUFACTURER_CODE Lpdr
  PLUGIN_CODE Lpli
  FORMATS ${LM_FORMATS}
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT TRUE
  NEEDS_MIDI_OUTPUT TRUE
  IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS TRUE
  COPY_PLUGIN_AFTER_BUILD FALSE
  MICROPHONE_PERMISSION_ENABLED TRUE
  MICROPHONE_PERMISSION_TEXT "Loop Live needs the audio inputs to hear your instruments."
  VST3_CATEGORIES Fx Instrument
  AU_MAIN_TYPE kAudioUnitType_MusicEffect
  LV2URI "https://github.com/friweber/Loop-Draft/loop-live")
target_sources(LoopLive PRIVATE src/Processor.cpp src/Editor.cpp src/Content.cpp)
loop_bundle_recordings(LoopLive)
target_include_directories(LoopLive PUBLIC src)
target_compile_definitions(LoopLive PUBLIC
  LOOP_LIVE=1
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_DISPLAY_SPLASH_SCREEN=0
  JUCE_REPORT_APP_USAGE=0)
target_link_libraries(LoopLive
  PRIVATE loopdraft_engine LoopMasterData LoopMasterTechno LoopMasterStudioContent ${LM_STUDIO} juce::juce_audio_utils
  PUBLIC juce::juce_recommended_config_flags)

# Loop Pedals: only the pedals, as an effect for sound that comes in (a guitar, a bass, a synth), and as an app.
juce_add_plugin(LoopPedals
  PRODUCT_NAME "Loop Pedals"
  COMPANY_NAME "Loop Draft"
  BUNDLE_ID com.loopdraft.looppedals
  PLUGIN_MANUFACTURER_CODE Lpdr
  PLUGIN_CODE Lppd
  FORMATS ${LM_FORMATS}
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE
  MICROPHONE_PERMISSION_ENABLED TRUE
  MICROPHONE_PERMISSION_TEXT "Loop Pedals needs the audio input to hear your instrument."
  VST3_CATEGORIES Fx
  AU_MAIN_TYPE kAudioUnitType_Effect
  LV2URI "https://github.com/friweber/Loop-Draft/loop-pedals")
target_sources(LoopPedals PRIVATE pedals/PedalsProcessor.cpp pedals/PedalsEditor.cpp)
target_include_directories(LoopPedals PUBLIC src pedals)
target_compile_definitions(LoopPedals PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_DISPLAY_SPLASH_SCREEN=0
  JUCE_REPORT_APP_USAGE=0)
target_link_libraries(LoopPedals
  PRIVATE loopdraft_engine juce::juce_audio_utils
  PUBLIC juce::juce_recommended_config_flags)

# Runs the processor like a host would: transport, outputs, automation, MIDI, state. Used by CI.
option(LOOPMASTER_SELFTEST "Build the plugin self-test" OFF)
if(LOOPMASTER_SELFTEST)
  add_executable(LoopMasterSelfTest tests/SelfTest.cpp)
  target_include_directories(LoopMasterSelfTest PRIVATE $<TARGET_PROPERTY:LoopMaster,INCLUDE_DIRECTORIES>)
  target_compile_definitions(LoopMasterSelfTest PRIVATE $<TARGET_PROPERTY:LoopMaster,COMPILE_DEFINITIONS>)
  target_link_libraries(LoopMasterSelfTest PRIVATE LoopMaster)
  add_executable(LoopLiveSelfTest tests/LiveSelfTest.cpp)
  target_include_directories(LoopLiveSelfTest PRIVATE $<TARGET_PROPERTY:LoopLive,INCLUDE_DIRECTORIES>)
  target_compile_definitions(LoopLiveSelfTest PRIVATE $<TARGET_PROPERTY:LoopLive,COMPILE_DEFINITIONS>)
  target_link_libraries(LoopLiveSelfTest PRIVATE LoopLive)
  add_executable(LoopPedalsSelfTest tests/PedalsSelfTest.cpp)
  target_include_directories(LoopPedalsSelfTest PRIVATE $<TARGET_PROPERTY:LoopPedals,INCLUDE_DIRECTORIES>)
  target_compile_definitions(LoopPedalsSelfTest PRIVATE $<TARGET_PROPERTY:LoopPedals,COMPILE_DEFINITIONS>)
  target_link_libraries(LoopPedalsSelfTest PRIVATE LoopPedals)
endif()

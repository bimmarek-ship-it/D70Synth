cmake_minimum_required(VERSION 3.22)
project(D70Synth VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Confere de uma vez todos os arquivos do projeto (upload incompleto no git/AppVeyor e a causa
# mais comum de "Nao foi possivel encontrar o arquivo de origem").
set(D70_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/SysexBank.cpp
    Source/EmbeddedSyx.cpp
    Source/EmbeddedSyx.h
    Source/SF2Sound.cpp
    Source/SF2Voice.cpp
    Source/SysexBank.h
    Source/SF2Sound.h
    Source/SF2Voice.h
    Source/PluginProcessor.h
    Source/PluginEditor.h
    Source/ToneCategories.h
    Source/D70LookAndFeel.h
    Source/SysexPatchParser.h
    Source/D70Keyboard.h
    Source/D70Bender.h
    Source/D70Lcd.h
    Source/D70Panel.h
    Source/D70Lever.h
    Source/ToneShape.h
    Source/FxEngine.h)
set(D70_MISSING "")
foreach(f IN LISTS D70_SOURCES)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${f}")
        list(APPEND D70_MISSING "${f}")
    endif()
endforeach()
if(D70_MISSING)
    string(REPLACE ";" ", " D70_MISSING_TXT "${D70_MISSING}")
    message(FATAL_ERROR "AUSENTES: ${D70_MISSING_TXT} | Envie a pasta Source completa do zip mais recente.")
endif()

# JUCE: por padrao o CMake baixa o JUCE 8.0.4 do GitHub (precisa de git e internet).
# Se o download falhar na sua maquina (git ausente, proxy, firewall), baixe/clone o JUCE
# 8.0.4 manualmente e configure com:  cmake -B build -DJUCE_PATH=C:/caminho/para/JUCE
set(JUCE_PATH "" CACHE PATH "Pasta de um JUCE ja baixado (opcional; evita o download)")

if(JUCE_PATH)
    if(NOT EXISTS "${JUCE_PATH}/CMakeLists.txt")
        message(FATAL_ERROR "JUCE_PATH='${JUCE_PATH}' nao parece uma pasta do JUCE (sem CMakeLists.txt).")
    endif()
    add_subdirectory("${JUCE_PATH}" JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    set(FETCHCONTENT_QUIET OFF) # mostra o progresso do "git clone" do JUCE no log
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE
        GIT_PROGRESS TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(D70Synth
    COMPANY_NAME "D70Clone"
    PLUGIN_MANUFACTURER_CODE D70c
    PLUGIN_CODE D70s
    FORMATS VST3 Standalone
    PRODUCT_NAME "D-70 Synth"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(D70Synth PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/SysexBank.cpp
    Source/EmbeddedSyx.cpp
    Source/EmbeddedSyx.h
    Source/SF2Sound.cpp
    Source/SF2Voice.cpp
    Source/ToneCategories.h
    Source/D70LookAndFeel.h
    Source/SysexPatchParser.h
    Source/D70Keyboard.h
    Source/D70Bender.h
    Source/D70Lcd.h
    Source/D70Panel.h
    Source/D70Lever.h
    Source/ToneShape.h
    Source/FxEngine.h)

target_compile_definitions(D70Synth PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(D70Synth PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_opengl
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)

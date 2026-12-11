cmake_minimum_required(VERSION 3.22)
project(PilloStudio VERSION 0.71.0)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_gui_app(PilloStudio
    PRODUCT_NAME "Pillo Studio"
    COMPANY_NAME "Jhisus"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/pillo_icon.png")

juce_add_binary_data(PilloAssets SOURCES
    Resources/jhivi.png
    Resources/pillo.png
    Resources/pillo_file.ico)

target_sources(PilloStudio PRIVATE
    Source/Main.cpp
    Source/Engine.cpp
    Source/Jhivi.cpp
    Source/LlmClient.cpp
    Source/VoiceStudio.cpp
    Source/VoiceTools.cpp
    Source/Profiles.cpp
    Source/NativeOwner.cpp
    Source/SongClient.cpp
    Source/MainComponent.cpp)

target_compile_definitions(PilloStudio PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_PLUGINHOST_VST3=1
    PILLO_VERSION=\"${PROJECT_VERSION}\")

# Drivers ASIO (Windows): el SDK de Steinberg (licencia GPLv3/propietaria) se descarga al compilar
set(PILLO_ASIO_SDK "" CACHE PATH "Carpeta del SDK de ASIO (con common/iasiodrv.h)")
if(WIN32 AND PILLO_ASIO_SDK AND EXISTS "${PILLO_ASIO_SDK}/common/iasiodrv.h")
    message(STATUS "Pillo Studio: ASIO activado (${PILLO_ASIO_SDK})")
    target_include_directories(PilloStudio PRIVATE "${PILLO_ASIO_SDK}/common")
    target_compile_definitions(PilloStudio PRIVATE JUCE_ASIO=1)
endif()

target_link_libraries(PilloStudio PRIVATE
    PilloAssets
    juce::juce_audio_utils
    juce::juce_gui_extra
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)

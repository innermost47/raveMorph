cmake_minimum_required(VERSION 3.22)
project(RaveMorph VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

if(DEFINED JUCE_PATH)
    add_subdirectory(${JUCE_PATH} ${CMAKE_BINARY_DIR}/JUCE)
else()
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.4
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

FetchContent_Declare(minibpm
    GIT_REPOSITORY https://github.com/breakfastquay/minibpm.git
    GIT_TAG        master
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(minibpm)
 
FetchContent_Declare(signalsmith_stretch
    GIT_REPOSITORY https://github.com/Signalsmith-Audio/signalsmith-stretch.git
    GIT_TAG        main
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(signalsmith_stretch)


option(RAVEMORPH_USE_TORCH "Download/link LibTorch and activate RAVE" ON)
set(LIBTORCH_VERSION "2.5.0" CACHE STRING "LibTorch version to download")
set(LIBTORCH_LOCAL "" CACHE PATH "Path to a local LibTorch (skips download)")

set(Torch_FOUND FALSE)

if(RAVEMORPH_USE_TORCH)
    if(LIBTORCH_LOCAL)
        set(TORCH_ROOT "${LIBTORCH_LOCAL}")
    else()
        if(WIN32)
            set(_lt_file "libtorch-win-shared-with-deps-${LIBTORCH_VERSION}%2Bcpu.zip")
            set(_lt_url  "https://download.pytorch.org/libtorch/cpu/${_lt_file}")
        elseif(APPLE)
            set(_lt_file "libtorch-macos-arm64-${LIBTORCH_VERSION}.zip")
            set(_lt_url  "https://download.pytorch.org/libtorch/cpu/${_lt_file}")
        else()
            set(_lt_file "libtorch-cxx11-abi-shared-with-deps-${LIBTORCH_VERSION}%2Bcpu.zip")
            set(_lt_url  "https://download.pytorch.org/libtorch/cpu/${_lt_file}")
        endif()

        message(STATUS "Downloading LibTorch ${LIBTORCH_VERSION}:")
        message(STATUS "  ${_lt_url}")

        FetchContent_Declare(libtorch URL "${_lt_url}")
        FetchContent_MakeAvailable(libtorch)
        set(TORCH_ROOT "${libtorch_SOURCE_DIR}")
    endif()

    if(EXISTS "${TORCH_ROOT}/libtorch")
        set(TORCH_ROOT "${TORCH_ROOT}/libtorch")
    endif()

    list(APPEND CMAKE_PREFIX_PATH "${TORCH_ROOT}")
    find_package(Torch QUIET)

    if(Torch_FOUND)
        message(STATUS "LibTorch OK : ${TORCH_LIBRARIES}")
    else()
        message(WARNING "LibTorch not found after download.\n"
            "Check LIBTORCH_VERSION (does the version exist?)"
            "or provide -DLIBTORCH_LOCAL=/path/to/libtorch")
    endif()
else()
    message(STATUS "RAVEMORPH_USE_TORCH=OFF -> build sans RAVE")
endif()

juce_add_plugin(RaveMorph
    PLUGIN_MANUFACTURER_CODE Innm
    PLUGIN_CODE Rvmf
    FORMATS VST3 Standalone
    PRODUCT_NAME "RaveMorph"
    COMPANY_NAME "InnerMost47"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_AUTO_MANIFEST FALSE
)

target_sources(RaveMorph PRIVATE
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
    ${minibpm_SOURCE_DIR}/src/MiniBpm.cpp
)

target_include_directories(RaveMorph PRIVATE
    ${minibpm_SOURCE_DIR}/src
    ${signalsmith_stretch_SOURCE_DIR}
)

target_compile_definitions(RaveMorph PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(RaveMorph PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_audio_processors
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)

if(TARGET signalsmith-linear)
    target_link_libraries(RaveMorph PRIVATE signalsmith-linear)
elseif(TARGET signalsmith_linear)
    target_link_libraries(RaveMorph PRIVATE signalsmith_linear)
endif()


if(Torch_FOUND)
    target_link_libraries(RaveMorph PRIVATE ${TORCH_LIBRARIES})
    target_compile_definitions(RaveMorph PRIVATE RAVEMORPH_HAVE_TORCH=1)
else()
    target_compile_definitions(RaveMorph PRIVATE RAVEMORPH_HAVE_TORCH=0)
endif()
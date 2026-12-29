cmake_minimum_required(VERSION 3.22)

project(WorshipRig VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(POLICY CMP0169)
    cmake_policy(SET CMP0169 OLD)
endif()

include(FetchContent)

# ------------------------------------------------------------------------------
# JUCE 8
# ------------------------------------------------------------------------------
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.15
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

# ------------------------------------------------------------------------------
# Eigen 3.4 (Header-only, populated without configuring Eigen's test suite)
# ------------------------------------------------------------------------------
FetchContent_Declare(
    Eigen
    GIT_REPOSITORY https://gitlab.com/libeigen/eigen.git
    GIT_TAG        3.4.0
    GIT_SHALLOW    TRUE
)
FetchContent_GetProperties(Eigen)
if(NOT eigen_POPULATED)
    FetchContent_Populate(Eigen)
endif()

if(NOT TARGET Eigen3::Eigen)
    add_library(Eigen3::Eigen INTERFACE IMPORTED)
    set_target_properties(Eigen3::Eigen PROPERTIES
        INTERFACE_INCLUDE_DIRECTORIES "${eigen_SOURCE_DIR}"
    )
endif()

# ------------------------------------------------------------------------------
# NeuralAmpModelerCore (compiled as a clean static library, skipping CLI tools)
# ------------------------------------------------------------------------------
FetchContent_Declare(
    NeuralAmpModelerCore
    GIT_REPOSITORY https://github.com/sdatkinson/NeuralAmpModelerCore.git
    GIT_TAG        v0.6.2
    GIT_SHALLOW    TRUE
    GIT_SUBMODULES ""
)
FetchContent_GetProperties(NeuralAmpModelerCore)
if(NOT neuralampmodelercore_POPULATED)
    FetchContent_Populate(NeuralAmpModelerCore)
endif()

file(GLOB NAM_CORE_SOURCES_TOP
    "${neuralampmodelercore_SOURCE_DIR}/NAM/*.cpp"
    "${neuralampmodelercore_SOURCE_DIR}/NAM/*.c"
)
file(GLOB NAM_CORE_SOURCES_SUB
    "${neuralampmodelercore_SOURCE_DIR}/NAM/*/*.cpp"
)

# The wrapper includes the pinned implementation and specialises just its
# eight-channel layer. Never edit the downloaded dependency in place.
if(MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 8)
    list(REMOVE_ITEM NAM_CORE_SOURCES_SUB "${neuralampmodelercore_SOURCE_DIR}/NAM/wavenet/a2_fast.cpp")
    list(APPEND NAM_CORE_SOURCES_SUB Source/DSP/NamA2.cpp)
endif()

add_library(nam_core STATIC
    ${NAM_CORE_SOURCES_TOP}
    ${NAM_CORE_SOURCES_SUB}
)
target_compile_features(nam_core PUBLIC cxx_std_20)
target_include_directories(nam_core SYSTEM PUBLIC
    "${neuralampmodelercore_SOURCE_DIR}"
    "${neuralampmodelercore_SOURCE_DIR}/NAM"
    "${neuralampmodelercore_SOURCE_DIR}/Dependencies/nlohmann"
)
target_link_libraries(nam_core PUBLIC Eigen3::Eigen)
target_compile_definitions(nam_core PUBLIC
    NAM_ENABLE_A2_FAST
    $<$<CONFIG:Release>:NDEBUG>
    $<$<CONFIG:Release>:EIGEN_NO_DEBUG>
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)
if(MSVC)
    target_compile_options(nam_core PRIVATE
        /utf-8
        /MP
        /W0
        $<$<CONFIG:Release>:/O2 /Oi /Ot /arch:AVX2 /fp:fast /GL>
    )
    target_link_options(nam_core INTERFACE
        "/WHOLEARCHIVE:$<TARGET_FILE:nam_core>"
        $<$<CONFIG:Release>:/LTCG>
    )
endif()

# ------------------------------------------------------------------------------
# Signalsmith Stretch (Polyphonic Pitch Shifting — Header-only MIT C++)
# ------------------------------------------------------------------------------
FetchContent_Declare(
    signalsmith_stretch
    GIT_REPOSITORY https://github.com/Signalsmith-Audio/signalsmith-stretch.git
    GIT_TAG        1.4.0
    GIT_SHALLOW    TRUE
    GIT_SUBMODULES ""
)
FetchContent_MakeAvailable(signalsmith_stretch)

# ------------------------------------------------------------------------------
# Native ASIO SDK Resolution (Local third_party/asiosdk OR FetchContent fallback)
# JUCE's juce_win32_ASIO.cpp only needs the ASIO SDK common/ headers (iasiodrv.h).
# ------------------------------------------------------------------------------
set(WORSHIPRIG_ASIO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/asiosdk")
set(WORSHIPRIG_HAS_ASIO 0)
set(WORSHIPRIG_ASIO_INCLUDE_DIRS "")

if(EXISTS "${WORSHIPRIG_ASIO_DIR}/common/iasiodrv.h")
    set(WORSHIPRIG_HAS_ASIO 1)
    list(APPEND WORSHIPRIG_ASIO_INCLUDE_DIRS
        "${WORSHIPRIG_ASIO_DIR}/common"
        "${WORSHIPRIG_ASIO_DIR}/host"
        "${WORSHIPRIG_ASIO_DIR}/host/pc"
    )
    message(STATUS "LanternRig: Local Steinberg ASIO SDK detected at ${WORSHIPRIG_ASIO_DIR} -> JUCE_ASIO=1")
elseif(EXISTS "${WORSHIPRIG_ASIO_DIR}/iasiodrv.h")
    set(WORSHIPRIG_HAS_ASIO 1)
    list(APPEND WORSHIPRIG_ASIO_INCLUDE_DIRS "${WORSHIPRIG_ASIO_DIR}")
    message(STATUS "LanternRig: Local Steinberg ASIO SDK headers detected at ${WORSHIPRIG_ASIO_DIR} -> JUCE_ASIO=1")
else()
    FetchContent_Declare(
        asio_sdk
        GIT_REPOSITORY https://github.com/audiosdk/asio.git
        GIT_TAG        496a0765b8bb9c26f764f22f9a9712a937177db2 # ASIO SDK 2.3.4
        GIT_SHALLOW    FALSE
        GIT_SUBMODULES ""
    )
    FetchContent_GetProperties(asio_sdk)
    if(NOT asio_sdk_POPULATED)
        FetchContent_Populate(asio_sdk)
    endif()
    if(EXISTS "${asio_sdk_SOURCE_DIR}/common/iasiodrv.h")
        set(WORSHIPRIG_HAS_ASIO 1)
        list(APPEND WORSHIPRIG_ASIO_INCLUDE_DIRS
            "${asio_sdk_SOURCE_DIR}/common"
            "${asio_sdk_SOURCE_DIR}/host"
            "${asio_sdk_SOURCE_DIR}/host/pc"
        )
        message(STATUS "LanternRig: Fetched ASIO SDK headers via FetchContent -> JUCE_ASIO=1")
    elseif(EXISTS "${asio_sdk_SOURCE_DIR}/iasiodrv.h")
        set(WORSHIPRIG_HAS_ASIO 1)
        list(APPEND WORSHIPRIG_ASIO_INCLUDE_DIRS "${asio_sdk_SOURCE_DIR}")
        message(STATUS "LanternRig: Fetched ASIO SDK root headers via FetchContent -> JUCE_ASIO=1")
    else()
        message(WARNING "LanternRig: Could not locate iasiodrv.h in fetched ASIO SDK -> JUCE_ASIO=0")
    endif()
endif()

# ------------------------------------------------------------------------------
# Embedded HD-2D Ultra-Legible Typography Assets (Atkinson Hyperlegible + JetBrains Mono)
# ------------------------------------------------------------------------------
juce_add_binary_data(WorshipRigAssets
    SOURCES
        Assets/Fonts/AtkinsonHyperlegible-Regular.ttf
        Assets/Fonts/AtkinsonHyperlegible-Bold.ttf
        Assets/Fonts/JetBrainsMono-SemiBold.ttf
        Assets/Fonts/JetBrainsMono-Bold.ttf
        Assets/lantern_icon_64.png
        Assets/lantern_icon_256.png
)

# ------------------------------------------------------------------------------
# LanternRig Standalone Application Target
# ------------------------------------------------------------------------------
juce_add_gui_app(WorshipRig
    PRODUCT_NAME        "LanternRig"
    COMPANY_NAME        "LanternRig"
    VERSION             "${PROJECT_VERSION}"
    ICON_BIG            "${CMAKE_CURRENT_SOURCE_DIR}/Assets/lantern_icon_256.png"
    ICON_SMALL          "${CMAKE_CURRENT_SOURCE_DIR}/Assets/lantern_icon_64.png"
)

# The portable Windows app resolves user data next to its executable.
if(WIN32)
    set_target_properties(WorshipRig PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_CURRENT_SOURCE_DIR}")
endif()

juce_generate_juce_header(WorshipRig)

target_sources(WorshipRig PRIVATE
    Source/Main.cpp
    Source/MainComponent.h
    Source/MainComponent.cpp
    Source/Audio/RigState.h
    Source/Audio/AssetLibraryManager.h
    Source/Audio/AssetLibraryManager.cpp
    Source/Audio/SignalChainGraph.h
    Source/Audio/SignalChainGraph.cpp
    Source/Audio/AssignManager.h
    Source/Audio/AssignManager.cpp
    Source/Audio/AudioEngine.h
    Source/Audio/AudioEngine.cpp
    Source/Audio/CallAudioBroadcaster.h
    Source/Audio/CallAudioBroadcaster.cpp
    Source/Audio/MidiControllerManager.h
    Source/Audio/MidiControllerManager.cpp
    Source/Audio/PresetManager.h
    Source/Audio/PresetManager.cpp
    Source/Network/WebRemoteServer.h
    Source/Network/WebRemoteServer.cpp
    Source/DSP/DspUtils.h
    Source/DSP/InputSection.h
    Source/DSP/InputSection.cpp
    Source/DSP/Tuner.h
    Source/DSP/Tuner.cpp
    Source/DSP/ParallelCompressor.h
    Source/DSP/ParallelCompressor.cpp
    Source/DSP/PolyOctave.h
    Source/DSP/PitchSection.h
    Source/DSP/PitchSection.cpp
    Source/DSP/WahSection.h
    Source/DSP/WahSection.cpp
    Source/DSP/DriveSection.h
    Source/DSP/DriveSection.cpp
    Source/DSP/AmpSection.h
    Source/DSP/AmpSection.cpp
    Source/DSP/CabSection.h
    Source/DSP/CabSection.cpp
    Source/DSP/StereoModulation.h
    Source/DSP/StereoModulation.cpp
    Source/DSP/StereoDelay.h
    Source/DSP/StereoDelay.cpp
    Source/DSP/CodexTank.h
    Source/DSP/StereoReverb.h
    Source/DSP/StereoReverb.cpp
    Source/DSP/WorshipPadSynth.h
    Source/DSP/WorshipPadSynth.cpp
    Source/DSP/GlobalOutputEq.h
    Source/DSP/GlobalOutputEq.cpp
    Source/DSP/WorshipMetronome.h
    Source/DSP/WorshipMetronome.cpp
    Source/UI/AmpFaceplateComponent.h
    Source/UI/AudioSettingsDialog.h
    Source/UI/AssignMatrixDialog.h
    Source/UI/CallModeDialog.h
    Source/UI/ChainEditorView.h
    Source/UI/CodexPanel.h
    Source/UI/CorpsSelectorDialog.h
    Source/UI/CorpsThemeManager.h
    Source/UI/CorpsThemeManager.cpp
    Source/UI/GlobalEqDialog.h
    Source/UI/LibraryManagerDialog.h
    Source/UI/MidiMapDialog.h
    Source/UI/PhoneRemoteDialog.h
    Source/UI/StudioSuiteDialog.h
    Source/UI/SystemTelemetryDialog.h
    Source/UI/WorshipPadDialog.h
    Source/UI/QrCodeGenerator.h
    Source/UI/PixelArtAssets.h
    Source/UI/PixelArtAssets.cpp
    Source/UI/PixelHeroLookAndFeel.h
    Source/UI/PixelHeroLookAndFeel.cpp
    Source/UI/RealisticAmpHeadView.h
    Source/UI/UnifiedFootswitchDock.h
)

target_include_directories(WorshipRig PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/Source"
    ${WORSHIPRIG_ASIO_INCLUDE_DIRS}
)

target_compile_definitions(WorshipRig PRIVATE
    JUCE_WASAPI=1
    JUCE_WASAPI_EXCLUSIVE=1
    JUCE_DIRECTSOUND=1
    JUCE_ASIO=${WORSHIPRIG_HAS_ASIO}
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:WorshipRig,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:WorshipRig,JUCE_VERSION>"
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

if(MSVC)
    target_compile_options(WorshipRig PRIVATE
        /utf-8
        /permissive-
        /MP
        # Keep /fp:precise + AVX2 so DSP math uses Ryzen 7 SIMD while preserving strict IEEE-754 safety
        /fp:precise
        $<$<CONFIG:Release>:/O2 /Oi /Ot /arch:AVX2 /GL>
    )
    target_link_options(WorshipRig PRIVATE
        $<$<CONFIG:Release>:/LTCG>
    )
endif()

target_link_libraries(WorshipRig PRIVATE
    WorshipRigAssets
    nam_core
    signalsmith-stretch
    $<$<BOOL:${WIN32}>:avrt>
    juce::juce_gui_extra
    juce::juce_audio_utils
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
    $<$<CONFIG:Release>:juce::juce_recommended_lto_flags>
)

if(WIN32)
    target_link_libraries(WorshipRig PRIVATE avrt ws2_32 iphlpapi psapi)
endif()

# Ensure Assets/Corps/ and Assets/Hardware/ artworks are always bundled alongside the executable
file(GENERATE
    OUTPUT "${CMAKE_BINARY_DIR}/copy_corps_assets_$<CONFIG>.cmake"
    CONTENT "
foreach(_sub Corps Hardware Icons)
    get_filename_component(_src \"${CMAKE_CURRENT_SOURCE_DIR}/Assets/\${_sub}\" REALPATH)
    get_filename_component(_dst \"$<TARGET_FILE_DIR:WorshipRig>/Assets/\${_sub}\" REALPATH)
    if(NOT _src STREQUAL _dst AND EXISTS \"\${_src}\")
        execute_process(COMMAND \"${CMAKE_COMMAND}\" -E copy_directory \"\${_src}\" \"\${_dst}\")
    endif()
endforeach()
")
add_custom_command(TARGET WorshipRig POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_BINARY_DIR}/copy_corps_assets_$<CONFIG>.cmake"
    COMMENT "Bundling Assets/Corps artwork next to executable if needed"
)

include(CTest)
if(BUILD_TESTING)
    juce_add_console_app(LanternRigTests PRODUCT_NAME "LanternRigTests")
    juce_generate_juce_header(LanternRigTests)
    target_sources(LanternRigTests PRIVATE
        Tests/Regression.cpp
        Tests/NamA2Reference.cpp
        Source/Audio/MidiControllerManager.cpp
        Source/DSP/ParallelCompressor.cpp
        Source/DSP/WahSection.cpp
        Source/DSP/DriveSection.cpp
        Source/DSP/GlobalOutputEq.cpp
        Source/DSP/InputSection.cpp
        Source/DSP/Tuner.cpp
        Source/DSP/AmpSection.cpp
        Source/DSP/StereoDelay.cpp
        Source/DSP/StereoModulation.cpp
        Source/DSP/CabSection.cpp
        Source/Audio/CabRouting.h
        Source/DSP/PitchSection.cpp
        Source/DSP/StereoReverb.cpp
        Source/Audio/SignalChainGraph.cpp
        Source/Audio/PresetManager.cpp
        Source/Audio/AssetLibraryManager.cpp
        Source/Audio/AssignManager.cpp
    )
    target_include_directories(LanternRigTests PRIVATE Source)
    target_compile_definitions(LanternRigTests PRIVATE
        JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0 JUCE_STRICT_REFCOUNTEDPOINTER=1 NOMINMAX WIN32_LEAN_AND_MEAN)
    if(MSVC)
        target_compile_options(LanternRigTests PRIVATE /utf-8 /fp:precise)
        # Match the original nam_core math and instruction set in the reference.
        set_source_files_properties(Tests/NamA2Reference.cpp PROPERTIES
            COMPILE_OPTIONS "$<$<CONFIG:Release>:/O2;/Oi;/Ot;/arch:AVX2;/fp:fast;/GL>")
    endif()
    target_link_libraries(LanternRigTests PRIVATE
        nam_core signalsmith-stretch juce::juce_dsp juce::juce_audio_formats juce::juce_gui_basics juce::juce_recommended_config_flags)
    add_test(NAME LanternRig.nam COMMAND LanternRigTests nam
        "${neuralampmodelercore_SOURCE_DIR}/example_models/slimmable_container.nam")
    add_test(NAME LanternRig.nam-profile COMMAND LanternRigTests nam-profile
        "${neuralampmodelercore_SOURCE_DIR}/example_models/slimmable_container.nam")
    add_test(NAME LanternRig.nam-a2 COMMAND LanternRigTests nam-a2
        "${neuralampmodelercore_SOURCE_DIR}/example_models/A2.nam")
    add_test(NAME LanternRig.nam-a2-profile COMMAND LanternRigTests nam-profile
        "${neuralampmodelercore_SOURCE_DIR}/example_models/A2.nam")
    set_tests_properties(LanternRig.nam LanternRig.nam-profile LanternRig.nam-a2
        LanternRig.nam-a2-profile PROPERTIES TIMEOUT 30)
    foreach(suite IN ITEMS presets topology dsp transitions reverb codex codex-controls pog cab)
        add_test(NAME LanternRig.${suite} COMMAND LanternRigTests ${suite})
        set_tests_properties(LanternRig.${suite} PROPERTIES TIMEOUT 30)
    endforeach()
endif()

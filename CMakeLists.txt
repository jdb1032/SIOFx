cmake_minimum_required(VERSION 3.25)
project(SIOFx VERSION 0.2.0 LANGUAGES C CXX)

if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_CXX_COMPILER_ARCHITECTURE_ID STREQUAL "x64")
    message(FATAL_ERROR "SIOFx requires Windows x64 and MSVC.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Git REQUIRED)
include(FetchContent)
set(SIOFX_JUCE_SOURCE "" CACHE PATH "Optional local checkout of the pinned JUCE revision")
if(SIOFX_JUCE_SOURCE)
    set(FETCHCONTENT_SOURCE_DIR_JUCE "${SIOFX_JUCE_SOURCE}")
endif()
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 677fe413279636cbd764e2a4a1b9a266e390c489
    GIT_CONFIG http.sslBackend=schannel
)
FetchContent_GetProperties(JUCE)
if(NOT juce_POPULATED)
    FetchContent_MakeAvailable(JUCE)
endif()

# Apply the patch before the JUCE module sources are compiled. Accept an already
# patched checkout so that reconfiguring and local builds are reproducible.
set(siofx_patch "${CMAKE_CURRENT_SOURCE_DIR}/cmake/juce-realtime.patch")
execute_process(COMMAND "${GIT_EXECUTABLE}" -c "safe.directory=${juce_SOURCE_DIR}"
    -c core.whitespace=cr-at-eol apply --reverse --check "${siofx_patch}"
    WORKING_DIRECTORY "${juce_SOURCE_DIR}" RESULT_VARIABLE siofx_patched ERROR_QUIET)
if(NOT siofx_patched EQUAL 0)
    execute_process(COMMAND "${GIT_EXECUTABLE}" -c "safe.directory=${juce_SOURCE_DIR}"
        -c core.whitespace=cr-at-eol apply "${siofx_patch}"
        WORKING_DIRECTORY "${juce_SOURCE_DIR}" COMMAND_ERROR_IS_FATAL ANY)
endif()

juce_add_gui_app(SIOFx PRODUCT_NAME "SIOFx" COMPANY_NAME "SIOFx")
set_property(SOURCE src/Main.cpp APPEND PROPERTY COMPILE_DEFINITIONS "SIOFX_VERSION=\"${PROJECT_VERSION}\"")
target_sources(SIOFx PRIVATE
    src/Main.cpp
    src/core/AppConfig.cpp
    src/audio/AudioEngine.cpp
    src/audio/DeviceManagerController.cpp
    src/plugins/PluginManagerController.cpp
    src/ui/MainWindow.cpp
    src/ui/PluginSlotComponent.cpp
    src/ui/MeterComponent.cpp
    src/ui/DiagnosticsComponent.cpp
)
target_include_directories(SIOFx PRIVATE src)
target_compile_options(SIOFx PRIVATE /utf-8)
target_compile_definitions(SIOFx PRIVATE
    JUCE_ASIO=1 JUCE_WASAPI=0 JUCE_DIRECTSOUND=0 JUCE_WINMM=0
    JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_USE_FLAC=0 JUCE_USE_OGGVORBIS=0 JUCE_ASIO_DEBUGGING=0
)
target_link_libraries(SIOFx PRIVATE
    juce::juce_audio_devices juce::juce_audio_processors
    juce::juce_recommended_config_flags
)

include(CTest)
if(BUILD_TESTING)
    add_executable(SIOFxTests tests/Main.cpp tests/AllocationCounter.cpp tests/AudioBufferTests.cpp
        tests/PluginChainTests.cpp tests/RealtimeStateTests.cpp)
    target_include_directories(SIOFxTests PRIVATE src)
    target_compile_options(SIOFxTests PRIVATE /W4)
    add_test(NAME SIOFx.Realtime COMMAND SIOFxTests)

    juce_add_plugin(SIOFxFixture COMPANY_NAME "SIOFx Tests" PRODUCT_NAME "SIOFx Test Effect"
        BUNDLE_ID org.siofx.test-effect
        PLUGIN_MANUFACTURER_CODE SioF PLUGIN_CODE SiFx FORMATS VST3 VST3_CATEGORIES Fx)
    target_sources(SIOFxFixture PRIVATE tests/Fixture.cpp)
    target_compile_definitions(SIOFxFixture PRIVATE JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(SIOFxFixture PRIVATE juce::juce_audio_processors)
    target_sources(SIOFx PRIVATE tests/AllocationCounter.cpp tests/Integration.cpp)
    target_compile_definitions(SIOFx PRIVATE SIOFX_INTEGRATION_TEST=1)
    add_test(NAME SIOFx.VST3 COMMAND "${CMAKE_COMMAND}"
        "-DAPP=$<TARGET_FILE:SIOFx>"
        "-DBUNDLE=$<TARGET_FILE_DIR:SIOFxFixture_VST3>/../.."
        "-DREPORT=${CMAKE_CURRENT_BINARY_DIR}/vst3-verification.txt"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/RunIntegration.cmake")
endif()

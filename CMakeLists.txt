cmake_minimum_required(VERSION 3.22)
project(TapeMachine VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(BUILD_APP "Build the JUCE app as well as the engine tests" ON)

add_library(engine STATIC src/TapeStore.cpp src/TapeMachine.cpp)
target_include_directories(engine PUBLIC src)
target_compile_options(engine PRIVATE /W4)

enable_testing()
add_executable(engine_tests tests/EngineTests.cpp)
target_link_libraries(engine_tests PRIVATE engine)
foreach(t sync latency_zero punch multitrack submix tail reopen restore wind reel_end realtime)
    add_test(NAME ${t} COMMAND engine_tests ${t})
    set_tests_properties(${t} PROPERTIES TIMEOUT 90)
endforeach()
set_tests_properties(realtime PROPERTIES RUN_SERIAL TRUE)

if(BUILD_APP)
    # Modules only: the full JUCE setup runs an unsigned helper program (juceaide) that
    # Windows Smart App Control blocks. It only makes icons and version info.
    set(JUCE_MODULES_ONLY ON CACHE BOOL "" FORCE)
    add_subdirectory(third_party/JUCE)
    add_executable(TapeMachine WIN32 src/Main.cpp src/Panel.cpp)
    set_target_properties(TapeMachine PROPERTIES OUTPUT_NAME "Tape Machine")
    target_compile_definitions(TapeMachine PRIVATE
        JUCE_STANDALONE_APPLICATION=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        JUCE_ASIO=1 JUCE_WASAPI=1 JUCE_DIRECTSOUND=0 NOMINMAX)
    target_link_libraries(TapeMachine
        PRIVATE engine juce::juce_audio_utils juce::juce_gui_extra
                juce::juce_recommended_config_flags)
endif()

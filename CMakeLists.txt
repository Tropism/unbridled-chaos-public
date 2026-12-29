cmake_minimum_required(VERSION 3.20)
cmake_policy(SET CMP0091 NEW)  # lets CMAKE_MSVC_RUNTIME_LIBRARY pick the static runtime

project(UnbridledChaos LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Static C++ runtime: UnbridledChaos.exe runs without the Visual C++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Compiler processes per project. build.ps1 builds two projects at a time, so 4 keeps a build to 8 threads.
set(UC_COMPILE_JOBS 4 CACHE STRING "Compiler processes per project (/MP)")
# /cgthreads1: one code-generation thread per compiler (the default is four), so the count above is the whole story.
set(UC_THREAD_OPTIONS /MP${UC_COMPILE_JOBS} /cgthreads1)

set(UC_SRC ${CMAKE_SOURCE_DIR}/src)

# A warning in our own code stops the build: that is how the code is kept clean while it is
# worked on. Someone who only wants the program built (build.ps1 -AppOnly, which is what
# "Build and run.cmd" does) has it OFF: a compiler newer than any this was written with may
# warn about something new, and that should not be their problem.
option(UC_WARNINGS_AS_ERRORS "A warning in the project's own code fails the build" ON)

# Our own code: strict warnings, and a warning fails the build.
function(uc_target_defaults target)
    target_compile_definitions(${target} PRIVATE
        UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00
        $<$<CONFIG:Debug>:UC_DEBUG>)
    # (For C++ only: under some generators a target's options also reach the resource compiler, which knows none of these.)
    target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/W4;/permissive-;/utf-8;${UC_THREAD_OPTIONS}>")
    if(UC_WARNINGS_AS_ERRORS)
        target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/WX>")
    endif()
endfunction()

# Shaders are compiled at runtime (so they can reload live); listing them only shows them in the IDE.
function(uc_mark_shaders)
    foreach(file ${ARGN})
        if(file MATCHES "\\.hlsli?$")
            set_source_files_properties(${file} PROPERTIES HEADER_FILE_ONLY TRUE)
        endif()
    endforeach()
endfunction()

# ---- Third party -----------------------------------------------------------------------------------

set(IMGUI_DIR ${CMAKE_SOURCE_DIR}/third_party/imgui)
add_library(uc_imgui STATIC
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_win32.cpp
    ${IMGUI_DIR}/backends/imgui_impl_dx11.cpp)
target_include_directories(uc_imgui PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)
target_compile_options(uc_imgui PRIVATE /W3 /utf-8 ${UC_THREAD_OPTIONS})

# ---- Core: window, input, Direct3D, shaders, files, logging ------------------------------------------
# Each layer's public headers sit in its own include folder, and a target is only given the include
# folders of the layers below it. That is what makes a forbidden #include fail to compile.

file(GLOB_RECURSE UC_CORE_SOURCES CONFIGURE_DEPENDS ${UC_SRC}/core/*.cpp ${UC_SRC}/core/*.h)
add_library(uc_core STATIC ${UC_CORE_SOURCES})
target_include_directories(uc_core PUBLIC ${UC_SRC}/core/include)
target_link_libraries(uc_core PUBLIC d3d11 dxgi d3dcompiler windowscodecs ole32 shell32 mfplat mfreadwrite mfuuid delayimp)
# Media Foundation (for saving videos) is looked for when a video is first begun, not when the
# program starts: the "N" editions of Windows come without it, and there the program must still
# start and do everything else (VideoWriter::begin asks first, and says so in plain words).
target_link_options(uc_core INTERFACE /DELAYLOAD:mfplat.dll /DELAYLOAD:mfreadwrite.dll)
uc_target_defaults(uc_core)

# ---- Kit: what every module shares -------------------------------------------------------------------

file(GLOB_RECURSE UC_KIT_SOURCES CONFIGURE_DEPENDS ${UC_SRC}/kit/*.cpp ${UC_SRC}/kit/*.h ${UC_SRC}/kit/*.hlsl ${UC_SRC}/kit/*.hlsli)
uc_mark_shaders(${UC_KIT_SOURCES})
add_library(uc_kit STATIC ${UC_KIT_SOURCES})
target_include_directories(uc_kit PUBLIC ${UC_SRC}/kit/include)
target_link_libraries(uc_kit PUBLIC uc_core)
uc_target_defaults(uc_kit)

# ---- Modules: every folder in src/modules is one module ----------------------------------------------
# A module sees Kit and Core and its own folder, nothing else. Its one entry point is
#     void uc::modules::register_<folder>(uc::ModuleRegistry&);
# A folder whose name starts with "_" (the template) is compiled and tested but left out of the app.

set(UC_ALL_MODULE_TARGETS "")
set(UC_APP_MODULE_TARGETS "")
set(UC_REGISTER_DECLARATIONS "")
set(UC_REGISTER_CALLS "")
file(GLOB UC_MODULE_DIRS LIST_DIRECTORIES true CONFIGURE_DEPENDS ${UC_SRC}/modules/*)
foreach(dir ${UC_MODULE_DIRS})
    if(NOT IS_DIRECTORY ${dir})
        continue()
    endif()
    get_filename_component(folder ${dir} NAME)
    # The folder's name becomes part of a C++ function name (register_<name>), so it has to be one.
    if(NOT folder MATCHES "^_?[a-z][a-z0-9_]*$")
        message(FATAL_ERROR "src/modules/${folder}: a module folder's name must be lower-case letters, digits and "
                            "underscores, starting with a letter (a leading \"_\" keeps it out of the app).")
    endif()
    string(REGEX REPLACE "^_" "" id ${folder})
    set(target uc_mod_${id})
    if(TARGET ${target})
        message(FATAL_ERROR "src/modules/${folder}: there is already a module called \"${id}\" "
                            "(\"${id}\" and \"_${id}\" cannot both exist).")
    endif()
    file(GLOB_RECURSE sources CONFIGURE_DEPENDS ${dir}/*.cpp ${dir}/*.h ${dir}/*.hlsl ${dir}/*.hlsli)
    set(has_cpp FALSE)
    foreach(source ${sources})
        if(source MATCHES "\\.cpp$")
            set(has_cpp TRUE)
        endif()
    endforeach()
    if(NOT has_cpp)
        message(FATAL_ERROR "src/modules/${folder}: a module needs at least one .cpp file, the one that defines "
                            "uc::modules::register_${id} (see src/modules/_template). Delete the folder if it is not a module.")
    endif()
    uc_mark_shaders(${sources})
    add_library(${target} STATIC ${sources})
    target_include_directories(${target} PRIVATE ${dir})
    target_link_libraries(${target} PUBLIC uc_kit)
    uc_target_defaults(${target})
    list(APPEND UC_ALL_MODULE_TARGETS ${target})
    if(NOT folder MATCHES "^_")
        list(APPEND UC_APP_MODULE_TARGETS ${target})
        string(APPEND UC_REGISTER_DECLARATIONS "void register_${id}(ModuleRegistry& registry);\n")
        string(APPEND UC_REGISTER_CALLS "    modules::register_${id}(registry);\n")
    endif()
endforeach()

# The list of modules in the app, written out as code (so no module can be dropped by the linker).
set(UC_REGISTER_FILE ${CMAKE_BINARY_DIR}/generated/RegisterModules.cpp)
file(CONFIGURE OUTPUT ${UC_REGISTER_FILE} CONTENT
"// Generated by CMakeLists.txt from the folders in src/modules. Do not edit.
#include \"kit/Module.h\"

namespace uc::modules {
@UC_REGISTER_DECLARATIONS@}  // namespace uc::modules

namespace uc {
void registerAllModules(ModuleRegistry& registry) {
    (void)registry;
@UC_REGISTER_CALLS@}
}  // namespace uc
" @ONLY)

# ---- Shell: the app itself ---------------------------------------------------------------------------

# Everything but main.cpp is a library, so the tests can reach the shell's own logic (bookmarks, how
# the panels fade). The shell is the only layer that uses Dear ImGui.
file(GLOB_RECURSE UC_SHELL_SOURCES CONFIGURE_DEPENDS ${UC_SRC}/shell/*.cpp ${UC_SRC}/shell/*.h ${UC_SRC}/shell/*.hlsl)
list(FILTER UC_SHELL_SOURCES EXCLUDE REGEX "/shell/main\\.cpp$")
uc_mark_shaders(${UC_SHELL_SOURCES})
add_library(uc_shell STATIC ${UC_SHELL_SOURCES})
target_include_directories(uc_shell PUBLIC ${UC_SRC}/shell)
target_link_libraries(uc_shell PUBLIC uc_kit uc_imgui)
uc_target_defaults(uc_shell)

# (app.rc: the icon and the version Windows shows for the file.)
add_executable(UnbridledChaos WIN32 ${UC_SRC}/shell/main.cpp ${UC_SRC}/shell/app.rc ${UC_REGISTER_FILE})
set_source_files_properties(${UC_SRC}/shell/app.rc PROPERTIES OBJECT_DEPENDS "${UC_SRC}/shell/app.ico;${UC_SRC}/core/include/core/Version.h")
target_link_libraries(UnbridledChaos PRIVATE uc_shell ${UC_APP_MODULE_TARGETS})
uc_target_defaults(UnbridledChaos)
set_property(DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT UnbridledChaos)

# ---- Tests -------------------------------------------------------------------------------------------

enable_testing()
file(GLOB_RECURSE UC_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/*.cpp ${CMAKE_SOURCE_DIR}/tests/*.h)
add_executable(uc_tests ${UC_TEST_SOURCES} ${UC_REGISTER_FILE})
# Tests are the one place allowed to look inside a module ("mandelbrot/Formula.h") and at the shell.
target_include_directories(uc_tests PRIVATE ${CMAKE_SOURCE_DIR}/third_party/doctest ${UC_SRC}/modules)
target_link_libraries(uc_tests PRIVATE uc_shell ${UC_ALL_MODULE_TARGETS})
uc_target_defaults(uc_tests)

add_test(NAME unit COMMAND uc_tests)
# (The tests run several at once, on eight threads in all: each is told how many its sums on the
# processor may take.)
set_tests_properties(unit PROPERTIES ENVIRONMENT "UC_PROCESSOR_THREADS=3")
# Every test over again with the graphics made out to lack double precision: the processor then
# does those sums, and must come to the same answers, and nothing may ask the graphics for what
# they lack.
add_test(NAME unit-without-doubles COMMAND uc_tests)
set_tests_properties(unit-without-doubles PROPERTIES ENVIRONMENT "UC_PRETEND=no-doubles;UC_PROCESSOR_THREADS=3")
add_test(NAME layering COMMAND ${CMAKE_COMMAND} -DUC_SRC=${UC_SRC} -P ${CMAKE_SOURCE_DIR}/tools/check_layers.cmake)
# Draws the scenes in tests/reference and compares each with its saved picture.
add_test(NAME pictures COMMAND ${CMAKE_COMMAND} -DUC_EXE=$<TARGET_FILE:UnbridledChaos> -DUC_REFERENCE=${CMAKE_SOURCE_DIR}/tests/reference
                               -DUC_OUT=${CMAKE_BINARY_DIR}/reference-out -P ${CMAKE_SOURCE_DIR}/tools/check_reference.cmake)

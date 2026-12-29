# Draws every scene in tests/reference/ and compares it with the picture saved beside it, so a change
# in how anything looks is noticed. A scene is `name.json`; its picture is `name.png`.
#
#   cmake -DUC_EXE=<UnbridledChaos.exe> -DUC_REFERENCE=<tests/reference> -DUC_OUT=<folder for new pictures>
#         [-DUC_UPDATE=1] -P tools/check_reference.cmake
#
# With UC_UPDATE=1 nothing is compared: the saved pictures are replaced by new ones. Do that only after
# looking at the new pictures and deciding the change is wanted (.\build.ps1 -UpdateReference).

if(NOT UC_EXE OR NOT UC_REFERENCE OR NOT UC_OUT)
    message(FATAL_ERROR "pass -DUC_EXE=, -DUC_REFERENCE= and -DUC_OUT=")
endif()

# Small enough to keep the saved pictures light, large enough to show fine detail going wrong.
set(size 640x360)
# The average difference allowed per colour channel, out of 255. The same graphics card gives the same
# picture exactly (a difference of 0), so this is as tight as it can usefully be: a few dozen changed
# pixels out of 230,000 are enough to fail. A different graphics card, or a new driver, may round
# differently along the set's edge; then look at the pictures and, if they are right, save them afresh
# (.\build.ps1 -UpdateReference).
set(tolerance 0.002)

# The saved pictures are the usual graphics card's. Asked to draw on another (UC_ADAPTER, for trying
# one out), this must never replace them with that one's: the next plain run would then fail.
if(UC_UPDATE AND NOT "$ENV{UC_ADAPTER}" STREQUAL "")
    message(FATAL_ERROR "UC_ADAPTER is set to \"$ENV{UC_ADAPTER}\": the saved pictures are not replaced "
                        "by another adapter's. Clear it first.")
endif()

file(GLOB scenes ${UC_REFERENCE}/*.json)
if(NOT scenes)
    message(FATAL_ERROR "no scenes in ${UC_REFERENCE}")
endif()
file(MAKE_DIRECTORY ${UC_OUT})

set(problems "")
foreach(scene ${scenes})
    get_filename_component(name ${scene} NAME_WE)
    set(saved ${UC_REFERENCE}/${name}.png)
    # Always drawn into the output folder first, so a picture that fails to draw never replaces a saved one.
    set(drawn ${UC_OUT}/${name}.png)
    file(REMOVE ${drawn})

    execute_process(COMMAND ${UC_EXE} --render ${scene} --out ${drawn} --size ${size} --log ${UC_OUT}/${name}-render.log
                    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
    string(STRIP "${output}" output)
    if(NOT result EQUAL 0)
        string(APPEND problems "  ${name}: could not be drawn (exit ${result}): ${output}\n")
        continue()
    endif()
    if(UC_UPDATE)
        configure_file(${drawn} ${saved} COPYONLY)
        message(STATUS "${name}: saved picture replaced")
        continue()
    endif()
    if(NOT EXISTS ${saved})
        string(APPEND problems "  ${name}: there is no saved picture to compare with (${saved})\n")
        continue()
    endif()

    execute_process(COMMAND ${UC_EXE} --compare ${saved} --with ${drawn} --tolerance ${tolerance} --log ${UC_OUT}/${name}-compare.log
                    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
    string(STRIP "${output}" output)
    message(STATUS "${name}: ${output}")
    if(NOT result EQUAL 0)
        string(APPEND problems "  ${name}: ${output}\n      saved: ${saved}\n      now:   ${drawn}\n")
    endif()
endforeach()

if(problems)
    message(FATAL_ERROR "Pictures that no longer match:\n${problems}"
                        "Look at the two pictures. If the change is wanted, replace the saved ones: .\\build.ps1 -UpdateReference")
endif()

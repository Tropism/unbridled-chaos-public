# Fails if any file under src/ reaches out of its own folder with a "../" include, in either the
# "quoted" or the <angled> form.
# The build already stops a module from including another layer by name (it is never given that layer's
# include folder); a relative path is the way round that, so it is banned outright.
#   cmake -DUC_SRC=<path to src> -P tools/check_layers.cmake

if(NOT UC_SRC)
    message(FATAL_ERROR "pass -DUC_SRC=<path to src>")
endif()

# Every file, whatever its extension: an include hidden in a .inl or .hpp counts too.
file(GLOB_RECURSE files ${UC_SRC}/*)
set(problems "")
foreach(file ${files})
    file(STRINGS ${file} lines REGEX "^[ \t]*#[ \t]*include[ \t]*[\"<][^\">]*\\.\\.[/\\\\]")
    foreach(line ${lines})
        file(RELATIVE_PATH shown ${UC_SRC} ${file})
        string(APPEND problems "  src/${shown}: ${line}\n")
    endforeach()
endforeach()

if(problems)
    message(FATAL_ERROR "Includes that climb out of their folder (see docs/ARCHITECTURE.md, \"The layer rule\"):\n${problems}")
endif()
list(LENGTH files count)
message(STATUS "layering: ${count} files checked, no \"../\" includes")

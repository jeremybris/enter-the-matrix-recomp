# LOCAL (ETM): the version script of the Linux game code library, from the executable it is for: the recompiled functions
# the executable has its own version of stay open to it (a strong T, where x86_stubs.cpp's are a weak W), with the
# library's tables; everything else is the library's own.
execute_process(COMMAND ${NM} -D --defined-only ${EXE} OUTPUT_VARIABLE symbols COMMAND_ERROR_IS_FATAL ANY)
file(STRINGS ${LIST} names REGEX "^    [A-Za-z0-9_]+;$")
string(REGEX MATCHALL " T [A-Za-z0-9_]+" own "${symbols}")
list(TRANSFORM own REPLACE "^ T (.*)$" "    \\1")
list(TRANSFORM names REPLACE ";" "")
set(overrides)
foreach(name ${own})
    # the hooks (_Z...) are in the list too, but only the executable has them
    if(name IN_LIST names AND NOT name MATCHES "^ *_Z")
        string(APPEND overrides "${name}\;\n")
    endif()
endforeach()
string(REPLACE "\\;" ";" overrides "${overrides}")
file(CONFIGURE OUTPUT ${OUT} CONTENT "{\nglobal:\n    X86*;\n${overrides}local:\n    *;\n};\n" @ONLY)

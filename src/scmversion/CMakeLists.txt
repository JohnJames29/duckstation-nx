# _scmversion.cpp is a dummy file that will never be created, so the command will always be run
if(NINTENDO_SWITCH)
  # Recheck Git metadata on every build; the script only rewrites on change.
  # PRE_BUILD with OUTPUT is ignored by Ninja and left stale revision strings.
  add_custom_target(update_switch_scmversion
    COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/gen_scmversion.sh"
    BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/scmversion.cpp"
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    VERBATIM)
elseif(CMAKE_HOST_SYSTEM MATCHES "Windows")
  add_custom_command(OUTPUT scmversion.cpp _scmversion.cpp
                     COMMAND cmd /k "${CMAKE_CURRENT_SOURCE_DIR}/gen_scmversion.bat"
                     WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
else()
  add_custom_command(OUTPUT scmversion.cpp PRE_BUILD
                     COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/gen_scmversion.sh")
endif()

add_library(scmversion
  scmversion.cpp
  scmversion.h
)
if(NINTENDO_SWITCH)
  add_dependencies(scmversion update_switch_scmversion)
endif()


# HOME loader and installer adapted from NetherSX2_nx; see LICENSE.
add_library(switch_forwarder STATIC forwarder.cpp)
target_include_directories(switch_forwarder PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(switch_forwarder PRIVATE "${CMAKE_SOURCE_DIR}/src")
# The imported installer uses exceptions for transactional allocation failures.
target_compile_options(switch_forwarder PRIVATE -fexceptions)
target_link_libraries(switch_forwarder PRIVATE util nx)

add_executable(duckstation-home-loader fwd/main.c fwd/trampoline.s)
target_compile_definitions(duckstation-home-loader PRIVATE VERSION="1.0.0")
target_link_options(duckstation-home-loader PRIVATE -Wl,--wrap,exit)
target_link_libraries(duckstation-home-loader PRIVATE nx)
set(FWD_ASSETS "${CMAKE_BINARY_DIR}/romfs/fwd")
file(MAKE_DIRECTORY "${FWD_ASSETS}")
add_custom_command(OUTPUT "${FWD_ASSETS}/hbl.nso"
  COMMAND "${NX_ELF2NSO_EXE}" "$<TARGET_FILE:duckstation-home-loader>" "${FWD_ASSETS}/hbl.nso"
  DEPENDS duckstation-home-loader VERBATIM)
add_custom_command(OUTPUT "${FWD_ASSETS}/hbl.npdm"
  COMMAND "${NX_NPDMTOOL_EXE}" "${CMAKE_CURRENT_SOURCE_DIR}/fwd/hbl.json" "${FWD_ASSETS}/hbl.npdm"
  DEPENDS fwd/hbl.json VERBATIM)
add_custom_command(OUTPUT "${FWD_ASSETS}/default.nacp"
  COMMAND "${NX_NACPTOOL_EXE}" --create DuckStation "DuckStation contributors" "1.0.0" "${FWD_ASSETS}/default.nacp"
  VERBATIM)
add_custom_target(switch_forwarder_assets DEPENDS "${FWD_ASSETS}/hbl.nso"
  "${FWD_ASSETS}/hbl.npdm" "${FWD_ASSETS}/default.nacp")

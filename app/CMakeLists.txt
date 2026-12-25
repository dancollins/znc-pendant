cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(znc_pendant)

target_include_directories(app PRIVATE src)

target_sources(app PRIVATE
  src/main.c
  src/fw_id.c
  src/screen.c
  src/bus/bus.c
  src/comms/comms.c
  src/comms/host_sim.c
  src/comms/wire.c
  src/input/input.c
  src/ui/format.c
  src/ui/panel.c
  src/ui/popup.c
  src/ui/sheet.c
  src/ui/sleep.c
  src/ui/strip.c
  src/ui/top_bar.c
  src/ui/ui.c
  src/ui/widgets.c
  src/ui/pages/jog.c
  src/ui/pages/menu.c
  src/ui/pages/program.c
  src/ui/pages/probe_op.c
  src/ui/pages/probe_grid.c
  src/ui/pages/probe_setup.c
  src/ui/pages/zero.c
  src/ui/pages/settings.c
  src/ui/pages/spindle.c
  src/ui/symbols/axis_stripe.c
  src/ui/symbols/battery.c
  src/ui/symbols/draw.c
  src/ui/symbols/icons.c
  src/ui/symbols/key_arrow.c
  src/ui/symbols/probe_view.c
  src/ui/symbols/probe_plan.c
)
target_sources_ifdef(CONFIG_APP_LINK_UART app PRIVATE src/comms/link_uart.c)
target_sources_ifdef(CONFIG_APP_TOUCH_RAW app PRIVATE src/input/touch_raw.c)
target_sources_ifdef(CONFIG_APP_SCREENSHOTS app PRIVATE src/ui/screenshots.c)

include(src/ui/fonts/fonts.cmake)

set(git_version_h ${CMAKE_CURRENT_BINARY_DIR}/generated/git_version.h)
add_custom_target(git_version
  COMMAND ${CMAKE_COMMAND}
    -DSRC=${CMAKE_CURRENT_SOURCE_DIR}
    -DOUT=${git_version_h}
    -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/git_version.cmake
  BYPRODUCTS ${git_version_h}
)
add_dependencies(app git_version)

set(protocol_def_h ${CMAKE_CURRENT_BINARY_DIR}/generated/protocol_def.h)
add_custom_target(protocol_def
  COMMAND ${PYTHON_EXECUTABLE}
    ${CMAKE_CURRENT_SOURCE_DIR}/../scripts/gen_protocol.py
    ${protocol_def_h}
  BYPRODUCTS ${protocol_def_h}
)
add_dependencies(app protocol_def)
target_include_directories(app PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)

if(CONFIG_SOC_ESP32)
  zephyr_linker_sources(SECTIONS fw_id.ld)
  zephyr_ld_options(-Wl,--undefined=fw_id)

  set(image_script ${CMAKE_CURRENT_SOURCE_DIR}/../scripts/image.py)
  set(image_bin ${CMAKE_BINARY_DIR}/zephyr/znc-pendant.bin)
  add_custom_command(
    OUTPUT ${image_bin}
    COMMAND ${PYTHON_EXECUTABLE} ${image_script}
      ${CMAKE_BINARY_DIR}/zephyr/${KERNEL_BIN_NAME} ${image_bin}
    DEPENDS ${logical_target_for_zephyr_elf} ${image_script}
  )
  add_custom_target(image ALL DEPENDS ${image_bin})
endif()

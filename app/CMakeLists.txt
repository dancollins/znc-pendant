cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(znc_pendant)

target_include_directories(app PRIVATE src)

target_sources(app PRIVATE
  src/main.c
  src/bus/bus.c
  src/comms/comms.c
  src/comms/host_sim.c
  src/comms/wire.c
  src/input/input.c
  src/ui/format.c
  src/ui/panel.c
  src/ui/popup.c
  src/ui/sheet.c
  src/ui/strip.c
  src/ui/top_bar.c
  src/ui/ui.c
  src/ui/widgets.c
  src/ui/pages/jog.c
  src/ui/pages/menu.c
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
target_include_directories(app PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)

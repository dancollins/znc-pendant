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
  src/ui/toast.c
  src/ui/top_bar.c
  src/ui/ui.c
  src/ui/widgets.c
  src/ui/pages/jog.c
  src/ui/pages/probe.c
  src/ui/pages/setup.c
  src/ui/pages/zero.c
  src/ui/symbols/axis_stripe.c
  src/ui/symbols/battery.c
  src/ui/symbols/status_ring.c
  src/ui/symbols/stock.c
  src/ui/symbols/swatch.c
  src/ui/symbols/target_mark.c
)
target_sources_ifdef(CONFIG_APP_LINK_UART app PRIVATE src/comms/link_uart.c)
target_sources_ifdef(CONFIG_APP_TOUCH_RAW app PRIVATE src/input/touch_raw.c)
target_sources_ifdef(CONFIG_APP_SCREENSHOTS app PRIVATE src/ui/screenshots.c)

include(src/ui/fonts/fonts.cmake)

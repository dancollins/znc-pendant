cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(znc_pendant)

target_sources(app PRIVATE
  src/comms.c
  src/host_sim.c
  src/input.c
  src/main.c
  src/model.c
  src/ui.c
  src/ui_common.c
  src/ui_jog.c
  src/ui_probe.c
  src/ui_setup.c
  src/ui_zero.c
  src/wire.c
)
target_sources_ifdef(CONFIG_APP_LINK_UART app PRIVATE src/link_uart.c)
target_sources_ifdef(CONFIG_APP_TOUCH_RAW app PRIVATE src/touch_raw.c)
target_sources_ifdef(CONFIG_APP_SCREENSHOTS app PRIVATE src/screenshots.c)

set(FONT_SRC ${CMAKE_CURRENT_SOURCE_DIR}/fonts)
set(FONT_GEN ${CMAKE_CURRENT_BINARY_DIR}/fonts)
set(FONT_TOOL ${CMAKE_CURRENT_SOURCE_DIR}/../scripts/gen_font.py)
file(MAKE_DIRECTORY ${FONT_GEN})

function(znc_font name file size weight)
  set(out ${FONT_GEN}/${name}.c)
  add_custom_command(
    OUTPUT ${out}
    COMMAND ${Python3_EXECUTABLE} ${FONT_TOOL}
      --font ${FONT_SRC}/${file} --size ${size} --weight ${weight}
      --name ${name} --out ${out}
    DEPENDS ${FONT_SRC}/${file} ${FONT_TOOL}
  )
  target_sources(app PRIVATE ${out})
endfunction()

znc_font(font_sans_16 NotoSans-wght.ttf 16 600)
znc_font(font_sans_20 NotoSans-wght.ttf 20 700)
znc_font(font_mono_28 NotoSansMono-wght.ttf 28 600)

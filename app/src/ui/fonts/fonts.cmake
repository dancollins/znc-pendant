set(FONT_SRC ${CMAKE_CURRENT_LIST_DIR})
set(FONT_GEN ${CMAKE_CURRENT_BINARY_DIR}/fonts)
set(FONT_TOOL ${CMAKE_CURRENT_LIST_DIR}/../../../../scripts/gen_font.py)
file(MAKE_DIRECTORY ${FONT_GEN})

function(znc_font name file size weight features)
  set(out ${FONT_GEN}/${name}.c)
  add_custom_command(
    OUTPUT ${out}
    COMMAND ${Python3_EXECUTABLE} ${FONT_TOOL}
      --font ${FONT_SRC}/${file} --size ${size} --weight ${weight}
      --name ${name} --out ${out} --features=${features}
    DEPENDS ${FONT_SRC}/${file} ${FONT_TOOL}
  )
  target_sources(app PRIVATE ${out})
endfunction()

znc_font(font_sans_14 NotoSans-wght.ttf 14 600 pnum)
znc_font(font_sans_16 NotoSans-wght.ttf 16 600 pnum)
znc_font(font_sans_20 NotoSans-wght.ttf 20 700 pnum)
znc_font(font_mono_14 NotoSansMono-wght.ttf 14 600 "")
znc_font(font_mono_28 NotoSansMono-wght.ttf 28 600 "")

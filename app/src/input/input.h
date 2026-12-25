#ifndef ZNC_INPUT_H_
#define ZNC_INPUT_H_

#include <stdbool.h>
#include <stdint.h>

void input_init(void);
bool input_deadman_held(void);
bool input_button_down(void);
bool input_active(void);
void input_mute(bool muted);
int32_t input_take_wheel(int32_t* held);
void input_set_deadman(bool held);
void input_wheel(int32_t detents);

#endif

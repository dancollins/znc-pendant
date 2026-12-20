#ifndef ZNC_INPUT_H_
#define ZNC_INPUT_H_

#include <stdbool.h>
#include <stdint.h>

void input_init(void);
bool input_deadman_held(void);
int32_t input_take_wheel(void);
bool input_take_blocked(void);
void input_set_deadman(bool held);
void input_wheel(int32_t detents);

#endif

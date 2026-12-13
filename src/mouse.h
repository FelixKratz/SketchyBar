#pragma once
#include "event.h"

void mouse_begin(void);
void mouse_scroll_env_vars(struct env_vars* env_vars, int delta, uint32_t modifier, bool continuous);

#pragma once
#include "profile.h"

bool network_start(void);
void network_sample(sample_t sample, uint32_t rx_bytes);

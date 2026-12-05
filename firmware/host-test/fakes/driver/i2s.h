#pragma once
#include <stddef.h>

using i2s_port_t = int;
constexpr i2s_port_t I2S_NUM_0 = 0;
constexpr int ESP_OK = 0;

inline unsigned pdMS_TO_TICKS(unsigned ms) { return ms; }
int i2s_read(i2s_port_t, void *data, size_t size, size_t *received, unsigned);
int i2s_write(i2s_port_t, const void *data, size_t size, size_t *written, unsigned);
int i2s_zero_dma_buffer(i2s_port_t);

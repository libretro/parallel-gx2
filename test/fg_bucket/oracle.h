// Flat calls into the old foreground bucket (oracle_wrap.cpp) for
// fg_test.cpp
#pragma once
#include <stdint.h>

void oracle_set(uint8_t* base, uint32_t bucket);
// an area's offset in the bucket, 0xFFFFFFFF for none
uint32_t oracle_area(uint32_t id);
void oracle_init();
void oracle_clear();
uint32_t oracle_size();
bool oracle_append(const uint8_t* data, int32_t len);
bool oracle_resize(int32_t len);

#pragma once
#include <stdint.h>
struct tSample;
void Re3SampleBankLoad(tSample* samples);
uintptr_t Re3SampleBankAddress(uint32_t sample) noexcept;
void Re3SampleBankRelease();

#pragma once
#include <stddef.h>
#include <stdint.h>

size_t decodeVoiceResponse(const uint8_t* json, size_t length,
                           uint8_t* pcm, size_t capacity, const char*& error);

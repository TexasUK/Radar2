#pragma once
#include <stdint.h>

// Colours, 0xRRGGBB
static constexpr uint32_t BG = 0x000000, RING = 0x0E5A2A, RING_TEXT = 0x3FA864,
    ARM = 0x5CFF8F, TEXT = 0xE8F5EC, DIM = 0x8AA896, PANEL = 0x0D1F15, RED = 0xFF5A4F,
    LOW_AC = 0xFFB347, MID_AC = 0xC9FF5E, HIGH_AC = 0x6FE0FF, FIELD = 0x7C93B8;

struct Box { int x, y, w, h; };

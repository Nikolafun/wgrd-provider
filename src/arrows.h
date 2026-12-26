#pragma once
#include <windows.h>
DWORD DrawArrow(DWORD manager, float x0, float y0, float x1, float y1, const BYTE* color, float size = -1); // along the ground, stays until it is erased
void EraseArrow(DWORD manager, DWORD arrow);                                             // does nothing when the arrow is gone already

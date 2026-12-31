// What drawing the UI kit on macOS adds to the shared WindowHost ABI. The windows are in Nako Platform.
#pragma once
#include "../ui_host_abi.h"

// TextRun.align backdrop polarity bits (bits 4..5; 0 = auto).
#ifndef UI_RUN_ON_LIGHT
#define UI_RUN_ON_LIGHT      0x10u
#endif
#ifndef UI_RUN_ON_DARK
#define UI_RUN_ON_DARK       0x20u
#endif

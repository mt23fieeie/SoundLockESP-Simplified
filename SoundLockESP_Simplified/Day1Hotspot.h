#pragma once

// Create Day1Hotspot.local.h beside this file for your own network.
// Keep the local file out of version control.
#if __has_include("Day1Hotspot.local.h")
#include "Day1Hotspot.local.h"
#else
static const char DAY1_SSID[] = "";
static const char DAY1_PASSWORD[] = "";
#endif

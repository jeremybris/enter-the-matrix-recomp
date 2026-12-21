// LOCAL (ETM): the three controller schemes (control_scheme.cpp)
#pragma once
#include <cstdint>

#include "core/input.h"
#include "cpu/x86_ops.h"

// control_scheme: 0 Original (the console's controls), 1 Modern 1 (right trigger fires, left stick sidesteps, right
// stick turns and looks), 2 Modern 2 (free camera and camera-relative movement, camera.cpp)
extern uint32_t etm_control_scheme;
uint32_t EtmControlScheme();  // the setting, or ETM_CONTROL_SCHEME=0..2
// Modern 2 is chosen and its free camera is on
bool EtmFreeCameraOn();
// Modern 1's buttons and sticks, on what the pad gives before the game reads it
void EtmSchemePad(int port, input::Pad& p);
// the game's pad-to-action function 0x193190 with Modern 1's sidestep laid on it; calls the original once
void EtmSchemeInput(X86Context& ctx, uint8_t* base, bool player_one);

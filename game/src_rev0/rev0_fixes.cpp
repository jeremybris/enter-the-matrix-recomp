// The first USA release only (EnterTheMatrixRev0, see CMakeLists.txt): what it does that Rev 1 does not. The addresses
// here are the first release's own, so tools/rev0/rev0_sources.cpp does not go over this file.
#include "core/log.h"
#include "cpu/x86_ops.h"
#include "kernel/kernel.h"

// 0x219D90 (cdecl, one argument): the game's call of D3DDevice_SetOverscanColor (0x302BC0), once while it starts. The
// library function writes the colour to a video encoder register (0x68084C), which this port has none of; Rev 1 never
// calls it. The picture has no overscan border here, so there is nothing to colour.
X86_FUNC(sub_00219D90) {
    static bool said = false;  // it is set again every frame in a level
    if (!said) LOGR("etm: overscan colour %06X asked for, left out (said once)", kernel::R32(ctx.esp + 4) & 0xFFFFFF);
    said = true;
    ctx.esp += 4;  // ret
}

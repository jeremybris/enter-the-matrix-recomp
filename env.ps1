# Dot-source before run.ps1:  . .\env.ps1
# The runtime switches this title needs to boot (see xboxrecomp/docs/runtime/environment-variables.md).
$env:RECOMP_PB_EXEC = '1'          # execute the GPU pushbuffer
$env:RECOMP_VBLANK = 'paced'       # 60 Hz vertical blank interrupts
$env:RECOMP_FB_WINDOW = '1'        # show the frame buffer in a window
$env:RECOMP_AC97_READY = '1'       # audio codec present, APU emulated
$env:RECOMP_WATCHDOG_SECS = '10'   # dump state when the title stops progressing
$env:RECOMP_KERNEL_LOG_BUDGET = '40'
$env:RECOMP_USB = '1'                  # emulated USB host controller (this title drives OHCI directly)
$env:RECOMP_CONTIG_AVOID_IMAGE = '1'   # keep contiguous allocations clear of the image so USB DMA resolves

# Audio: a deeper device queue (8 x 1024 samples, ~170 ms) rides out the stalls while the
# game's sound interrupt handler runs during loading. Default is 6 x 512 (64 ms).
$env:RECOMP_AUDIO_BUF_SAMPLES = '1024'
$env:RECOMP_AUDIO_BUF_COUNT = '8'

# One-CPU gate: interrupt routines never run beside other kernel-level guest code.
# Without it the game's USB driver races its own interrupt path and crashes in-game.
$env:RECOMP_DISPATCH_GATE = '1'

# Skip drawing up to 4 frames in a row when the software rasteriser falls behind 30 fps,
# so the game runs at normal speed instead of slow motion. 0 = draw every frame.
$env:RECOMP_FRAMESKIP = '4'
$env:RECOMP_GPU = '1'

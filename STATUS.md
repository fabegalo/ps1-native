# Compatibility

The initial Windows host inspection identified Stuart Little 2 (US) and Tetris Plus (US) from original Mode 2 CUE/BIN images. The second disc has 51 audio tracks and a volume descriptor spanning the disc. The inspector bounds file reads to the data track. A PS2 image with BOOT2 was rejected. No guest instructions have run.

## Next experiment

Compare static R3000A translation against small public instruction tests before adding a backend dependency. Check branch and load delays, unaligned accesses and exceptions. Then measure native coverage on two independent discs, recording unresolved dispatch and overlays. An interpreter fallback or a title-specific patch cannot establish AOT coverage.

- [PS1Recomp](https://github.com/PS1Recomp/ps1-recomp) is the first C++ code generation candidate. Its published case study uses HLE and does not establish general compatibility.
- [PSXRecomp](https://github.com/RetroPortingToolKit/psxrecomp/blob/master/docs/EXECUTION_MODEL.md) is a reference for BIOS execution, peripherals and overlays. Its third execution tier uses interpretation. Review [terms](https://github.com/RetroPortingToolKit/psxrecomp/blob/master/PERMISSIONS.md) before considering any dependency.
- [RecompOne](https://github.com/BlackLabelHQ/RecompOne) is a C# alternative. Its runtime would introduce a different host toolchain.

No third-party backend has been adopted. The planned system has one console state for original firmware, disc changes, memory cards, graphics, audio, controllers and reset. The original menu and games must execute in that state.

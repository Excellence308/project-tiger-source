# Credits and notices

d1native is licensed GPL-2.0-or-later (see `LICENSE`).

- **shadPS4** (GPL-2.0-or-later, Copyright shadPS4 Emulator Project): the idea of replacing the game's
  `mov reg, fs:[0]` thread-block reads on Windows with reads of a Win32 TLS slot through the TEB comes
  from `src/core/cpu_patches.cpp` (`RetrieveTcbPointer`) and `src/core/tls.cpp`. `src/loader.c`
  (`patch_tls_reads`) is written after it and says so. The emulator's behaviour also guided the HLE.
  The Liverpool address equations and synthetic reference fingerprints in `src/gcn_tile.c`
  and `tools/gcn_tile_test.c` follow shadPS4's `video_core/amdgpu/tiling.cpp` and
  `host_shaders/tiling.comp`.
- **emrldviii** contributed [Project Tiger #1456](https://github.com/p3n1cillin/project-tiger-source/pull/1456).
  This branch adapts its tiling code and tests, shader operations, target swizzles, texture
  invalidation, flip synchronization, roster handling and incremental build changes.
- **stb_truetype** (public domain / MIT, Sean Barrett and contributors): `third_party/stb_truetype.h`.
- **AMD FidelityFX FSR 1** (MIT, Copyright (c) 2021 Advanced Micro Devices, Inc.): the upscaling and
  sharpening algorithm in `src/fsr.c`. Permission notice: the MIT licence text, reproduced in the header
  of `src/fsr.c`: permission is granted, free of charge, to use, copy, modify, merge, publish,
  distribute, sublicense and sell the software, provided the copyright and permission notice are kept in
  all copies; the software is provided "as is", without warranty of any kind.
- **SDL3** (zlib licence), used at run time through `dlopen`/`LoadLibrary`, not shipped here.

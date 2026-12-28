# Credits and notices

d1native is licensed GPL-2.0-or-later (see `LICENSE`).

- **shadPS4** (GPL-2.0-or-later, Copyright shadPS4 Emulator Project): the idea of replacing the game's
  `mov reg, fs:[0]` thread-block reads on Windows with reads of a Win32 TLS slot through the TEB comes
  from `src/core/cpu_patches.cpp` (`RetrieveTcbPointer`) and `src/core/tls.cpp`. `src/loader.c`
  (`patch_tls_reads`) is written after it and says so. The emulator's behaviour also guided the HLE.
- **stb_truetype** (public domain / MIT, Sean Barrett and contributors): `third_party/stb_truetype.h`.
- **AMD FidelityFX FSR 1** (MIT, Copyright (c) 2021 Advanced Micro Devices, Inc.): the upscaling and
  sharpening algorithm in `src/fsr.c`. Permission notice: the MIT licence text, reproduced in the header
  of `src/fsr.c`: permission is granted, free of charge, to use, copy, modify, merge, publish,
  distribute, sublicense and sell the software, provided the copyright and permission notice are kept in
  all copies; the software is provided "as is", without warranty of any kind.
- **RubiconVR** (MIT, Copyright (c) 2026 endynamoo): the way the buttons of other controllers are drawn in `src/d1padart.h`, from its
  `src/ui/ButtonArt.h`. The copyright and permission notice are in that file.
- **SDL3** (zlib licence), used at run time through `dlopen`/`LoadLibrary`, not shipped here.

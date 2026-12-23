# Add a native regression test

Choose one observable contract and test it through the smallest real production function that owns it. Use made-up input and keep the separate game launch out of the test.

**Example: absent frame cap is not an explicit Max.** The [display-cap test](../../native/tools/display_cap_test.c) calls the real [settings implementation](../../native/src/settings.c). An empty settings directory must load the default, `-1`. It then writes and reloads 240, 0 (Max) and 60. Merely checking the values in memory would miss a save/load regression.

From the repo root on Linux or WSL, with a C compiler available:

```sh
work=$(mktemp -d)
mkdir "$work/user"
cc -O2 -UNDEBUG native/tools/display_cap_test.c native/src/settings.c -o "$work/display-cap"
env -i "$work/display-cap" "$work/user"
```

Expect `display_cap_test: PASS`. Use a **fresh** temporary directory each time; the test intentionally saves a settings file there. Never point it at a real settings folder. The temporary directory can be removed after inspection.

For a new case, put a focused `*_test.c` in `native/tools`. Link the production implementation, supply only the external hooks it actually needs, and keep assertions enabled. Include a positive case and the nearby value that used to be confused with it. Register the binary and its invocation in the `check-interp` target of [native/Makefile](../../native/Makefile); run `make -C native check-interp` on the supported build host. Keep `env -i` for the display-cap case so inherited overrides cannot mask the defaults; list the compiler, arguments and target platform in your handoff.

Before calling the test useful, break the production behavior in a disposable copy. In this example, make the no-saved-cap path return 0 instead of -1, rebuild against that copy, and rerun with a different empty directory. The first load assertion must fail. Restore the real source and confirm it passes. This proves the setting round trip, not that a monitor actually rendered at that rate.

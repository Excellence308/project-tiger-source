# Test without the game

Use `./tiger.ps1 test release` for the rolling planner's unit tests, `test scripts` for activity-table tests, and `test cli` for the dispatcher fixtures. These are focused Python suites, not the Rust workspace or a mission playtest. The wrapper does not pass private D1 environment values into the tests. Optional checks can skip, so a successful exit is not a count of passing checks. To inspect failures locally, use unittest discovery with the corresponding file in [the dispatcher](../../tools/tiger_dev.py).

Recordings of real runs guard against faults coming back: after a change to a mission or the script host, run
`node tools/script-host/tools/recordings.mjs all <folder>` ([how](../../tools/script-host/README.md#recordings-d1_scripts_recordfolder-off-when-unset-on-on-our-servers)).
They are private, so the public checks skip them. To run them in CI, a runner of our own needs the recordings in `D1_RECORDINGS_DIR`, the content
export in `D1_BUNDLES_DIR` and a built BullShcript, only for branches of this repository (never for forks), and may print no more than the file's name and the verdict.

For the separate Node mission suite use `./tiger.ps1 check --scripts` in a prepared checkout. Neither a Python test, an assisted replay nor a green build establishes that a human played a mission through.

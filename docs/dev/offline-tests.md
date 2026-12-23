# Test without the game

Use `./tiger.ps1 test release` for the rolling planner's unit tests, `test scripts` for activity-table tests, and `test cli` for the dispatcher fixtures. These are focused Python suites, not the Rust workspace or a mission playtest. The wrapper does not pass private D1 environment values into the tests. Optional checks can skip, so a successful exit is not a count of passing checks. To inspect failures locally, use unittest discovery with the corresponding file in [the dispatcher](../../tools/tiger_dev.py).

For the separate Node mission suite use `./tiger.ps1 check --scripts` in a prepared checkout. Neither a Python test, an assisted replay nor a green build establishes that a human played a mission through.

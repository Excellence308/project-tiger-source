# Add a setting

Start with the actual environment reader. Make missing or invalid values leave the old behavior in place. Test unset, enabled and invalid input. A profile assignment is not evidence a consumer reads it.

For a server setting, record its documented enable value in the full-game profile and the comparison value in baseline. An empty assignment unsets a variable; do not assume that is equivalent to zero. Both profiles inherit lab-base. Check the [profile test](../../tests/test_full_game_profile.py) and [profile format](../../ps4/profiles/lab-base.env).

Use `./tiger.ps1 knobs` to list settings found in committed profiles and supported literal readers at HEAD. `./tiger.ps1 knobs D1_STORE` shows each committed profile's declared assignment (including inherited values) and nearby comment. A prefixed question mark means the assignment applies only if the target supports it. The command also lists repository-relative reader matches. It does not read your process environment. A helper that receives a variable name dynamically, or a reader in the separate emulator fork, may not appear in this index. A missing reader is not proof a setting is unused.

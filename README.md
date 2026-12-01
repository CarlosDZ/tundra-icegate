# tundra-icegate

The login and the lock of Tundra OS. A daemon, as root, checks the password
with PAM and starts the session; a screen, without privileges, draws the login
and the lock in tundra-borealis.

| Part | Runs as | Does |
|------|---------|------|
| `tundra-icegate` | root | Checks passwords and starts sessions; speaks only through its socket |
| `/usr/libexec/tundra-icegate/screen login` | The system user `tundra-icegate` | Draws the login in borealis's entry mode |
| `/usr/libexec/tundra-icegate/screen lock` | The user of the session | Draws the lock, launched by borealis |

## Exit status

`0` on success, `1` when it cannot run and `2` on invalid usage.

## Tests

`make check-unit` builds and runs the unit tests with ASan and UBSan.
`make check` adds the tests of the built programs.


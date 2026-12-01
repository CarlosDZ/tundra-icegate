# tundra-icegate

The login and the lock of Tundra OS. A daemon, as root, checks the password
with PAM and starts the session; a screen, without privileges, draws the login
and the lock in tundra-borealis.

| Part | Runs as | Does |
|------|---------|------|
| `tundra-icegate` | root | Checks passwords and starts sessions; speaks only through its socket |
| `/usr/libexec/tundra-icegate/screen login` | The system user `tundra-icegate` | Draws the login in borealis's entry mode |
| `/usr/libexec/tundra-icegate/screen lock` | The user of the session | Draws the lock, launched by borealis |

## The screen

The theme's background and the password field, with the user above it: at
login, the last one who came in; at the lock, the user of the session. Only
people log in: users from uid 1000 with a shell of `/etc/shells`, never root
nor the users of the system. The keyboard layout is `XKB_DEFAULT_LAYOUT` of
`/etc/environment`, at login too. Between one screen and the next, tty1 shows
only the theme's background.

| Key | Does |
|-----|------|
| Enter | Sends the password |
| Tab | At login, types the name of another user in place of the name |
| Esc | Clears the password, or goes back to the last user |
| Ctrl + U | Clears what is being typed |

After a wrong password the next try waits: none after the first, 2 s after
the next three, then 20 s each. The account is never locked.

## Socket

`/run/tundra-icegate/icegate.sock`, a line each way. The login screen, as
`tundra-icegate`, may ask `USER` and `LOGIN name password`; a session only
`UNLOCK password`, for its own user. The password goes with `%XX` for all but
letters and digits. Answers: `USER name`, `OK`, `FAIL seconds`, `WAIT seconds`,
`DENIED` and `BAD`.

## Install

| File | What |
|------|------|
| `/usr/lib/systemd/system/tundra-icegate.service` | On tty1 instead of its text login; the other consoles keep theirs |
| `/etc/pam.d/tundra-icegate` | The sessions of people, as `system-local-login` |
| `/etc/pam.d/tundra-icegate-greeter` | The session of the login screen: no password, a logind session |
| `/usr/lib/sysusers.d/tundra-icegate.conf` | The system user `tundra-icegate`, made when the package is installed |
| `/var/lib/tundra-icegate/last` | The last user who came in |

`systemctl enable tundra-icegate` puts it on tty1 at the next boot.

## Exit status

`0` on success, `1` when it cannot run and `2` on invalid usage.

## Tests

`make check-unit` builds and runs the unit tests with ASan and UBSan.
`make check` adds the tests of the built programs.


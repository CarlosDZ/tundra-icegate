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

The same at login and at the lock, on every screen: the user, the password, a
clock of 24 hours and the battery. At login, the user is the last one who came
in; at the lock, the user of the session. Only people log in: users from uid 1000 with a shell of `/etc/shells`, never root
nor the users of the system. The keyboard layout is `XKB_DEFAULT_LAYOUT` of
`/etc/environment`, at login too. Between one screen and the next, tty1 shows
only the theme's background.

| Key | Does |
|-----|------|
| Enter | Sends the password |
| Tab | At login, the next person, when there is more than one |
| Esc | Clears the password |
| Ctrl + U | Clears what is being typed |

After a wrong password the next try waits: none after the first, 2 s after
the next three, then 20 s each. The account is never locked.

## The design

`/etc/tundra/icegate/screen`, or `/usr/share/tundra/icegate/screen` when there
is none or it is wrong, draws the screen on a canvas of pixel art, scaled by the
largest whole number that fits and centred on the theme's `background`. Its
drawings are `.toa` files, those of `/etc/tundra/icegate/art` before those of
`/usr/share/tundra/icegate/art`:

```
canvas = 480 270
font = font

clock {
	layer = sky hour
	layer = quarter minute
	at = 240 60
	text = 240 88
}

password {
	layer = field
	at = 240 166
	text = 240 166
	note = 240 186 font-alert
}
```

| Key | Where | What |
|-----|-------|------|
| `canvas` | Top | Width and height of the canvas |
| `font` | Top, or a part | The drawing its texts are written with |
| `user`, `password`, `clock`, `battery` | Blocks | The parts; one left out is not drawn |
| `layer` | Part | A drawing, the first one at the bottom; `hour` or `minute` after it, to follow the time |
| `at` | Part | Where the centre of its drawings goes, in pixels of the canvas |
| `text` | Part | Where its text is centred: the name, the dots, the time, `80%` |
| `note` | `password` | Where the notes go, and with what font |

A layer plays the animation of its state, or shows its base without it:

| Part | States |
|------|--------|
| `user` | `one`, or `many` when Tab can change it |
| `password` | `empty`, `typing`, `checking`, `wrong` and `wait` |
| `battery` | `empty` up to 15 %, `low` to 35, `half` to 60, `high` to 85, `full`, `charging`; with no battery, the part is not drawn |
| `hour`, `minute` | `h00` to `h23`, `m00` to `m59`: the last one at or before the time, or the last of all before the first |

When the screen appears each layer plays `in` once, and when the password is
right `out`, for up to a second, before the session or the desktop. With
`ICEGATE_NOW=1` in its environment the lock comes whole at once, without
`in`: borealis asks for it when the lid closes or before sleeping. The text of
a part shows once its layers have played `in`, and goes when they start `out`,
so the screen ends on the plain background. The drawings that come with
icegate reveal themselves with a dither in `in` and undo it in `out`. A font has
an animation for each character, named as it, and `colon`, `percent`, `comma`
and `bullet` for the dots of the password. If no design can be read, a plain
field is drawn instead and the screen says why.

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


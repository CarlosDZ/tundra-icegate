#!/bin/sh
fail=0
check() {
	if "$@" >/dev/null 2>&1; then
		echo "ok - $DESC"
	else
		echo "not ok - $DESC"
		fail=1
	fi
}

WORK=$(mktemp -d /tmp/icegate-install.XXXXXX)
make -s install DESTDIR="$WORK" >/dev/null
UNIT=$WORK/usr/lib/systemd/system/tundra-icegate.service

DESC="it installs the daemon, the screen, the unit, the user and both PAM files"
check test -x "$WORK/usr/bin/tundra-icegate" -a \
	-x "$WORK/usr/libexec/tundra-icegate/screen" -a -f "$UNIT" -a \
	-f "$WORK/usr/lib/sysusers.d/tundra-icegate.conf" -a \
	-f "$WORK/etc/pam.d/tundra-icegate" -a \
	-f "$WORK/etc/pam.d/tundra-icegate-greeter"

DESC="and the design, with its drawings"
check test -f "$WORK/usr/share/tundra/icegate/screen" -a \
	-f "$WORK/usr/share/tundra/icegate/art/font.toa" -a \
	-f "$WORK/usr/share/tundra/icegate/art/field.toa"

DESC="the unit runs the installed daemon"
check grep -qx "ExecStart=/usr/bin/tundra-icegate" "$UNIT"

if command -v systemd-analyze >/dev/null; then
	sed "s|^ExecStart=.*|ExecStart=$(pwd)/tundra-icegate|" "$UNIT" \
		>"$WORK/tundra-icegate.service"
	DESC="systemd takes the unit as it is"
	check systemd-analyze verify --man=no "$WORK/tundra-icegate.service"
fi

if command -v systemd-sysusers >/dev/null; then
	DESC="and the user"
	check systemd-sysusers --dry-run "$WORK/usr/lib/sysusers.d/tundra-icegate.conf"
fi

missing=
for f in "$WORK"/etc/pam.d/*; do
	for m in $(awk '$3 ~ /\.so$/ { print $3 }' "$f"); do
		[ -e "/usr/lib/security/$m" ] || missing="$missing $m"
	done
	for i in $(awk '$2 == "include" { print $3 }' "$f"); do
		[ -e "/etc/pam.d/$i" ] || missing="$missing $i"
	done
done
DESC="every PAM module and include they name is here"
check test -z "$missing"
[ -n "$missing" ] && echo "# missing:$missing"

DESC="an installed PAM file is kept"
echo keep >"$WORK/etc/pam.d/tundra-icegate"
make -s install DESTDIR="$WORK" >/dev/null
check grep -qx keep "$WORK/etc/pam.d/tundra-icegate"

rm -rf "$WORK"
exit $fail


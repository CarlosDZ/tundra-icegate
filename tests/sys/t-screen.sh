#!/bin/sh
B=$(pwd)
BO=$BOREALIS_DEV
if [ -z "$BO" ] || [ ! -x "$BO/build/test/tundra-borealis" ]; then
	echo "# no test build of tundra-borealis; skipped"
	exit 0
fi
fail=0
check() {
	if [ "$1" = "$2" ]; then
		echo "ok - $3"
	else
		echo "not ok - $3"
		echo "# got: $1"
		echo "# want: $2"
		fail=1
	fi
}

WORK=$(mktemp -d /tmp/icegate-screen.XXXXXX)
export XDG_RUNTIME_DIR=$WORK HOME=$WORK/home XDG_CONFIG_HOME=$WORK/home/.config
export WAYLAND_DISPLAY=wayland-0 WLR_BACKENDS=headless WLR_RENDERER=pixman
export WLR_LIBINPUT_NO_DEVICES=1 ICEGATE_SOCKET=$WORK/icegate.sock
mkdir -p "$XDG_CONFIG_HOME/tundra"
printf 'ui = /usr/share/fonts/TTF/DejaVuSansMono.ttf\n' >"$XDG_CONFIG_HOME/tundra/fonts"
ASK=$BO/build/test/tools/ask
SCREEN=$B/build/test/screen

python3 - "$ICEGATE_SOCKET" "$WORK/requests" <<'EOP' &
import os, socket, sys
path, log = sys.argv[1], sys.argv[2]
s = socket.socket(socket.AF_UNIX)
s.bind(path)
s.listen(4)
answers = {"USER": "USER ana", "LOGIN ana secreto": "OK", "UNLOCK secreto": "OK"}
while True:
    c, _ = s.accept()
    line = c.makefile().readline().strip()
    open(log, "a").write(line + "\n")
    c.sendall((answers.get(line, "FAIL 0") + "\n").encode())
    c.close()
EOP
fake=$!
i=0
while [ ! -S "$ICEGATE_SOCKET" ] && [ $i -lt 50 ]; do
	i=$((i + 1))
	sleep 0.1
done

ready() {
	i=0
	while [ ! -S "$WORK/borealis-test" ] && [ $i -lt 50 ]; do
		i=$((i + 1))
		sleep 0.1
	done
	sleep 0.8
}

typed() {
	for k in "$@"; do
		"$ASK" key "$k" down >/dev/null
		"$ASK" key "$k" up >/dev/null
	done
}

login() {
	: >"$WORK/requests"
	"$BO/build/test/tundra-borealis" --entry "$SCREEN" login 2>"$WORK/login.log" &
	bo=$!
	ready
	typed 45 28
	sleep 0.3
	typed 31 18 46 19 18 20 24 28
	i=0
	while kill -0 $bo 2>/dev/null && [ $i -lt 50 ]; do
		i=$((i + 1))
		sleep 0.1
	done
	kill $bo 2>/dev/null
	wait $bo
	check "$?" "0" "$1: the login ends borealis when the password is right"
	check "$(tr '\n' '|' <"$WORK/requests")" \
		"USER|LOGIN ana x|LOGIN ana secreto|" \
		"$1: it asks for the last user, then sends what was typed"
	rm -f "$WORK/borealis-test"
}

export ICEGATE_SCREEN="$B/data/screen" ICEGATE_ART="$B/build/art"
login "the screen of the design"
check "$(grep -c 'plain screen' "$WORK/login.log")" "0" "drawn from the design"
ICEGATE_SCREEN=/nonexistent ICEGATE_ART=/nonexistent login "with no design"
check "$(grep -c 'plain screen' "$WORK/login.log")" "1" \
	"the plain screen, and it says why"

TUNDRA_BOREALIS_LOCK="$SCREEN lock" "$BO/build/test/tundra-borealis" \
	2>"$WORK/lock.log" &
bo=$!
ready
"$ASK" key 125 down >/dev/null
typed 1
"$ASK" key 125 up >/dev/null
sleep 1
check "$("$ASK" lock | head -n 1)" "lock locked=1 client=1 keyboard=1" \
	"Super + Esc locks with the screen, which has the keyboard"
typed 31 18 46 19 18 20 24 28
sleep 1
check "$("$ASK" lock | head -n 1)" "lock locked=0 client=0 keyboard=0" \
	"the right password unlocks"
check "$(tail -n 1 "$WORK/requests")" "UNLOCK secreto" "with UNLOCK"
kill $bo $fake 2>/dev/null
wait $bo 2>/dev/null
sed 's/^/# /' "$WORK/login.log" "$WORK/lock.log" | grep -v "listening on" | head -20
rm -rf "$WORK"
exit $fail


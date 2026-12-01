#!/bin/sh
B=$(pwd)
if [ -z "$IN_NS" ]; then
	IN_NS=1 exec unshare -m --propagation private sh "$0" "$@"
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

WORK=$(mktemp -d /tmp/icegate-test.XXXXXX)
chmod 755 "$WORK"
mkdir -m 777 "$WORK/out"
cp "$B/build/test/tools/ask" "$WORK/ask"
hash=$(openssl passwd -6 -salt tundra secreto)
cat >"$WORK/passwd" <<EOP
root:x:0:0::/root:/bin/sh
tundra-icegate:x:980:980::/var/empty:/usr/bin/nologin
ana:x:1001:1001::$WORK/out:/bin/sh
EOP
cat >"$WORK/group" <<EOP
root:x:0:
tundra-icegate:x:980:
ana:x:1001:
EOP
cat >"$WORK/shadow" <<EOP
root:*:19000::::::
tundra-icegate:!:19000::::::
ana:$hash:19000::::::
EOP
printf '/bin/sh\n' >"$WORK/shells"
mkdir "$WORK/pam.d"
printf 'auth required pam_unix.so\naccount required pam_unix.so\nsession required pam_unix.so\n' >"$WORK/pam.d/tundra-icegate"
printf 'auth required pam_permit.so\naccount required pam_permit.so\nsession required pam_permit.so\n' >"$WORK/pam.d/tundra-icegate-greeter"
printf 'auth required pam_deny.so\naccount required pam_deny.so\nsession required pam_deny.so\n' >"$WORK/pam.d/other"
chmod 644 "$WORK"/passwd "$WORK"/group "$WORK"/shells "$WORK"/pam.d/*
chmod 600 "$WORK/shadow"
for f in passwd group shadow shells; do
	mount --bind "$WORK/$f" "/etc/$f"
done
mount --bind "$WORK/pam.d" /etc/pam.d

cat >"$WORK/greeter" <<EOG
#!/bin/sh
S=$WORK/icegate.sock
if [ -e $WORK/out/second ]; then
	{ id -u; $WORK/ask \$S USER; } >$WORK/out/greeter2
	touch $WORK/out/done
	exec sleep 30
fi
touch $WORK/out/second
{
	id -u
	$WORK/ask \$S USER
	$WORK/ask \$S "LOGIN root x"
	$WORK/ask \$S "LOGIN ana mala"
	$WORK/ask \$S "LOGIN ana mala"
	$WORK/ask \$S "LOGIN ana secreto"
	sleep 2.2
	$WORK/ask \$S "LOGIN ana secreto"
	$WORK/ask \$S "LOGIN ana secreto"
} >$WORK/out/greeter1
EOG
cat >"$WORK/session" <<EOS
#!/bin/sh
S=$WORK/icegate.sock
{
	id -u
	id -G
	pwd
	echo "\$HOME \$USER \$LOGNAME \$SHELL"
	$WORK/ask \$S USER
	$WORK/ask \$S "LOGIN ana secreto"
	$WORK/ask \$S "UNLOCK mala"
	$WORK/ask \$S "UNLOCK secreto"
} >$WORK/out/session
EOS
chmod 755 "$WORK/greeter" "$WORK/session"

ICEGATE_TEST=1 ICEGATE_SOCKET="$WORK/icegate.sock" ICEGATE_STATE="$WORK/state" \
	ICEGATE_GREETER="$WORK/greeter" ICEGATE_SESSION="$WORK/session" \
	ICEGATE_TTY= "$B/build/test/tundra-icegate" 2>"$WORK/daemon.log" &
daemon=$!
i=0
while [ ! -e "$WORK/out/done" ] && [ $i -lt 100 ]; do
	sleep 0.1
	i=$((i + 1))
done

check "$(cat "$WORK/out/greeter1" | tr '\n' '|')" \
	"980|USER ana|DENIED|FAIL 0|FAIL 2|WAIT 2|OK|DENIED|" \
	"the login screen runs as its user, waits as DR-258 says and logs ana in"
check "$(sed -n 1,4p "$WORK/out/session" | tr '\n' '|')" \
	"1001|1001|$WORK/out|$WORK/out ana ana /bin/sh|" \
	"her session runs as her, at home, with her variables"
check "$(sed -n 5,8p "$WORK/out/session" | tr '\n' '|')" \
	"DENIED|DENIED|FAIL 0|OK|" \
	"her session asks no user and logs nobody in, but unlocks itself"
check "$(cat "$WORK/out/greeter2" 2>/dev/null | tr '\n' '|')" "980|USER ana|" \
	"when it ends, the login screen is back with ana as the last user"
check "$(cat "$WORK/state/last" 2>/dev/null)" "ana" "the last user is kept"
check "$(stat -c %a "$WORK/icegate.sock" 2>/dev/null)" "666" \
	"anybody can reach the socket; who may ask what, the daemon decides"

kill "$daemon"
wait "$daemon"
check "$?" "0" "SIGTERM ends it cleanly"
check "$(ls "$WORK/icegate.sock" 2>/dev/null)" "" "and removes the socket"
sed 's/^/# /' "$WORK/daemon.log"
umount /etc/pam.d /etc/passwd /etc/group /etc/shadow /etc/shells
rm -rf "$WORK"
exit $fail


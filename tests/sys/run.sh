#!/bin/sh
if [ "$(id -u)" != 0 ]; then
	[ -t 0 ] && exec sudo sh "$0" "$@"
	echo "# the system tests need root; skipped"
	exit 0
fi
rc=0
for t in tests/sys/t-*.sh; do
	echo "# $t"
	sh "$t" || rc=1
done
exit $rc


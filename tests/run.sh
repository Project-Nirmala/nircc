#!/bin/sh
BITS=${BITS:-64}
pass=0
fail=0
for f in tests/t*.c; do
	want=$(sed -n '1s/.*expect: *\([0-9]*\).*/\1/p' "$f")
	./nircc -m$BITS "$f" -o /tmp/cc_t.s && cc -m$BITS -no-pie /tmp/cc_t.s -o /tmp/cc_t
	if [ $? -ne 0 ]; then
		echo "FAIL $f (compile)"
		fail=$((fail + 1))
		continue
	fi
	/tmp/cc_t
	got=$?
	if [ "$got" = "$want" ]; then
		pass=$((pass + 1))
	else
		echo "FAIL $f: want $want got $got"
		fail=$((fail + 1))
	fi
done
echo "bits=$BITS pass=$pass fail=$fail"
[ "$fail" -eq 0 ]

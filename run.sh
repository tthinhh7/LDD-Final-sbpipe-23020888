#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p logs
K=/lib/modules/$(uname -r)/build
test -f "$K/Makefile" || { echo "Missing headers: sudo apt install linux-headers-$(uname -r)"; exit 1; }
sudo -v
touch driver/Makefile driver/sbpipe.c
pahole --version
x86_64-linux-gnu-gcc --version | head -1
test ! -e /sys/module/sbpipe || { echo 'sbpipe already loaded'; exit 1; }
tag=sbpipe-$(date +%s)-$$
echo "$tag" | sudo tee /dev/kmsg >/dev/null
loaded=0
finish(){
 rc=$?
 trap - EXIT
 set +e
 if [ "$loaded" = 1 ]; then sudo rmmod sbpipe || rc=1; fi
 sudo dmesg --color=never | sed -n "/$tag/,\$p" > logs/dmesg.log
 cat logs/dmesg.log
 if ! grep -q "$tag" logs/dmesg.log || grep -Ei 'oops|BUG:|WARNING:|kernel panic|general protection fault' logs/dmesg.log; then
 echo 'FAIL T12'; rc=1
 else echo 'PASS T12'; fi
 echo "EXIT=$rc"
 exit "$rc"
}
exec > >(tee logs/run.log) 2>&1
trap finish EXIT
date -u
uname -a
nproc
gcc --version | head -1
test "$(nproc)" -ge 2
build(){
 make -C driver clean
 LC_ALL=C make -C driver KCFLAGS="$1" 2>&1 | tee "logs/build-$2.log"
 if grep -Ei 'warning:' "logs/build-$2.log"; then exit 1; fi
}
load(){
 sudo insmod driver/sbpipe.ko "$@"
 loaded=1
 sudo udevadm settle
 ls -l /dev/sbpipe{0,1}
 cat /sys/module/sbpipe/parameters/capacity
}
unload(){
 sudo rmmod sbpipe
 loaded=0
 sudo udevadm settle
 for p in /dev/sbpipe{0,1} /sys/class/sbpipe /sys/module/sbpipe; do test ! -e "$p"; done
 if grep -w sbpipe /proc/devices; then exit 1; fi
}
gcc -O2 -Wall -Wextra -Werror -pthread tests/test.c -o tests/check
build -DDEMO_FAULT demo
load faulty=1
rc=0
sudo timeout 8 tests/check wake >logs/demo.log 2>&1 || rc=$?
cat logs/demo.log
test "$rc" = 42
echo 'PASS T11 expected failure detected'
unload
build '' normal
load capacity=128
test "$(cat /sys/module/sbpipe/parameters/capacity)" = 128
sudo timeout 15 tests/check basic
sudo bash -c 'exec 9<>/dev/sbpipe0; if rmmod sbpipe; then exit 1; fi; test -d /sys/module/sbpipe'
unload
echo 'PASS T10'
load
test "$(cat /sys/module/sbpipe/parameters/capacity)" = 4096
sudo timeout 100 tests/check stress
unload

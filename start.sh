#!/bin/bash
set -eu
cd "$(dirname "$0")"
mkdir -p logs
sudo apt-get install -y pahole
if [ ! -s baseline/simplebuf.c ] || [ ! -s baseline/Makefile ]; then echo 'Missing baseline'; exit 1; fi
grep -nE 'DEVICE_COUNT|first_dev|simplebuf_fops' baseline/simplebuf.c
git init -q
git config user.name 'Lưu Tiến Thịnh'
git config user.email '23020888@localhost'
git add baseline
git diff --cached --quiet || git commit -m 'Lab 5.3: original simplebuf sources'
git add README.md driver/sbpipe.c driver/Makefile tests/*.c *.sh docs .gitignore
git diff --cached --quiet || git commit -m 'Implement sbpipe and reproducible tests'
rc=0
bash run.sh || rc=$?
sleep 1
git add logs
git diff --cached --quiet || git commit -m "Record VM test run (exit $rc)"
git bundle create sbpipe.bundle --all
tar czf ../result.tgz logs baseline sbpipe.bundle driver/sbpipe.c driver/Makefile tests/*.c *.sh README.md docs
echo "result.tgz ready; test exit $rc"
exit "$rc"

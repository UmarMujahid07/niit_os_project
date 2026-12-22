#!/bin/bash
set -u
cd "$(dirname "$0")" || exit 1
chmod u+x "$0"
if ! make clean all; then
  echo "Build failed; see errors.log" >&2
  exit 1
fi
chmod u+x ./niit_os
mkdir -p logs
: > errors.log
./niit_os < inputs/menu_process.txt > logs/process.log 2>> errors.log || exit 1
ps -eo stat,comm | awk '$1 ~ /^Z/ && $2 == "niit_os" {z=1} END {if(z) print "NIIT-OS zombie detected"; else print "No NIIT-OS zombie processes detected by ps"}' >> logs/process.log
./niit_os < inputs/menu_threads.txt > logs/threads.log 2>> errors.log || exit 1
./niit_os < inputs/menu_deadlock.txt > logs/deadlock.log 2>> errors.log || exit 1
./niit_os < inputs/menu_memory.txt > logs/memory.log 2>> errors.log || exit 1
# Extract and numerically sort every scheduling average into summary.txt.
grep 'Average Waiting Time:' logs/process.log | sort -t ':' -k 2,2n | awk '{print}' > summary.txt
grep 'Average Waiting Time:' logs/process.log | sort -t ':' -k 2,2n | awk '{print}' | wc -l >> logs/process.log
# Demonstrate background process inspection and termination.
./niit_os < inputs/menu_threads.txt > logs/background.log 2>> errors.log &
bg_pid=$!
echo "Background simulator PID: $bg_pid"
ps -o pid=,stat=,comm= -p "$bg_pid" || true
if kill -0 "$bg_pid" 2>/dev/null; then
  kill "$bg_pid" 2>> errors.log || true
fi
wait "$bg_pid" 2>/dev/null
exit_status=$?
echo "Background simulator exit status: $exit_status"
chmod 640 logs/*.log summary.txt errors.log
ls -l logs/*.log summary.txt errors.log

#!/usr/bin/env bash
# run_all.sh - COE661 Assignment 4: build and run tasks 1-6 (+ optional Dhrystone check)
#
# Runs inside the Docker image (tools in /opt/riscv, /opt/systemc-cxx20).
# Everything it produces goes to out/ ; the key numbers go to out/summary.txt
set -euo pipefail

REPO="$(cd "$(dirname "$0")" && pwd)"
OUT="$REPO/out"
mkdir -p "$OUT"
cd "$OUT"

RV_CC="riscv64-unknown-elf-gcc"
HOST_CXX="g++ -std=c++20 -O2 \
  -I/opt/systemc-cxx20/include -I/opt/riscv/include \
  -iquote /opt/riscv/include/riscv -iquote /opt/riscv/include/fesvr"
SPIKE_LIBS="-L/opt/riscv/lib -lriscv -lfesvr -lsoftfloat -ldl -lpthread -Wl,-rpath,/opt/riscv/lib"
SC_LIBS="-L/opt/systemc-cxx20/lib-linux64 -lsystemc -Wl,-rpath,/opt/systemc-cxx20/lib-linux64"

SUMMARY="$OUT/summary.txt"
: > "$SUMMARY"
say() { echo "$*" | tee -a "$SUMMARY"; }
section() { echo; say "=================== $* ==================="; }

# ------------------------------------------------------------------ RISC-V programs
section "Build RISC-V programs"
$RV_CC -o hello "$REPO/tests/hello.c"                                # default: rv64gc, -O0
$RV_CC -march=rv64gc -mabi=lp64d -O0 -I"$REPO/task2_mess" \
  "$REPO/task2_mess/mess_spike.c" "$REPO/task2_mess/nop.c" \
  "$REPO/task2_mess/generated_utils_multiseq_riscv.c" -o mess_spike
say "built: hello, mess_spike  ($($RV_CC --version | head -1))"

# ------------------------------------------------------------------ host programs
section "Build host programs (Spike as a library, SystemC C++20)"
$HOST_CXX "$REPO/task1_spike_library/spike_lib.cpp" $SPIKE_LIBS -o spike_lib
$HOST_CXX "$REPO/task3_stepping/step_test.cpp"      $SPIKE_LIBS -o step_test
$HOST_CXX "$REPO/task4_systemc/spike_sc.cpp"         $SC_LIBS $SPIKE_LIBS -o spike_sc
$HOST_CXX "$REPO/task5_cache_miss/spike_sc_miss.cpp" $SC_LIBS $SPIKE_LIBS -o spike_sc_miss
say "built: spike_lib, step_test, spike_sc, spike_sc_miss"

# ------------------------------------------------------------------ Task 1
section "Task 1: Spike driven from our own C++ main()"
./spike_lib 2>&1 | tee task1.out
grep -q "Hello RISC-V!" task1.out && say "task1: OK (hello ran through sim_t from C++)"

# ------------------------------------------------------------------ Task 2
section "Task 2: MESS traffic generator on Spike (16 KB I\$/D\$)"
spike --dc=64:4:64 --ic=64:4:64 pk mess_spike 100 0 65536 2 2>&1 | tee task2.out
say "task2: $(grep 'D\$ Read Misses' task2.out | tr -s ' ')"
say "task2: $(grep 'D\$ Write Misses' task2.out | tr -s ' ')"

# ------------------------------------------------------------------ Task 3
section "Task 3: single-instruction stepping (patched Spike)"
./step_test hello 2>&1 | tee task3.out
say "task3: $(grep 'step_one() calls' task3.out)"

# ------------------------------------------------------------------ Task 4
section "Task 4: Spike inside a SystemC module, 1 GHz clock"
./spike_sc hello 2>&1 | tee task4.out
say "task4: $(grep 'instructions stepped' task4.out | tr -s ' ')"
say "task4: $(grep 'simulated time' task4.out | tr -s ' ')"

# ------------------------------------------------------------------ Task 5
section "Task 5: cache-miss times logged from SystemC"
MISS_LOG=hello_misses.csv ./spike_sc_miss hello 2>&1 | tee task5_hello.out
say "task5 (hello): $(grep 'misses logged' task5_hello.out | tr -s ' ')"
MISS_LOG=mess_misses.csv ./spike_sc_miss mess_spike 100 0 65536 1 2>&1 | tee task5_mess.out
say "task5 (MESS) : $(grep 'instructions stepped' task5_mess.out | tr -s ' ')"
say "task5 (MESS) : $(grep 'misses logged' task5_mess.out | tr -s ' ')"

# ------------------------------------------------------------------ Task 6
section "Task 6: inter-cache-miss histogram (1 GHz -> 1 ns = 1 cycle)"
python3 "$REPO/task6_histogram/plot_timeline.py" mess_misses.csv --out mess_timeline.png
# MESS kernel phase starts at ~2,150,000 ns (see mess_timeline.png)
python3 "$REPO/task6_histogram/plot_intermiss.py" mess_misses.csv --cache 'D$' --type R \
  --start 2150000 --title "MESS kernel - D\$ read misses, 16 KB" \
  --out mess_kernel_only.png | tee task6_mess.out
say "task6 (MESS kernel): $(grep '^mean' task6_mess.out)"
say "task6 (MESS kernel): $(grep '^KS' task6_mess.out)"
say "task6 (MESS kernel): $(grep '^most common' task6_mess.out)"

# ------------------------------------------------------------------ Extra: Dhrystone
if [ -d /opt/riscv-tests/benchmarks/dhrystone ] && [ "${SKIP_DHRYSTONE:-0}" != "1" ]; then
  section "Extra: Dhrystone, 1 KB caches (irregular workload for comparison)"
  mkdir -p dhrystone
  cp /opt/riscv-tests/benchmarks/dhrystone/* dhrystone/
  cp "$REPO/extra_dhrystone/util.h" dhrystone/
  $RV_CC -march=rv64gc -mabi=lp64d -O2 -std=gnu99 -fpermissive -fno-common \
    -fno-builtin-printf -w -Idhrystone dhrystone/dhrystone.c dhrystone/dhrystone_main.c \
    -o dhrystone/dhrystone
  CACHE_CONFIG=4:4:64 MISS_LOG=dhry_1k.csv ./spike_sc_miss dhrystone/dhrystone > dhry_1k.out 2>&1
  say "dhrystone (1 KB): $(grep 'instructions stepped' dhry_1k.out | tr -s ' ')"
  # 500-run loop occupies ~312,000-455,000 ns
  python3 "$REPO/task6_histogram/plot_intermiss.py" dhry_1k.csv --cache all \
    --start 312000 --end 455000 --title "Dhrystone loop - all misses, 1 KB" \
    --out dhry_1k_loop_all.png | tee extra_dhry.out
  say "dhrystone loop: $(grep '^mean' extra_dhry.out)"
  say "dhrystone loop: $(grep '^KS' extra_dhry.out)"
fi

section "Done"
say "outputs in: $OUT"

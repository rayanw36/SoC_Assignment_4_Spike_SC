# SoC Assignment 3 — Spike ISS + SystemC co-simulation

COE661 (System on Chip), Rayen Chikhaoui.

The Spike RISC-V ISS is used as a C++ library, modified for single-instruction
stepping, embedded in a SystemC module clocked at 1 GHz, and instrumented to log
the SystemC time of every cache miss. The MESS memory-stress kernels are run on it
and the inter-cache-miss time histogram is plotted.

## Reproduce

Requires Docker (give it ≥ 8 GB RAM, ~30 GB disk). The build takes 1–2 hours,
mostly compiling the RISC-V toolchain.

```bash
git clone https://github.com/rayanw36/SoC_Assignment_4_Spike_SC.git
cd SoC_Assignment_4_Spike_SC
docker build -t soc-a4 .
```

The **last build step runs every task** (`run_all.sh`), so a successful build means
the results were reproduced. Then:

```bash
docker run --rm soc-a4 cat out/summary.txt                    # key numbers
docker run --rm -v "${PWD}/out:/host" soc-a4 cp -r out/. /host/  # plots + CSVs
```

## What the build does

| Component | Version | Notes |
|---|---|---|
| RISC-V GNU toolchain | GCC 16.1.0, repo state of 2026-10-27 | bare-metal (newlib), multilib |
| Spike (riscv-isa-sim) | `f2207b5` + `patches/spike_single_step.patch` + `patches/spike_cache_miss_hook.patch` | built C++20 |
| Proxy kernel (pk) | `9c61d29` | |
| SystemC | 2.3.3, built with `-std=c++20` | must match Spike's C++20 |
| riscv-tests (Dhrystone) | `1b3f8bd` | optional extra only |

## Tasks

| # | Task | Files |
|---|---|---|
| 1 | Spike as a C++ library (`sim_t` from our own `main()`) | `task1_spike_library/spike_lib.cpp` |
| 2 | MESS benchmark on Spike | `task2_mess/` (launcher `mess_spike.c` + MESS-generated RISC-V kernels), `patches/mess_generate_riscv.patch` |
| 3 | Single-instruction stepping | `patches/spike_single_step.patch`, `task3_stepping/step_test.cpp` |
| 4 | Spike inside an `SC_MODULE`, one instruction per 1 GHz clock edge | `task4_systemc/spike_sc.cpp` |
| 5 | Cache-miss detection + SystemC-time logging | `patches/spike_cache_miss_hook.patch`, `task5_cache_miss/spike_sc_miss.cpp` |
| 6 | Inter-cache-miss histogram at 1 GHz | `task6_histogram/plot_intermiss.py`, `plot_timeline.py` |

Notes:
- **Task 2:** MESS's code generator detects the host CPU, so it was patched
  (`mess_generate_riscv.patch`) to emit RISC-V code on an x86 host. The generated
  kernels are committed as-is, so the build does not depend on the host machine.
  The original `traffic_gen.c` is Linux plumbing (mmap, OpenMP, endless loop);
  `mess_spike.c` replaces only that launcher for `pk`, single-threaded, fixed iterations.
- **Task 3:** `htif_t::run()` is split into `run_init()` / `run_step()` / `run_finish()`;
  `sim_t` gets a quantum (default 5000, so normal `spike` is unchanged) and
  `stepping_init()` / `step_one()` / `stepping_finish()`.
- **Task 5:** a miss is detected in `cache_sim_t::access()` (`riscv/cachesim.cc`),
  where every I$/D$ access misses the tag check. The patch adds a `cache_miss_hook`
  callback there; the SystemC module sets it to log `sc_time_stamp()`. Caches are
  16 KB (64 sets × 4 ways × 64 B), set with `CACHE_CONFIG`.

## Expected results (`out/summary.txt`)

Values from a clean `docker build --no-cache` of this repository:

| Check | Value |
|---|---|
| Toolchain | riscv64-unknown-elf-gcc (g6afcc4f6d) 16.1.0 |
| Task 2: MESS, 100 % reads, 2 sweeps, 16 KB caches | D$ read misses 18,857; write misses 21,621 |
| Task 3: `step_one()` calls for `hello` | 286,588 |
| Task 4: instructions / simulated time | 286,588 / 286,588 ns |
| Task 5: misses logged for `hello` | 1,858 |
| Task 5: MESS run (100 % reads, 65,536 elements, 1 sweep) | 2,354,525 instructions, 32,817 misses |
| Task 6: MESS kernel D$ read misses | mean 32.27, median 24 cycles; KS = 0.519; gaps 24 (59.1 %) and 40 (31.5 %) |
| Extra: Dhrystone, 1 KB caches | 528,559 instructions; loop mean 51.20 cycles, KS = 0.098 |

![MESS kernel](results/mess_kernel_only.png)

## Interpretation

The MESS kernel streams through memory: one miss per 64-byte line at a fixed
instruction rhythm (24 cycles, or 40 when a call to the pause function falls in
that line). Its inter-miss distribution is **deterministic, not memoryless**
(KS distance 0.52 to an exponential of the same mean), like the lecture's
Polybench example. As a check of the method, Dhrystone's loop with caches small
enough that it misses (1 KB) gives an **approximately memoryless** distribution
(KS 0.10), like the lecture's Dhrystone/CoreMark plots. Both have CV ≈ 0.9, so CV
alone does not distinguish them.

Limitations: Spike is functional (1 instruction per cycle, no miss penalty), so
the gaps are instruction counts. With a 16 KB cache, this Dhrystone build's loop
fits entirely and produces no misses, so the lecture's 16 KB Dhrystone plot
comes from a different setup.

![Dhrystone loop](results/dhry_1k_loop_all.png)

See ![CHANGES.MD](CHANGES.md) for what was changed in each task.

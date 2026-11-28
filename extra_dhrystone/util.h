// util.h - minimal stand-in for riscv-tests' benchmarks/common/util.h
// Under pk the program runs in user mode, where the mcycle/minstret CSRs are
// not accessible. The timing is faked: each read jumps 1e9 "cycles", so
// Dhrystone accepts the first attempt (500 runs) instead of retrying with
// 10x more runs forever. Its score output is therefore meaningless; only its
// memory access pattern matters here (cache misses are logged by spike_sc_miss).
#ifndef COE661_UTIL_SHIM_H
#define COE661_UTIL_SHIM_H
#include <stdio.h>
static unsigned long coe661_fake_clock = 0;
#define debug_printf printf
#define setStats(enable) ((void)0)
#define read_csr(reg) (coe661_fake_clock += 1000000000UL)
#endif

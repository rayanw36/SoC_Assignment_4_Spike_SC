/*
 * mess_spike.c - Spike-friendly launcher for the MESS traffic-generator kernels
 *
 * The original traffic_gen.c is Linux process plumbing (mmap/huge pages,
 * OpenMP, FIFO signalling, endless loop). This driver keeps MESS's generated
 * RISC-V kernels (generated_utils_multiseq_riscv.c + nop.c) and replaces only
 * the launcher: plain aligned_alloc, one thread, a FIXED number of iterations.
 *
 * Usage (under Spike):
 *   spike pk mess_spike [rd_percentage] [pause] [elements] [iterations]
 *     rd_percentage : % of reads (0..100, multiple of the ratio granularity)
 *     pause         : NOP-loop length between memory bursts (0 = max traffic)
 *     elements      : array length in doubles (8 bytes each), per array
 *     iterations    : how many times to sweep the arrays
 *
 * Build:
 *   riscv64-unknown-elf-gcc -march=rv64gc -mabi=lp64d -O0 -I. \
 *     mess_spike.c nop.c generated_utils_multiseq_riscv.c -o mess_spike
 */
#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>

/* Provided by the MESS-generated kernel file */
int  TrafficGen_get_ratio_granularity(void);
int  TrafficGen_get_loop_increment(int ratio);
void TrafficGen_copy_rw(double *a_array, double *b_array,
                        ssize_t *array_size, int *pause, int rd_percentage);

int main(int argc, char *argv[])
{
    /* ---- 1. Arguments (small defaults suitable for Spike) ---- */
    int     rd_percentage = (argc > 1) ? atoi(argv[1]) : 100;
    int     pause         = (argc > 2) ? atoi(argv[2]) : 0;
    ssize_t elements      = (argc > 3) ? atol(argv[3]) : 65536;  /* 512 KB/array */
    int     iterations    = (argc > 4) ? atoi(argv[4]) : 10;

    /* ---- 2. Validate the read ratio, as traffic_gen.c does ---- */
    int granularity = TrafficGen_get_ratio_granularity();
    if (granularity <= 0 || rd_percentage < 0 || rd_percentage > 100 ||
        rd_percentage % granularity != 0) {
        fprintf(stderr, "ERROR: rd_percentage must be 0..100 in steps of %d\n",
                granularity);
        return 1;
    }

    /* ---- 3. Round the array length to what the unrolled kernels need ---- */
    int loop_increment = TrafficGen_get_loop_increment(rd_percentage);
    if (loop_increment <= 0) loop_increment = 400;
    ssize_t alignment = (ssize_t)loop_increment * 10;
    elements = (elements / alignment) * alignment;
    if (elements == 0) elements = alignment;

    /* ---- 4. Allocate the two arrays (aligned to a 64-byte cache line) ---- */
    size_t bytes = (size_t)elements * sizeof(double);
    size_t alloc = (bytes + 63) & ~(size_t)63;   /* aligned_alloc needs a multiple of 64 */
    double *a = aligned_alloc(64, alloc);
    double *b = aligned_alloc(64, alloc);
    if (!a || !b) {
        fprintf(stderr, "ERROR: cannot allocate 2 x %zu bytes\n", alloc);
        return 1;
    }

    /* ---- 5. Initialise (also touches every page once) ---- */
    for (ssize_t j = 0; j < elements; j++) {
        a[j] = 1.0;
        b[j] = 2.0;
    }

    printf("MESS on Spike: ratio=%d%% reads, pause=%d, elements=%zd (%zu KB/array), "
           "iterations=%d, loop_increment=%d\n",
           rd_percentage, pause, elements, bytes / 1024, iterations, loop_increment);

    /* ---- 6. Run the MESS kernel a fixed number of times ---- */
    for (int it = 0; it < iterations; it++) {
        TrafficGen_copy_rw(a, b, &elements, &pause, rd_percentage);
    }

    printf("Done: swept %d x %zu KB of memory traffic\n", iterations, bytes / 1024);

    free(a);
    free(b);
    return 0;
}

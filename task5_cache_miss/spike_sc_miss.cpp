// spike_sc_miss.cpp - COE661 task 5: Spike in SystemC + cache-miss time logging
//
// Same as task 4 (1 GHz sc_clock, one instruction per rising edge), plus:
//   - a 16 KB L1 data cache and 16 KB L1 instruction cache (64 sets x 4 ways x 64 B,
//     like the slides) attached to the core through Spike's memtracer interface
//   - Spike's cache_miss_hook (task-5 patch) set to a function that logs the
//     SystemC time of every miss to a CSV file
//
// Build:
//   g++ -std=c++20 -I/opt/systemc-cxx20/include -I/opt/riscv/include \
//     -iquote /opt/riscv/include/riscv -iquote /opt/riscv/include/fesvr \
//     spike_sc_miss.cpp \
//     -L/opt/systemc-cxx20/lib-linux64 -lsystemc \
//     -L/opt/riscv/lib -lriscv -lfesvr -lsoftfloat -ldl -lpthread \
//     -Wl,-rpath,/opt/systemc-cxx20/lib-linux64 -Wl,-rpath,/opt/riscv/lib \
//     -o spike_sc_miss
// Run:
//   ./spike_sc_miss hello
//   ./spike_sc_miss mess-riscv/mess_spike 100 0 65536 1
// Output:
//   cache_misses.csv   columns: time_ns,cache,type,addr
//   (set MISS_LOG=<file> to choose another file name)
#include <systemc.h>
#include <riscv/sim.h>
#include <riscv/cfg.h>
#include <riscv/devices.h>
#include <riscv/cachesim.h>
#include <riscv/mmu.h>        // full definition of mmu_t (register_memtracer)
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

// sets:ways:line bytes. Default 64:4:64 = 16 KB. Override with CACHE_CONFIG=32:4:64 (8 KB).
static const char* CACHE_CONFIG =
    std::getenv("CACHE_CONFIG") ? std::getenv("CACHE_CONFIG") : "64:4:64";

SC_MODULE(spike_iss)
{
    sc_in<bool> clk;

    unsigned long long instructions = 0;
    unsigned long long misses_logged = 0;
    int exit_code = 0;

    SC_HAS_PROCESS(spike_iss);

    spike_iss(sc_module_name name, const std::vector<std::string>& program_args,
              const char* log_file)
        : sc_module(name)
    {
        // --- Spike simulator (same as tasks 1 and 4) ---
        for (auto& m : cfg.mem_layout)
            mems.push_back({m.get_base(), new mem_t(m.get_size())});

        std::vector<std::string> args = {"/opt/riscv/riscv64-unknown-elf/bin/pk"};
        args.insert(args.end(), program_args.begin(), program_args.end());

        sim = std::make_unique<sim_t>(
            &cfg, false, mems, plugins, /*dtb_discovery=*/false,
            args, dm_config, nullptr, true, nullptr, false, nullptr,
            /*instruction_limit=*/std::nullopt);

        // --- Caches: what "spike --ic=... --dc=..." does in spike_main/spike.cc ---
        icache = std::make_unique<icache_sim_t>(CACHE_CONFIG);
        dcache = std::make_unique<dcache_sim_t>(CACHE_CONFIG);
        for (size_t i = 0; i < sim->nprocs(); i++) {
            sim->get_core(i)->get_mmu()->register_memtracer(icache.get());
            sim->get_core(i)->get_mmu()->register_memtracer(dcache.get());
        }

        // --- Miss log: Spike calls this on every miss; we add the SystemC time ---
        log = std::fopen(log_file, "w");
        if (!log) { perror(log_file); std::exit(1); }
        std::fprintf(log, "time_ns,cache,type,addr\n");

        cache_miss_hook = [this](const std::string& cache, uint64_t addr, bool store) {
            unsigned long long t_ns =
                (unsigned long long)(sc_time_stamp() / sc_time(1, SC_NS));
            std::fprintf(log, "%llu,%s,%c,0x%llx\n", t_ns, cache.c_str(),
                         store ? 'W' : 'R', (unsigned long long)addr);
            misses_logged++;
        };

        SC_THREAD(run_iss);
        sensitive << clk.pos();
        dont_initialize();
    }

    ~spike_iss()
    {
        cache_miss_hook = nullptr;      // stop logging before anything is destroyed
        if (log) std::fclose(log);
    }

private:
    cfg_t cfg;
    std::vector<std::pair<reg_t, abstract_mem_t*>> mems;
    std::vector<device_factory_sargs_t> plugins;
    debug_module_config_t dm_config;
    std::unique_ptr<sim_t> sim;
    std::unique_ptr<icache_sim_t> icache;
    std::unique_ptr<dcache_sim_t> dcache;
    FILE* log = nullptr;

    void run_iss()
    {
        sim->stepping_init();
        while (sim->step_one()) {
            instructions++;
            wait();                         // next 1 ns clock edge
        }
        exit_code = sim->stepping_finish();
        sc_stop();
    }
};

int sc_main(int argc, char* argv[])
{
    if (argc < 2) {
        std::cerr << "usage: " << argv[0] << " <riscv-program> [program args...]\n";
        return 1;
    }
    std::vector<std::string> program_args(argv + 1, argv + argc);
    const char* log_file = std::getenv("MISS_LOG") ? std::getenv("MISS_LOG")
                                                   : "cache_misses.csv";

    sc_clock clk("clk", 1, SC_NS);          // 1 GHz

    spike_iss cpu("cpu", program_args, log_file);
    cpu.clk(clk);

    sc_start();

    std::cout << "\n[spike_sc_miss] cache config (I$, D$): " << CACHE_CONFIG
              << "\n[spike_sc_miss] instructions stepped : " << cpu.instructions
              << "\n[spike_sc_miss] simulated time       : " << sc_time_stamp()
              << "\n[spike_sc_miss] cache misses logged  : " << cpu.misses_logged
              << "  -> " << log_file
              << "\n[spike_sc_miss] program exit code    : " << cpu.exit_code
              << std::endl;
    return cpu.exit_code;
}

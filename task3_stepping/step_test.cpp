// step_test.cpp - COE661 task 3 test: drive Spike one instruction at a time
//
// Build:
//   g++ -std=c++20 -I/opt/riscv/include \
//     -iquote /opt/riscv/include/riscv -iquote /opt/riscv/include/fesvr \
//     step_test.cpp -L/opt/riscv/lib -lriscv -lfesvr -lsoftfloat -ldl -lpthread \
//     -Wl,-rpath,/opt/riscv/lib -o step_test
// Run:
//   ./step_test hello
//   ./step_test mess-riscv/mess_spike 100 0 65536 1
#include <riscv/sim.h>
#include <riscv/cfg.h>
#include <riscv/devices.h>
#include <iostream>

int main(int argc, char* argv[])
{
    if (argc < 2) {
        std::cerr << "usage: " << argv[0] << " <riscv-program> [program args...]\n";
        return 1;
    }

    cfg_t cfg;   // default: rv64imafdc, 2 GiB RAM at 0x80000000

    std::vector<std::pair<reg_t, abstract_mem_t*>> mems;
    for (auto& m : cfg.mem_layout)
        mems.push_back({m.get_base(), new mem_t(m.get_size())});

    // Same as "spike pk <program> [args...]"
    std::vector<std::string> args = {"/opt/riscv/riscv64-unknown-elf/bin/pk"};
    for (int i = 1; i < argc; i++) args.push_back(argv[i]);

    std::vector<device_factory_sargs_t> plugins;
    debug_module_config_t dm_config;

    sim_t sim(&cfg, false, mems, plugins, /*dtb_discovery=*/false,
              args, dm_config, nullptr, true, nullptr, false, nullptr,
              /*instruction_limit=*/std::nullopt);

    // ---- The new API: we are in control, one instruction per call ----
    sim.stepping_init();

    unsigned long long calls = 0;
    while (sim.step_one())
        calls++;

    int code = sim.stepping_finish();

    std::cout << "\n[step_test] step_one() calls: " << calls
              << ", exit code: " << code << std::endl;
    return code;
}

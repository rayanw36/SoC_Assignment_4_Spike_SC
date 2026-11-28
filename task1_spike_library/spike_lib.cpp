#include <riscv/sim.h>
#include <riscv/cfg.h>
#include <riscv/devices.h>
#include <iostream>

int main() {
    // 1. Configuration: defaults = rv64imafdc core, 2 GiB RAM at 0x80000000
    cfg_t cfg;

    // 2. Create the RAM regions described by the config
    std::vector<std::pair<reg_t, abstract_mem_t*>> mems;
    for (auto& m : cfg.mem_layout)
        mems.push_back({m.get_base(), new mem_t(m.get_size())});

    // 3. What to run: the same as "spike pk hello"
    std::vector<std::string> args = {
        "/opt/riscv/riscv64-unknown-elf/bin/pk", "hello"};

    std::vector<device_factory_sargs_t> plugins;  // no extra devices
    debug_module_config_t dm_config;              // default debug module

    // 4. Build the simulator
        sim_t sim(&cfg, /*halted=*/false, mems, plugins,
              /*dtb_discovery=*/false,
              args, dm_config,
              /*log_path=*/nullptr, /*dtb_enabled=*/true, /*dtb_file=*/nullptr,
              /*socket_enabled=*/false, /*cmd_file=*/nullptr,
              /*instruction_limit=*/std::nullopt);

    // 5. Run until the program exits
    std::cout << "Starting Spike from C++..." << std::endl;
    return sim.run();
}
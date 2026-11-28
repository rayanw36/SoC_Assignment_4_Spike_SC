// spike_sc.cpp - COE661 task 4: Spike ISS inside a SystemC module
//
// The SystemC kernel is in control (slides: "SystemC in control"):
//   a 1 GHz sc_clock produces a rising edge every 1 ns, and on every edge
//   the SC_THREAD tells Spike to execute exactly ONE instruction
//   (step_one() from the task-3 patch).
//
// Build:
//   g++ -std=c++20 -I/opt/systemc-cxx20/include -I/opt/riscv/include \
//     -iquote /opt/riscv/include/riscv -iquote /opt/riscv/include/fesvr \
//     spike_sc.cpp \
//     -L/opt/systemc-cxx20/lib-linux64 -lsystemc \
//     -L/opt/riscv/lib -lriscv -lfesvr -lsoftfloat -ldl -lpthread \
//     -Wl,-rpath,/opt/systemc-cxx20/lib-linux64 -Wl,-rpath,/opt/riscv/lib \
//     -o spike_sc
// Run:
//   ./spike_sc hello
//   ./spike_sc mess_spike 100 0 65536 1
#include <systemc.h>
#include <riscv/sim.h>
#include <riscv/cfg.h>
#include <riscv/devices.h>
#include <memory>
#include <string>
#include <vector>

SC_MODULE(spike_iss)
{
    sc_in<bool> clk;                       // one rising edge = one instruction

    unsigned long long instructions = 0;   // step_one() calls executed
    int exit_code = 0;

    SC_HAS_PROCESS(spike_iss);

    spike_iss(sc_module_name name, const std::vector<std::string>& program_args)
        : sc_module(name)
    {
        // --- Build the Spike simulator (same setup as task 1) ---
        for (auto& m : cfg.mem_layout)
            mems.push_back({m.get_base(), new mem_t(m.get_size())});

        std::vector<std::string> args = {"/opt/riscv/riscv64-unknown-elf/bin/pk"};
        args.insert(args.end(), program_args.begin(), program_args.end());

        sim = std::make_unique<sim_t>(
            &cfg, /*halted=*/false, mems, plugins, /*dtb_discovery=*/false,
            args, dm_config, /*log_path=*/nullptr, /*dtb_enabled=*/true,
            /*dtb_file=*/nullptr, /*socket_enabled=*/false, /*cmd_file=*/nullptr,
            /*instruction_limit=*/std::nullopt);

        // --- The SystemC process that drives Spike ---
        SC_THREAD(run_iss);
        sensitive << clk.pos();
        dont_initialize();
    }

private:
    cfg_t cfg;                             // must outlive sim (sim keeps a pointer)
    std::vector<std::pair<reg_t, abstract_mem_t*>> mems;
    std::vector<device_factory_sargs_t> plugins;
    debug_module_config_t dm_config;
    std::unique_ptr<sim_t> sim;

    void run_iss()
    {
        sim->stepping_init();              // task-3 API: quantum = 1

        // Each loop iteration runs on one clock edge
        while (sim->step_one()) {
            instructions++;
            wait();                        // wait for the next rising edge (1 ns later)
        }

        exit_code = sim->stepping_finish();
        sc_stop();                         // program finished -> end the simulation
    }
};

int sc_main(int argc, char* argv[])
{
    if (argc < 2) {
        std::cerr << "usage: " << argv[0] << " <riscv-program> [program args...]\n";
        return 1;
    }
    std::vector<std::string> program_args(argv + 1, argv + argc);

    sc_clock clk("clk", 1, SC_NS);         // 1 ns period = 1 GHz core clock

    spike_iss cpu("cpu", program_args);
    cpu.clk(clk);

    sc_start();                            // runs until sc_stop() in the ISS thread

    std::cout << "\n[spike_sc] instructions stepped : " << cpu.instructions
              << "\n[spike_sc] simulated time       : " << sc_time_stamp()
              << "\n[spike_sc] program exit code    : " << cpu.exit_code
              << std::endl;
    return cpu.exit_code;
}

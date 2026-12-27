// debug_vm.cpp — 探针 3：直接驱动 Vm，打印每条指令分发与返回值。
// 用法: dbgvm <file.sc>
#include <fstream>
#include <iostream>
#include <sstream>

#include "../engine/efcore/script/script_vm.h"

namespace {
struct CountHost : efcore::script::Host {
    int n = 0, pauses = 0;
    bool on_directive(const std::string& name, const std::string& args) override {
        ++n;
        const bool keep_showing = (name == "message" || name == "wait");
        if (n <= 25)
            std::cout << n << ": " << name << " [" << args.substr(0, 30) << "]\n";
        if (keep_showing) { ++pauses; return false; }  // 模拟外壳：每条都暂停一次再放行
        return true;
    }
};
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) { std::cerr << "用法: dbgvm <file.sc>\n"; return 2; }
    std::ifstream f(argv[1], std::ios::binary);
    std::ostringstream ss; ss << f.rdbuf();
    auto sc = efcore::script::parse_utf8(ss.str(), "dbg");
    CountHost host;
    efcore::script::Vm vm(host);
    vm.load(std::move(sc));
    int rounds = 0;
    while (!vm.finished() && rounds < 10000) {
        if (!vm.run()) { std::cout << "run error: " << vm.error() << "\n"; return 1; }
        ++rounds;  // 暂停后再次 run() 即"放行重试"
    }
    std::cout << "finished=" << vm.finished() << " rounds=" << rounds
              << " directives=" << host.n << " simulated_pauses=" << host.pauses << "\n";
    return 0;
}

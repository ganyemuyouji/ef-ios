// debug_one.cpp — 探针：读文件→parse_utf8，定位 0 对话问题在哪一层。
// 用法: dbgone <file.sc>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>

#include "../engine/efcore/script/script_vm.h"

int main(int argc, char** argv) {
    if (argc < 2) { std::cerr << "用法: dbgone <file.sc>\n"; return 2; }
    std::ifstream f(argv[1], std::ios::binary);
    std::cout << "open=" << (bool)f << "\n";
    std::ostringstream ss;
    ss << f.rdbuf();
    const std::string s = ss.str();
    std::cout << "bytes=" << s.size() << " head=[";
    std::cout.write(s.data(), (std::streamsize)std::min<size_t>(s.size(), 40));
    std::cout << "]\n";
    const auto sc = efcore::script::parse_utf8(s, "dbg");
    std::cout << "lines=" << sc.lines.size() << " labels=" << sc.labels.size() << "\n";
    for (std::size_t i = 0; i < sc.lines.size() && i < 6; ++i) {
        std::string a = sc.lines[i].args.substr(0, 30);
        std::cout << i << ": dir=[" << sc.lines[i].directive << "] args=[" << a << "]\n";
    }
    return 0;
}

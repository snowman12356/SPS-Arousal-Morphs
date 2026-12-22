// Checks src/TriNames.h against real .tri files. Usage: tri-test <file>...
#include "../../src/TriNames.h"

#include <fstream>
#include <iostream>
#include <iterator>

int main(int argc, char** argv)
{
    int failed = 0;
    for (int i = 1; i < argc; ++i) {
        std::ifstream file(argv[i], std::ios::binary);
        const std::string data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        SPSArousalMorphs::Tri::ShapeSliders shapes;
        const bool ok = SPSArousalMorphs::Tri::ParseNames(data, shapes);
        failed += ok ? 0 : 1;
        std::cout << (ok ? "ok   " : "FAIL ") << argv[i] << '\n';
        if (argc <= 4) {
            for (const auto& [shape, sliders] : shapes) {
                std::cout << "  " << shape << ": " << sliders.size() << " sliders, first " << sliders.front() << '\n';
            }
        }
    }
    std::cout << argc - 1 << " file(s), " << failed << " failed\n";
    return failed ? 1 : 0;
}

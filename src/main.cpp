#include "comp/driver.hpp"

auto main(int argc, char *argv[]) -> int {
    using namespace golite;

    auto args = parse_args(argc, argv);
    run(args);

    return 0;
}

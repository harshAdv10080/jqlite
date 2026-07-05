//
// main.cpp — the process entry point.
//
// Intentionally trivial: all the real work lives in run_cli (cli.cpp) so that
// it can be exercised without spawning a process. main just forwards argc/argv
// and returns the resulting exit code.
//
#include "myjq/cli.hpp"

int main(int argc, char** argv) {
    return myjq::run_cli(argc, argv);
}

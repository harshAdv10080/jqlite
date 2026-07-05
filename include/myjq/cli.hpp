#pragma once
//
// cli.hpp — the command-line front end.
//
// Kept separate from main.cpp so the argument parsing and I/O wiring can be
// unit-tested (main.cpp is then a one-line shim). run_cli returns the process
// exit code rather than calling std::exit, so it composes cleanly.
//
namespace myjq {

// Exit codes, documented so scripts can branch on them.
enum ExitCode {
    Ok          = 0,  // success, at least the query ran
    UsageError  = 2,  // bad command line
    JsonError   = 3,  // input was not valid JSON
    QueryFailed = 4,  // query was invalid or did not match
    IoError     = 5   // could not read the input file / stdin
};

int run_cli(int argc, char** argv);

} // namespace myjq

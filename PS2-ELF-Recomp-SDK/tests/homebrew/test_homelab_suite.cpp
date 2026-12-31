#include "ps2sdk/homelab/homelab_session.hpp"
#include "ps2sdk/homelab/homebrew_test_suite.hpp"

#include <cassert>
#include <iostream>

int main() {
    using namespace ps2sdk::homelab;

    const auto results = HomebrewTestSuite::RunAll();
    std::cout << HomebrewTestSuite::FormatReport(results) << std::flush;

    std::size_t fails = 0;
    for (const auto& r : results) {
        if (r.status == TestStatus::Fail) ++fails;
    }
    assert(fails == 0);

    // Also test real honest error reporting on unsupported instruction
    const auto bad_elf = HomebrewTestSuite::BuildMinimalR5900Elf({0x48007800u});  // invalid primary op 63
    HomebrewSession s;
    assert(s.LoadElfBuffer(bad_elf, "bad_op.elf"));
    assert(s.CanRun());
    assert(s.Start());
    assert(!s.StepFrame(4));
    assert(s.State() == SessionState::Error);
    assert(s.LastError().find("Unsupported") != std::string::npos);

    std::cout << s.FormatStatusReport();
    std::cout << s.Perf().FormatReport(s.InstructionsExecuted(), s.Config().backend_name);
    std::cout << "test_homelab_suite: PASS\n";
    return 0;
}

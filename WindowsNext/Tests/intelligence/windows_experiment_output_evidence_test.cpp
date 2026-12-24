#include "../../Source/Core/intelligence/windows_experiment_output_evidence.hpp"

#if defined(_WIN32)
#include <iostream>
#include <string>

using namespace mtb::ai::v2::experiment::windows;

int main() {
    BoundedLogEvidenceCollector collector(3);
    if (collector.initialize() < 0) return 1;
    if (collector.append("ab", 2) < 0) return 2;
    if (collector.append("cdef", 4) < 0) return 3;
    if (collector.finalize() < 0) return 4;
    const auto& evidence = collector.evidence();
    if (evidence.excerpt != "abc") return 5;
    if (evidence.bytes_observed != 6 || evidence.bytes_captured != 3) return 6;
    if (!evidence.truncated || !evidence.hash_finalized) return 7;
    if (evidence.sha256_captured_bytes !=
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") return 8;

    BoundedLogEvidenceCollector empty(16);
    if (empty.initialize() < 0 || empty.finalize() < 0) return 9;
    if (empty.evidence().bytes_observed != 0 ||
        empty.evidence().bytes_captured != 0 ||
        empty.evidence().sha256_captured_bytes !=
        "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") return 10;

    if (empty.append("late", 4) >= 0) return 11;

    BoundedLogEvidenceCollector zero(0);
    if (zero.initialize() < 0 || zero.append("discard", 7) < 0 ||
        zero.finalize() < 0) return 12;
    if (!zero.evidence().truncated || zero.evidence().bytes_captured != 0 ||
        zero.evidence().bytes_observed != 7) return 13;

    std::cout << "Windows experiment output evidence tests passed.\n";
    return 0;
}
#else
int main() { return 0; }
#endif

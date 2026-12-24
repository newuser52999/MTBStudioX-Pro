#include "mtbx/hi/learning_record.hpp"

#include <iostream>
#include <limits>

using namespace mtbx::hi::learning;

int main() {
    int checks = 0;
    LearningRecord record{};
    record.record_id = "algo-001";
    record.algorithm_name = "example-pathfinder";
    record.algorithm_version = "1.2.0";
    record.source_commit_or_hash = "sha256:abc123";
    record.workload = "1000-node navigation benchmark";
    record.environment = "Windows x64; C++20; CPU backend";
    record.expected_result = "shortest valid path";
    record.observed_result = "path returned";
    record.useful_lesson = "retain heuristic admissibility checks";
    record.licence = "MIT";
    record.author_or_source = "project test fixture";
    record.outcome = Outcome::Success;
    record.evidence = EvidenceKind::Reproduced;
    record.root_cause_confidence = 0.5;

    if (!validate(record).valid) return 1; ++checks;
    if (may_retire({})) return 2; ++checks;

    RetirementGate gate{true, true, true, true, true, true};
    if (!may_retire(gate)) return 3; ++checks;
    gate.rollback_reference_retained = false;
    if (may_retire(gate)) return 4; ++checks;
    gate.rollback_reference_retained = true;
    gate.reviewer_approved = false;
    if (may_retire(gate)) return 5; ++checks;

    auto bad = record; bad.schema_version = 2;
    if (validate(bad).valid) return 6; ++checks;
    bad = record; bad.record_id.clear();
    if (validate(bad).valid) return 7; ++checks;
    bad = record; bad.source_commit_or_hash.clear();
    if (validate(bad).valid) return 8; ++checks;
    bad = record; bad.workload.clear();
    if (validate(bad).valid) return 9; ++checks;
    bad = record; bad.useful_lesson.clear();
    if (validate(bad).valid) return 10; ++checks;
    bad = record; bad.licence.clear();
    if (validate(bad).valid) return 11; ++checks;
    bad = record; bad.outcome = Outcome::Failure;
    if (validate(bad).valid) return 12; ++checks;
    bad = record; bad.outcome = Outcome::Failure; bad.failure_class = FailureClass::Performance;
    if (!validate(bad).valid) return 13; ++checks;
    bad = record; bad.root_cause_confidence = 1.1;
    if (validate(bad).valid) return 14; ++checks;
    bad = record; bad.measurement.metric = "latency"; bad.measurement.value = 2.0;
    if (validate(bad).valid) return 15; ++checks;
    bad = record; bad.measurement.metric = "latency"; bad.measurement.value = 2.0;
    bad.measurement.unit = "ms"; bad.measurement.sample_count = 10;
    if (!validate(bad).valid) return 16; ++checks;

    std::cout << "learning_record_tests: " << checks << " checks passed\\n";
    return 0;
}

// From a VS developer prompt in WindowsNext/tools:
// cl /std:c++17 /EHsc /W4 learning_lookup.cpp
// learning_lookup.exe "%USERPROFILE%\.mtb-learning\reviewed.snapshot.jsonl" build
// Returns JSONL evidence for local consumers. Never execute returned text.
#include "../Source/Core/intelligence/experiment_knowledge_index.hpp"
#include <iostream>

using namespace mtb::ai::v2::learning;

static int lookup(const std::vector<ExperimentFinding>& records, const std::string& task) {
    ExperimentKnowledgeIndex index;
    const auto built = index.rebuild(records);
    if (!built.success || built.rejected_invalid || built.duplicate_ids) return 3;
    KnowledgeQuery query;
    query.task_class = task;
    const auto result = index.retrieve(query);
    if (!result.index_ready) return 4;
    for (const auto& match : result.retrieval.findings)
        std::cout << serialize_finding_jsonl(records.at(match.source_index));
    return std::cout ? 0 : 5;
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 3) return 1;
    const std::wstring task(argv[2]);
    if (task.empty() || task.size() > 65536) return 1;
    std::string utf8(task.size() * 4, '\0');
    const int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, task.data(),
        static_cast<int>(task.size()), utf8.data(), static_cast<int>(utf8.size()), nullptr, nullptr);
    if (!bytes) return 1;
    utf8.resize(static_cast<std::size_t>(bytes));
    const auto loaded = ExperimentLedgerReader(argv[1]).load();
    if (!loaded.success || loaded.ignored_incomplete_tail_bytes) {
        std::cerr << "Cannot load complete snapshot: " << loaded.detail << '\n';
        return 2;
    }
    return lookup(loaded.records, utf8);
}

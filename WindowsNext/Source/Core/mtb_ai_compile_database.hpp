#pragma once
// MTBStudioX Pro — normalized compile_commands ingestion model.
// C++17, header-only. A trusted JSON/host adapter supplies structured entries;
// this layer validates, deduplicates and exposes translation units for AST jobs.
// It deliberately does not parse JSON or execute compiler commands.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace mtb::ai::architecture {

struct CompileCommandInput {
    std::string directory;          // Relative to checkout root.
    std::string file;               // Source file, relative to checkout root.
    std::string compiler;           // Allowlisted executable basename.
    std::vector<std::string> arguments; // argv, not a shell command string.
    std::string output;
    std::string source_revision;
    std::string configuration;      // e.g. Debug, Release, Win64-Debug.
};

struct CompileDatabaseOptions {
    std::size_t max_entries = 16384;
    std::size_t max_arguments_per_entry = 512;
    std::size_t max_argument_bytes = 8192;
    std::size_t max_total_argument_bytes = 64u * 1024u * 1024u;
};

struct CompileDatabaseReport {
    std::size_t entries_seen = 0;
    std::size_t entries_accepted = 0;
    std::size_t duplicate_entries = 0;
    std::size_t rejected_entries = 0;
    std::size_t total_argument_bytes = 0;
    std::vector<std::string> warnings;
};

class CompileDatabase {
    std::string revision_;
    CompileDatabaseOptions options_;
    std::vector<CompileCommandInput> entries_;
    std::size_t argument_bytes_ = 0;

    static bool safe_relative_path(const std::string& path) {
        if (path.empty() || path.size() > 1024 || path.front() == '/' ||
            path.find('\\') != std::string::npos || path.find(':') != std::string::npos)
            return false;
        std::size_t start = 0;
        while (start < path.size()) {
            const auto end = path.find('/', start);
            const auto part = path.substr(start, end == std::string::npos
                ? std::string::npos : end - start);
            if (part.empty() || part == "." || part == "..") return false;
            start = end == std::string::npos ? path.size() : end + 1;
        }
        return true;
    }
    static bool safe_argument(const std::string& arg, std::size_t cap) {
        if (arg.empty() || arg.size() > cap) return false;
        for (const unsigned char c : arg)
            if (c < 0x20 || c == 0x7f) return false;
        return true;
    }
    static bool allowed_compiler(const std::string& compiler) {
        return compiler == "clang++" || compiler == "clang++.exe" ||
            compiler == "clang" || compiler == "clang.exe" ||
            compiler == "g++" || compiler == "g++.exe" ||
            compiler == "cl.exe" || compiler == "clang-cl.exe";
    }
    static bool has_source_argument(const CompileCommandInput& entry) {
        return std::find(entry.arguments.begin(), entry.arguments.end(), entry.file) !=
            entry.arguments.end();
    }

public:
    explicit CompileDatabase(std::string revision, CompileDatabaseOptions options = {})
        : revision_(std::move(revision)), options_(options) {}

    const std::vector<CompileCommandInput>& entries() const noexcept { return entries_; }
    const std::string& source_revision() const noexcept { return revision_; }

    bool add(const CompileCommandInput& entry, std::string* reason = nullptr) {
        auto fail = [&](const char* message) {
            if (reason) *reason = message;
            return false;
        };
        if (revision_.empty() || revision_.size() > 128 ||
            entry.source_revision != revision_)
            return fail("Compile entry source revision mismatch.");
        if (!safe_relative_path(entry.directory) || !safe_relative_path(entry.file))
            return fail("Compile directory and source must be safe checkout-relative paths.");
        if (!allowed_compiler(entry.compiler))
            return fail("Compiler basename is not allowlisted.");
        if (entry.configuration.empty() || entry.configuration.size() > 128)
            return fail("Missing or oversized build configuration.");
        if (!entry.output.empty() && !safe_relative_path(entry.output))
            return fail("Output path must be safe and checkout-relative.");
        if (entry.arguments.empty() || entry.arguments.size() > options_.max_arguments_per_entry)
            return fail("Invalid argument count.");
        std::size_t entry_bytes = 0;
        for (const auto& arg : entry.arguments) {
            if (!safe_argument(arg, options_.max_argument_bytes))
                return fail("Invalid or oversized compiler argument.");
            if (entry_bytes > options_.max_total_argument_bytes - arg.size())
                return fail("Argument byte count overflow.");
            entry_bytes += arg.size();
        }
        if (!has_source_argument(entry))
            return fail("Argument vector must identify the indexed source file.");
        if (entry_bytes > options_.max_total_argument_bytes -
            std::min(argument_bytes_, options_.max_total_argument_bytes))
            return fail("Compile database argument budget exceeded.");
        if (entries_.size() >= options_.max_entries)
            return fail("Compile database entry capacity reached.");

        const auto duplicate = std::find_if(entries_.begin(), entries_.end(),
            [&](const CompileCommandInput& old) {
                return old.directory == entry.directory && old.file == entry.file &&
                    old.configuration == entry.configuration &&
                    old.arguments == entry.arguments && old.compiler == entry.compiler;
            });
        if (duplicate != entries_.end()) {
            if (reason) *reason = "Duplicate compile command.";
            return false;
        }
        entries_.push_back(entry);
        argument_bytes_ += entry_bytes;
        if (reason) reason->clear();
        return true;
    }

    CompileDatabaseReport validate() const {
        CompileDatabaseReport report;
        report.entries_seen = entries_.size();
        report.entries_accepted = entries_.size();
        report.total_argument_bytes = argument_bytes_;
        if (entries_.empty())
            report.warnings.push_back("No translation units were supplied.");
        report.warnings.push_back("Completeness is limited to the supplied compile database and selected configurations.");
        report.warnings.push_back("The host adapter must parse compile_commands.json and resolve absolute paths beneath the trusted checkout before converting them to relative paths.");
        return report;
    }
};

} // namespace mtb::ai::architecture

#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace mtbx::hi::learning {
enum class Outcome : std::uint8_t { Accepted, Rejected, Failed, Superseded, Retired };
enum class ArtifactState : std::uint8_t { Active, ReferenceOnly, Retired };
struct Record {
 std::uint32_t schema_version{1};
 std::string record_id;
 std::string algorithm_id;
 std::string algorithm_version;
 std::string workload_id;
 std::string platform_id;
 std::string evidence_ref;
 std::string replacement_id;
 Outcome outcome{Outcome::Rejected};
 ArtifactState artifact_state{ArtifactState::ReferenceOnly};
 std::string reason;
 std::string lesson;
 std::string limitations;
 std::string restoration_condition;
 std::uint64_t created_at_ns{0};
 bool correctness_verified{false};
};
enum class AppendStatus : std::uint8_t { Appended, InvalidRecord, IoError };
[[nodiscard]] bool valid(const Record&) noexcept;
// Append-only, length-prefixed UTF-8 record with FNV-1a integrity checksum.
// The checksum detects accidental corruption; it is not a cryptographic signature.
[[nodiscard]] AppendStatus append_record(const std::string& path,const Record&) noexcept;
[[nodiscard]] std::string serialize(const Record&);
} // namespace mtbx::hi::learning

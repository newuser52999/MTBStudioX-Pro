#pragma once

#include "voice_audio_storage.hpp"
#include "voice_dialogue_document_codec.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <ios>
#include <istream>
#include <memory>
#include <new>
#include <ostream>
#include <span>
#include <utility>
#include <vector>

namespace mtb::audio {

enum class VoiceDialogueProjectError : std::uint8_t {
    None, ReadFailed, WriteFailed, CapacityExceeded,
    CodecRejected, AssetRejected, DocumentRejected, AllocationFailed
};

struct VoiceDialogueProjectResult {
    VoiceDialogueProjectError error = VoiceDialogueProjectError::None;
    VoiceDialogueCodecError codec_error = VoiceDialogueCodecError::None;
    VoiceStorageError storage_error = VoiceStorageError::None;
    VoiceDialogueDocumentError document_error = VoiceDialogueDocumentError::None;
    VoiceAssetId asset_id = 0U;

    [[nodiscard]] explicit operator bool() const noexcept {
        return error == VoiceDialogueProjectError::None;
    }
};

// The host supplies a binary stream for the dedicated metadata section.
// On write failure a stream may be partially written; write to a staging
// file under the host's atomic project-save operation, never the live file.
// The host separately persists generated WAVs before committing metadata.
[[nodiscard]] inline VoiceDialogueProjectResult write_voice_dialogue_metadata(
    std::ostream& output, const VoiceDialogueSequence& sequence,
    const VoiceAssetRegistry& assets,
    std::span<const VoiceDialogueAssetBinding> bindings)
{
    using enum VoiceDialogueProjectError;
    VoiceDialogueDocument document;
    const auto captured = capture_voice_dialogue_document(sequence, assets, bindings, document);
    if (captured != VoiceDialogueDocumentError::None)
        return {DocumentRejected, VoiceDialogueCodecError::None,
                VoiceStorageError::None, captured};
    VoiceDialogueDocumentCodec::Bytes bytes;
    const auto encoded = VoiceDialogueDocumentCodec::encode(document, bytes);
    if (encoded != VoiceDialogueCodecError::None) return {CodecRejected, encoded};
    try {
        output.write(reinterpret_cast<const char*>(bytes.data()),
                     static_cast<std::streamsize>(bytes.size()));
        return output ? VoiceDialogueProjectResult{} : VoiceDialogueProjectResult{WriteFailed};
    } catch (const std::bad_alloc&) {
        return {AllocationFailed};
    } catch (...) {
        return {WriteFailed};
    }
}

// Consume a dedicated stream through EOF without seeking or trusting an
// unbounded length from disk. Decode changes output only on full success.
[[nodiscard]] inline VoiceDialogueProjectResult read_voice_dialogue_metadata(
    std::istream& input, VoiceDialogueDocument& output)
{
    using enum VoiceDialogueProjectError;
    if (!input.good()) return {ReadFailed};
    try {
        VoiceDialogueDocumentCodec::Bytes bytes;
        std::array<std::uint8_t, 8192U> buffer{};
        while (true) {
            try {
                input.read(reinterpret_cast<char*>(buffer.data()),
                           static_cast<std::streamsize>(buffer.size()));
            } catch (const std::ios_base::failure&) {
                // Streams with failbit exceptions enabled also throw on a
                // normal short final read. Inspect state and gcount below.
                if (!input.eof() || input.bad()) return {ReadFailed};
            }
            if (input.bad() || (input.fail() && !input.eof())) return {ReadFailed};
            const auto count = static_cast<std::size_t>(input.gcount());
            if (count > VoiceDialogueDocumentCodec::max_encoded_bytes - bytes.size())
                return {CapacityExceeded};
            bytes.insert(bytes.end(), buffer.begin(),
                         buffer.begin() + static_cast<std::ptrdiff_t>(count));
            if (input.eof()) break;
            if (count != buffer.size()) return {ReadFailed};
        }
        const auto decoded = VoiceDialogueDocumentCodec::decode(bytes, output);
        return decoded == VoiceDialogueCodecError::None
            ? VoiceDialogueProjectResult{} : VoiceDialogueProjectResult{CodecRejected, decoded};
    } catch (const std::bad_alloc&) {
        return {AllocationFailed};
    } catch (...) {
        return {ReadFailed};
    }
}

// A staged state for a project's dialogue only, not its complete asset catalog.
// It contains only referenced generated WAVs and their explicit line bindings.
// Before allocating new project-wide asset IDs, reconcile the full catalog
// (including unused WAVs). The project owner serializes save/load and swaps the
// staged state only after the rest of the project has also been validated.
struct VoiceDialogueProjectState final {
    VoiceAssetRegistry assets;
    VoiceDialogueSequence sequence;
    std::vector<VoiceDialogueAssetBinding> bindings;
};

[[nodiscard]] inline VoiceDialogueProjectResult stage_voice_dialogue_project(
    std::istream& input, const VoicePersistentAssetStore& store,
    std::unique_ptr<VoiceDialogueProjectState>& destination)
{
    using enum VoiceDialogueProjectError;
    VoiceDialogueDocument document;
    if (const auto read = read_voice_dialogue_metadata(input, document); !read)
        return read;
    try {
        auto candidate = std::make_unique<VoiceDialogueProjectState>();
        candidate->bindings.reserve(document.size());
        for (const auto& record : document) {
            if (record.asset_id == 0U) continue;
            if (!candidate->assets.contains(record.asset_id)) {
                const auto restored = store.restore(record.asset_id, candidate->assets);
                if (restored != VoiceStorageError::None)
                    return {AssetRejected, VoiceDialogueCodecError::None,
                            restored, VoiceDialogueDocumentError::None, record.asset_id};
            }
            candidate->bindings.push_back({record.line_id, record.asset_id});
        }
        const auto restored = restore_voice_dialogue_document(document, candidate->assets,
                                                               candidate->sequence);
        if (restored != VoiceDialogueDocumentError::None)
            return {DocumentRejected, VoiceDialogueCodecError::None,
                    VoiceStorageError::None, restored};
        destination.swap(candidate);
        return {};
    } catch (const std::bad_alloc&) {
        return {AllocationFailed};
    }
}

} // namespace mtb::audio

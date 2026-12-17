#pragma once
#include "clone_output_publisher.hpp"
#include "clone_video_output_validator.hpp"
#include "clone_filesystem_source_reader.hpp"
#include "clone_media_processor_registry.hpp"
#include "clone_media_output_budget.hpp"
#include "clone_source_scanner.hpp"
#include "clone_processing_router.hpp"
#include "clone_staging_budget.hpp"
#include "clone_working_file_store.hpp"
#include "clone_workspace.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace mtb::clone {

enum class PipelineError {
    None, ImportRejected, WorkspaceRejected, FolderSetupFailed,
    SourceReadFailed, StagingRejected, PublishRejected, ProcessingRejected
};

struct PipelineResult {
    PipelineError error = PipelineError::None;
    ImportError import_error = ImportError::None;
    StageError stage_error = StageError::None;
    std::size_t staged_files = 0U;
    std::size_t published_files = 0U;
    [[nodiscard]] explicit operator bool() const noexcept {
        return error == PipelineError::None;
    }
};

// The caller supplies bytes from an already-authorised source. The pipeline
// owns validation, isolated staging, local-first routing and output publication.
using CloneSourceReadFn =
    std::function<bool(const ImportCandidate&, std::vector<std::byte>&)>;

class ClonePipeline final {
public:
    explicit ClonePipeline(CloneFolderLayout layout) : layout_(std::move(layout)) {}

    [[nodiscard]] PipelineResult run(
        const std::vector<ImportCandidate>& candidates,
        const CloneSourceReadFn& read_source,
        const ImportPolicy& import_policy = {},
        const CloneMediaProcessorRegistry* media_processors = nullptr) const
    {
        PipelineResult result;
        const ImportPlan plan = CloneSourceImporter::plan(candidates, import_policy);
        if (!plan) {
            result.error = PipelineError::ImportRejected;
            result.import_error = plan.error;
            return result;
        }
        if (!read_source) {
            result.error = PipelineError::SourceReadFailed;
            return result;
        }
        if (CloneFolderManager(layout_).ensure_created() != FolderCreateError::None) {
            result.error = PipelineError::FolderSetupFailed;
            return result;
        }

        CloneOptions options;
        options.processing = CloneProcessingRouter::local_first_default_policy();
        options.cleanup_temporary_sources = false;
        options.prompt = "Local deterministic Clone Mode processing";
        const ProcessingPolicy processing_policy = options.processing;
        CloneWorkspace workspace;
        if (workspace.configure(std::move(options)) != WorkspaceError::None) {
            result.error = PipelineError::WorkspaceRejected;
            return result;
        }
        for (const auto& candidate : candidates) {
            SourceItem source;
            source.source_id = candidate.relative_path;
            source.display_name = candidate.relative_path;
            source.media_type = std::string(component_name(component_for(
                CloneSourceImporter::classify(candidate.relative_path))));
            source.user_authorised = candidate.user_authorised;
            if (workspace.add_source(std::move(source)) != WorkspaceError::None) {
                result.error = PipelineError::WorkspaceRejected;
                return result;
            }
        }
        if (workspace.mark_analysed() != WorkspaceError::None ||
            workspace.mark_planned() != WorkspaceError::None ||
            workspace.begin_transform() != WorkspaceError::None) {
            result.error = PipelineError::WorkspaceRejected;
            return result;
        }

        MediaOutputBudget budget(import_policy.max_file_bytes, import_policy.max_total_bytes);
        std::vector<std::pair<std::string, std::uint64_t>> staged_outputs;
        staged_outputs.reserve(plan.files.size());
        CloneWorkingFileStore store(layout_);
        CloneOutputPublisher publisher(layout_);

        for (const auto& candidate : candidates) {
            std::vector<std::byte> bytes;
            bool read_ok = false;
            try { read_ok = read_source(candidate, bytes); } catch (...) {}
            if (!read_ok || bytes.size() != candidate.size_bytes) {
                result.error = PipelineError::SourceReadFailed;
                return result;
            }

            const auto file_kind = CloneSourceImporter::classify(candidate.relative_path);
            if (CloneMediaProcessorRegistry::requires_provider(file_kind)) {
                if (media_processors == nullptr) {
                    result.error = PipelineError::ProcessingRejected;
                    return result;
                }
                const MediaProcessRequest media_request{
                    CloneMediaProcessorRegistry::processor_kind(file_kind),
                    candidate.relative_path};
                const auto media_result = media_processors->process(media_request, bytes);
                if (!media_result) {
                    result.error = PipelineError::ProcessingRejected;
                    return result;
                }
                bytes = media_result.output;
                if (file_kind == ImportedFileKind::Video &&
                    CloneVideoOutputValidator::validate(candidate.relative_path, bytes) !=
                        VideoValidationError::None) {
                    result.error = PipelineError::ProcessingRejected;
                    return result;
                }
            }
            const auto component = component_for(file_kind);
            ProcessingTaskRequest request;
            request.component = component;
            request.relative_path = candidate.relative_path;
            request.source_bytes = candidate.size_bytes;
            // The router runs only registered work. Here that is the local step
            // done above: a registered media transform, or an exact copy.
            ProcessingRouterConfig local_only;
            const auto produced_bytes = static_cast<std::uint64_t>(bytes.size());
            local_only.local_no_ai_handler =
                [produced_bytes](const ProcessingTaskRequest& task) {
                    ProcessingTaskOutput done;
                    done.succeeded = true;
                    done.estimated_output_bytes = produced_bytes;
                    done.generated_summary = "Local no-AI processing of " +
                                             task.relative_path;
                    return done;
                };
            const auto processed = CloneProcessingRouter{local_only}.execute_task(
                processing_policy, request);
            if (!processed.succeeded) {
                result.error = PipelineError::ProcessingRejected;
                return result;
            }

            const auto output_size = static_cast<std::uint64_t>(bytes.size());
            if (budget.begin(candidate.relative_path, output_size) != MediaBudgetError::None) {
                result.error = PipelineError::StagingRejected;
                return result;
            }
            const auto sink = [&](std::span<const std::byte> chunk) {
                return store.write(candidate.relative_path, chunk,
                    static_cast<std::uint64_t>(bytes.size())) == StageFileError::None;
            };
            const auto write_error = budget.write(bytes, sink);
            if (write_error != MediaBudgetError::None ||
                budget.end() != MediaBudgetError::None) {
                result.error = PipelineError::StagingRejected;
                return result;
            }
            staged_outputs.emplace_back(candidate.relative_path, output_size);
            ++result.staged_files;
        }

        if (budget.finish() != MediaBudgetError::None ||
            workspace.begin_validation() != WorkspaceError::None) {
            result.error = PipelineError::StagingRejected;
            result.stage_error = StageError::Incomplete;
            return result;
        }
        for (const auto& file : staged_outputs) {
            const auto published = publisher.publish(file.first, file.second);
            if (published != PublishError::None) {
                result.error = PipelineError::PublishRejected;
                return result;
            }
            ++result.published_files;
        }
        if (workspace.complete_validation(true, true) != WorkspaceError::None) {
            result.error = PipelineError::WorkspaceRejected;
            return result;
        }
        return result;
    }


    // One-call filesystem entry point. The user-selected source root is the
    // authorization boundary; scanning and reading enforce the same import policy.
    [[nodiscard]] PipelineResult run_from_directory(
        const std::filesystem::path& source_root,
        const ImportPolicy& import_policy = {},
        const CloneMediaProcessorRegistry* media_processors = nullptr) const
    {
        const auto scan = CloneSourceScanner{}.scan(source_root, import_policy);
        if (!scan) {
            PipelineResult result;
            result.error = PipelineError::ImportRejected;
            result.import_error = scan.error;
            return result;
        }
        const FilesystemCloneSourceReader reader(source_root, import_policy.max_file_bytes);
        return run(scan.candidates,
            [&reader](const ImportCandidate& candidate,
                      std::vector<std::byte>& bytes) {
                return reader(candidate, bytes);
            }, import_policy, media_processors);
    }

private:
    static Component component_for(ImportedFileKind kind) noexcept {
        switch (kind) {
        case ImportedFileKind::SourceCode: return Component::Code;
        case ImportedFileKind::ThreeDModel: return Component::Models3D;
        case ImportedFileKind::StageOrImage: return Component::Stages;
        case ImportedFileKind::Animation: return Component::Movements;
        case ImportedFileKind::Video: return Component::Movies;
        case ImportedFileKind::Audio: return Component::Sounds;
        default: return Component::Gui;
        }
    }

    CloneFolderLayout layout_;
};

} // namespace mtb::clone

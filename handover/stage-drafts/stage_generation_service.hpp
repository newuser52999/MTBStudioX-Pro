#pragma once

#include "stage_cpu_provider_bundle.hpp"
#include "stage_generation_coordinator.hpp"

#include <cstdint>
#include <memory>
#include <mutex>
#include <stop_token>
#include <string>
#include <utility>

namespace mtb::stage {

enum class StageServiceState : std::uint8_t {
    Idle,
    Configuring,
    Generating,
    Cancelling,
    Completed,
    Cancelled,
    Failed
};

enum class StageServiceStatus : std::uint8_t {
    Success,
    Busy,
    InvalidConfiguration,
    InvalidRequest,
    Cancelled,
    GenerationFailed,
    ProviderException
};

struct StageServiceResult {
    StageServiceStatus status =
        StageServiceStatus::GenerationFailed;

    StageCoordinatorResult generation{};

    [[nodiscard]] bool success() const noexcept {
        return status == StageServiceStatus::Success &&
               generation.success();
    }
};

struct StageServiceSnapshot {
    StageServiceState state =
        StageServiceState::Idle;

    std::uint64_t generation_count = 0;
    std::uint64_t successful_count = 0;
    std::uint64_t cancelled_count = 0;
    std::uint64_t failed_count = 0;

    [[nodiscard]] constexpr bool busy() const noexcept {
        using enum StageServiceState;

        return state == Configuring ||
               state == Generating ||
               state == Cancelling;
    }
};

class StageGenerationService final {
public:
    StageGenerationService()
        : providers_(
            std::make_unique<CpuStageProviderBundle>())
    {
    }

    StageGenerationService(
        const StageGenerationService&) = delete;

    StageGenerationService& operator=(
        const StageGenerationService&) = delete;

    StageGenerationService(
        StageGenerationService&&) = delete;

    StageGenerationService& operator=(
        StageGenerationService&&) = delete;

    [[nodiscard]] StageServiceSnapshot snapshot() const {
        const std::scoped_lock lock(mutex_);
        return snapshot_;
    }

    [[nodiscard]] bool busy() const {
        const std::scoped_lock lock(mutex_);
        return snapshot_.busy();
    }

    // Transactional provider configuration.
    // The existing bundle remains unchanged on failure.

    [[nodiscard]] StageServiceStatus configure(
        CpuStageProviderSettings settings)
    {
        {
            const std::scoped_lock lock(mutex_);

            if (snapshot_.busy()) {
                return StageServiceStatus::Busy;
            }

            snapshot_.state =
                StageServiceState::Configuring;
        }

        try {
            if (!settings.valid()) {
                finish_configuration(false);

                return StageServiceStatus::
                    InvalidConfiguration;
            }

            auto pending =
                std::make_unique<
                    CpuStageProviderBundle>();

            if (!pending->configure(
                    std::move(settings)) ||
                !pending->valid()) {

                finish_configuration(false);

                return StageServiceStatus::
                    InvalidConfiguration;
            }

            {
                const std::scoped_lock lock(mutex_);

                providers_.swap(pending);

                snapshot_.state =
                    StageServiceState::Idle;
            }

            return StageServiceStatus::Success;

        } catch (...) {

            finish_configuration(false);

            return StageServiceStatus::
                ProviderException;
        }
    }

    // Cancellation callbacks run outside the mutex.
    [[nodiscard]] bool cancel()
    {
        std::stop_source source{
            std::nostopstate
        };

        {
            const std::scoped_lock lock(mutex_);

            if (snapshot_.state !=
                    StageServiceState::Generating &&
                snapshot_.state !=
                    StageServiceState::Cancelling) {
                return false;
            }

            snapshot_.state =
                StageServiceState::Cancelling;

            source = cancellation_;
        }

        return source.request_stop();
    }

    template<StageAssetDatabase Database>
    [[nodiscard]] StageServiceResult generate(
        const Database& database,
        const StageCoordinatorSettings& settings,
        std::string stage_id,
        std::string stage_name,
        std::stop_token external_stop = {})
    {
        StageServiceResult output{};

        if (external_stop.stop_requested()) {
            output.status =
                StageServiceStatus::Cancelled;

            return output;
        }

        if (stage_id.empty() ||
            stage_name.empty() ||
            !settings.valid() ||
            !settings.dependencies_valid()) {

            output.status =
                StageServiceStatus::InvalidRequest;

            return output;
        }

        std::stop_source source{
            std::nostopstate
        };

        try {
            source = std::stop_source{};
        } catch (...) {
            output.status =
                StageServiceStatus::
                    ProviderException;

            return output;
        }

        CpuStageProviderBundle* active = nullptr;

        {
            const std::scoped_lock lock(mutex_);

            if (snapshot_.busy()) {
                output.status =
                    StageServiceStatus::Busy;

                return output;
            }

            if (!providers_ ||
                !providers_->valid()) {

                output.status =
                    StageServiceStatus::
                        InvalidConfiguration;

                return output;
            }

            cancellation_ = source;

            active = providers_.get();

            snapshot_.state =
                StageServiceState::Generating;

            ++snapshot_.generation_count;
        }

        try {
            const std::stop_callback external_callback(
                external_stop,
                [&source]() noexcept {
                    source.request_stop();
                });

            const auto stop =
                source.get_token();

            if (stop.stop_requested()) {

                output.status =
                    StageServiceStatus::Cancelled;

            } else {

                StageProviderSet provider_set{
                    active->terrain(),
                    active->climate(),
                    active->water(),
                    active->biome(),
                    active->weather(),
                    active->vegetation(),
                    active->structures(),
                    active->assets(),
                    active->navigation(),
                    active->lighting(),
                    database
                };

                output.generation =
                    StageGenerationCoordinator::generate(
                        provider_set,
                        settings,
                        std::move(stage_id),
                        std::move(stage_name),
                        stop);

                if (output.generation.success()) {

                    output.status =
                        StageServiceStatus::Success;

                } else if (
                    output.generation.status ==
                        CoordinatorStatus::Cancelled) {

                    output.status =
                        StageServiceStatus::Cancelled;

                } else if (
                    output.generation.status ==
                        CoordinatorStatus::
                            ProviderException) {

                    output.status =
                        StageServiceStatus::
                            ProviderException;

                } else {

                    output.status =
                        StageServiceStatus::
                            GenerationFailed;
                }
            }

        } catch (...) {

            output.status =
                StageServiceStatus::
                    ProviderException;
        }

        finish_generation(output.status);

        return output;
    }

    [[nodiscard]] bool reset_state()
    {
        const std::scoped_lock lock(mutex_);

        if (snapshot_.busy()) {
            return false;
        }

        snapshot_.state =
            StageServiceState::Idle;

        return true;
    }

    [[nodiscard]] bool reset_statistics()
    {
        const std::scoped_lock lock(mutex_);

        if (snapshot_.busy()) {
            return false;
        }

        snapshot_.generation_count = 0;
        snapshot_.successful_count = 0;
        snapshot_.cancelled_count = 0;
        snapshot_.failed_count = 0;

        return true;
    }

private:
    void finish_configuration(bool success)
    {
        const std::scoped_lock lock(mutex_);

        snapshot_.state =
            success
                ? StageServiceState::Idle
                : StageServiceState::Failed;
    }

    void finish_generation(
        StageServiceStatus status)
    {
        const std::scoped_lock lock(mutex_);

        using enum StageServiceStatus;

        switch (status) {
            case Success:
                snapshot_.state =
                    StageServiceState::Completed;

                ++snapshot_.successful_count;
                break;

            case Cancelled:
                snapshot_.state =
                    StageServiceState::Cancelled;

                ++snapshot_.cancelled_count;
                break;

            case Busy:
            case InvalidConfiguration:
            case InvalidRequest:
            case GenerationFailed:
            case ProviderException:
                snapshot_.state =
                    StageServiceState::Failed;

                ++snapshot_.failed_count;
                break;
        }

        cancellation_ =
            std::stop_source{
                std::nostopstate
            };
    }

    mutable std::mutex mutex_;

    std::unique_ptr<CpuStageProviderBundle>
        providers_;

    std::stop_source cancellation_{
        std::nostopstate
    };

    StageServiceSnapshot snapshot_{};
};

} // namespace mtb::stage

#pragma once

#include "voice_speech_provider.hpp"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>

namespace mtb::audio::voice_pipeline {

using VoiceJobId = std::uint64_t;

enum class VoiceJobState : std::uint8_t {
    Queued,
    Running,
    Completed,
    Cancelled,
    Failed
};

[[nodiscard]] constexpr std::string_view
voice_job_state_name(VoiceJobState state) noexcept
{
    using enum VoiceJobState;

    switch (state) {
        case Queued: return "Queued";
        case Running: return "Running";
        case Completed: return "Completed";
        case Cancelled: return "Cancelled";
        case Failed: return "Failed";
    }

    return "Unknown";
}

struct VoiceJobSnapshot {
    VoiceJobId id = 0U;
    VoiceJobState state = VoiceJobState::Queued;
    SpeechError error = SpeechError::None;
    float progress = 0.0f;

    [[nodiscard]] constexpr bool terminal()
        const noexcept
    {
        return state == VoiceJobState::Completed ||
               state == VoiceJobState::Cancelled ||
               state == VoiceJobState::Failed;
    }

    [[nodiscard]] constexpr bool operator==(
        const VoiceJobSnapshot&) const noexcept =
        default;
};

template<SpeechGenerationProvider Provider>
class VoiceGenerationQueue final {
private:
    struct Job {
        VoiceJobId id = 0U;
        SpeechRequest request;
        SpeechGenerationControl control;

        VoiceJobState state =
            VoiceJobState::Queued;

        SpeechResult result;
    };

public:
    static constexpr std::size_t max_jobs = 32U;

    explicit VoiceGenerationQueue(
        Provider& provider)
        : service_(provider),
          worker_([this] {
              active_worker_ = this;
              run();
              active_worker_ = nullptr;
          })
    {
    }

    ~VoiceGenerationQueue() {
        shutdown();
    }

    VoiceGenerationQueue(
        const VoiceGenerationQueue&) = delete;

    VoiceGenerationQueue& operator=(
        const VoiceGenerationQueue&) = delete;

    VoiceGenerationQueue(
        VoiceGenerationQueue&&) = delete;

    VoiceGenerationQueue& operator=(
        VoiceGenerationQueue&&) = delete;

    [[nodiscard]] VoiceJobId submit(
        SpeechRequest request)
    {
        if (request.text.size() >
                VoiceSpeechService<Provider>::
                    max_text_bytes ||
            request.voice_id.size() >
                VoiceSpeechService<Provider>::
                    max_voice_id_bytes ||
            request.language.size() >
                VoiceSpeechService<Provider>::
                    max_language_bytes) {
            return 0U;
        }

        std::lock_guard lock(mutex_);

        constexpr auto max_id =
            (std::numeric_limits<VoiceJobId>::max)();

        if (stopping_ ||
            jobs_.size() >= max_jobs ||
            next_id_ == 0U ||
            next_id_ == max_id) {
            return 0U;
        }

        try {
            auto job = std::make_shared<Job>();

            job->id = next_id_;
            job->request = std::move(request);

            jobs_.emplace(job->id, job);

            try {
                pending_.push_back(job);
            }
            catch (...) {
                jobs_.erase(job->id);
                return 0U;
            }

            ++next_id_;

            work_condition_.notify_one();

            return job->id;
        }
        catch (...) {
            return 0U;
        }
    }

    [[nodiscard]] bool cancel(VoiceJobId id) {
        if (id == 0U) {
            return false;
        }

        bool transitioned = false;

        {
            std::lock_guard lock(mutex_);

            const auto it = jobs_.find(id);

            if (it == jobs_.end()) {
                return false;
            }

            auto& job = *it->second;

            if (terminal(job.state)) {
                return false;
            }

            job.control.cancel();

            if (job.state == VoiceJobState::Queued) {
                job.state = VoiceJobState::Cancelled;

                job.result = {
                    SpeechError::Cancelled,
                    nullptr
                };

                if (const auto pending =
                        std::ranges::find_if(
                            pending_,
                            [id](const auto& item) {
                                return item->id == id;
                            });
                    pending != pending_.end()) {
                    pending_.erase(pending);
                }

                transitioned = true;
            }
        }

        if (transitioned) {
            completion_condition_.notify_all();
        }

        return true;
    }

    [[nodiscard]]
    std::optional<VoiceJobSnapshot> snapshot(
        VoiceJobId id) const
    {
        if (id == 0U) {
            return std::nullopt;
        }

        std::lock_guard lock(mutex_);

        const auto it = jobs_.find(id);

        if (it == jobs_.end()) {
            return std::nullopt;
        }

        return make_snapshot(*it->second);
    }

    template<class Rep, class Period>
    [[nodiscard]]
    std::optional<VoiceJobSnapshot> wait_for(
        VoiceJobId id,
        std::chrono::duration<Rep, Period> timeout)
        const
    {
        if (id == 0U) {
            return std::nullopt;
        }

        std::unique_lock lock(mutex_);

        const auto it = jobs_.find(id);

        if (it == jobs_.end()) {
            return std::nullopt;
        }

        const auto job = it->second;

        completion_condition_.wait_for(
            lock, timeout, [&job] {
                return terminal(job->state);
            });

        return make_snapshot(*job);
    }

    [[nodiscard]]
    std::optional<SpeechResult> take_result(
        VoiceJobId id)
    {
        if (id == 0U) {
            return std::nullopt;
        }

        std::lock_guard lock(mutex_);

        const auto it = jobs_.find(id);

        if (it == jobs_.end() ||
            !terminal(it->second->state)) {
            return std::nullopt;
        }

        auto result =
            std::move(it->second->result);

        jobs_.erase(it);

        return result;
    }

    [[nodiscard]] std::size_t size() const {
        std::lock_guard lock(mutex_);
        return jobs_.size();
    }

    [[nodiscard]] std::size_t pending_count() const {
        std::lock_guard lock(mutex_);
        return pending_.size();
    }

    [[nodiscard]] bool busy() const {
        std::lock_guard lock(mutex_);

        for (const auto& entry : jobs_) {
            if (!terminal(entry.second->state)) {
                return true;
            }
        }

        return false;
    }

    void shutdown() {
        {
            std::lock_guard lock(mutex_);

            stopping_ = true;

            for (auto& entry : jobs_) {
                auto& job = *entry.second;

                if (!terminal(job.state)) {
                    job.control.cancel();
                }

                if (job.state ==
                    VoiceJobState::Queued) {

                    job.state =
                        VoiceJobState::Cancelled;

                    job.result = {
                        SpeechError::Cancelled,
                        nullptr
                    };
                }
            }

            pending_.clear();
        }

        work_condition_.notify_all();
        completion_condition_.notify_all();

        // A provider running on this queue can request shutdown, but
        // must not join itself or wait on an external caller's join lock.
        if (active_worker_ == this) {
            return;
        }

        // std::thread::join and joinable are not safe to call concurrently
        // on the same thread object. Do not hold the job mutex while joining.
        std::lock_guard join_lock(join_mutex_);
        if (worker_.joinable()) {
            worker_.join();
        }
    }

private:
    [[nodiscard]] static constexpr bool terminal(
        VoiceJobState state) noexcept
    {
        return state == VoiceJobState::Completed ||
               state == VoiceJobState::Cancelled ||
               state == VoiceJobState::Failed;
    }

    [[nodiscard]] static VoiceJobSnapshot
    make_snapshot(const Job& job) noexcept
    {
        return VoiceJobSnapshot{
            job.id,
            job.state,
            job.result.error,
            job.control.progress()
        };
    }

    void run() {
        for (;;) {
            std::shared_ptr<Job> job;

            {
                std::unique_lock lock(mutex_);

                work_condition_.wait(lock, [this] {
                    return stopping_ ||
                           !pending_.empty();
                });

                if (stopping_) {
                    return;
                }

                job = std::move(pending_.front());
                pending_.pop_front();

                if (terminal(job->state)) {
                    continue;
                }

                job->state =
                    VoiceJobState::Running;
            }

            SpeechResult result;

            try {
                result = service_.generate(
                    job->request,
                    job->control);
            }
            catch (...) {
                result = {
                    SpeechError::GenerationFailed,
                    nullptr
                };
            }

            {
                std::lock_guard lock(mutex_);

                if (job->control.cancelled() ||
                    result.error ==
                        SpeechError::Cancelled) {

                    job->state =
                        VoiceJobState::Cancelled;

                    job->result = {
                        SpeechError::Cancelled,
                        nullptr
                    };
                }
                else if (result) {
                    job->state =
                        VoiceJobState::Completed;

                    job->result = std::move(result);
                }
                else {
                    job->state =
                        VoiceJobState::Failed;

                    job->result = std::move(result);
                }
            }

            completion_condition_.notify_all();
        }
    }

    VoiceSpeechService<Provider> service_;

    mutable std::mutex mutex_;
    mutable std::condition_variable work_condition_;
    mutable std::condition_variable
        completion_condition_;

    std::unordered_map<
        VoiceJobId,
        std::shared_ptr<Job>> jobs_;

    std::deque<std::shared_ptr<Job>> pending_;

    VoiceJobId next_id_ = 1U;
    bool stopping_ = false;

    inline static thread_local const VoiceGenerationQueue* active_worker_ = nullptr;
    std::mutex join_mutex_;

    // Must be constructed after all shared state.
    std::thread worker_;
};

} // namespace mtb::audio::voice_pipeline

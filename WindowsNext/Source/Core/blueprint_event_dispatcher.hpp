#pragma once
// Shared Core Blueprint runtime event dispatcher and cross-studio routing.
// C++20, header-only, local-first.

#include "blueprint_execution_queue.hpp"
#include "blueprint_graph_scheduler.hpp"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace mtb::blueprint {

using EventSubscriptionId = std::uint64_t;

enum class EventDispatchStatus : std::uint8_t {
    Dispatched,
    Queued,
    IgnoredNoSubscribers,
    InvalidEvent,
    DepthLimitExceeded,
    QueueCapacityExceeded,
    PartialFailure,
    Failed
};

[[nodiscard]] constexpr std::string_view event_dispatch_status_name(
    const EventDispatchStatus status) noexcept
{
    switch (status) {
    case EventDispatchStatus::Dispatched:
        return "Dispatched";
    case EventDispatchStatus::Queued:
        return "Queued";
    case EventDispatchStatus::IgnoredNoSubscribers:
        return "IgnoredNoSubscribers";
    case EventDispatchStatus::InvalidEvent:
        return "InvalidEvent";
    case EventDispatchStatus::DepthLimitExceeded:
        return "DepthLimitExceeded";
    case EventDispatchStatus::QueueCapacityExceeded:
        return "QueueCapacityExceeded";
    case EventDispatchStatus::PartialFailure:
        return "PartialFailure";
    case EventDispatchStatus::Failed:
        return "Failed";
    }
    return "Unknown";
}

enum class EventDeliveryMode : std::uint8_t {
    QueuedNodeTrigger,
    ImmediateCallback,
    Both
};

struct BlueprintRuntimeEvent {
    std::string event_name{};
    StudioDomain source_domain = StudioDomain::Core;
    GraphId source_graph_id = 0;
    NodeId source_node_id = 0;
    std::optional<GraphId> target_graph_filter = std::nullopt;
    ExecutionPriority priority = ExecutionPriority::Normal;
    std::uint32_t delay_ticks = 0;
    std::uint32_t event_depth = 0;
    std::vector<RuntimeValue> payload{};
};

using EventListenerCallback =
    std::function<void(const BlueprintRuntimeEvent&)>;

struct EventSubscriptionSpec {
    std::string event_name{};
    std::optional<StudioDomain> domain_filter = std::nullopt;
    GraphId target_graph_id = 0;
    NodeId target_node_id = 0;
    std::string target_node_type_id{};
    ExecutionPriority priority_override = ExecutionPriority::Normal;
    bool use_event_priority = true;
    EventDeliveryMode delivery_mode = EventDeliveryMode::QueuedNodeTrigger;
    bool one_shot = false;
    bool enabled = true;
    EventListenerCallback callback{};
};

struct EventDispatcherOptions {
    std::size_t max_subscriptions = 4'096U;
    std::size_t max_event_name_bytes = 128U;
    std::size_t max_type_id_bytes = 128U;
    std::size_t max_payload_values = 64U;
    std::size_t max_deferred_events = 4'096U;
    std::uint32_t max_event_cascade_depth = 32U;
};

struct EventDispatchReport {
    EventDispatchStatus status = EventDispatchStatus::Dispatched;
    std::size_t matched_subscriptions = 0;
    std::size_t nodes_queued = 0;
    std::size_t callbacks_invoked = 0;
    std::size_t callback_exceptions = 0;
    std::size_t queue_rejections = 0;
    std::size_t one_shot_removed = 0;
};

struct EventDispatcherSnapshot {
    std::size_t active_subscriptions = 0;
    std::size_t deferred_events = 0;
    std::uint64_t total_events_published = 0;
    std::uint64_t total_events_deferred = 0;
    std::uint64_t total_deliveries = 0;
    std::uint64_t total_callback_exceptions = 0;
    std::uint64_t total_depth_blocked = 0;
    std::uint64_t total_dropped = 0;
};

class BlueprintEventDispatcher final {
public:
    explicit BlueprintEventDispatcher(
        const EventDispatcherOptions& options = {}) noexcept
        : options_(sanitize_options(options))
    {
    }

    BlueprintEventDispatcher(const BlueprintEventDispatcher&) = delete;
    BlueprintEventDispatcher& operator=(const BlueprintEventDispatcher&) = delete;
    BlueprintEventDispatcher(BlueprintEventDispatcher&&) = delete;
    BlueprintEventDispatcher& operator=(BlueprintEventDispatcher&&) = delete;

    [[nodiscard]] std::optional<EventSubscriptionId> subscribe(
        EventSubscriptionSpec spec)
    {
        if (!valid_subscription(spec)) {
            return std::nullopt;
        }

        std::scoped_lock lock(mutex_);
        if (by_id_.size() >= options_.max_subscriptions) {
            return std::nullopt;
        }

        // Never recycle a subscription identity within this dispatcher.
        // Exhaustion must reject new subscriptions instead of aliasing an ID.
        if (next_subscription_id_ == (std::numeric_limits<EventSubscriptionId>::max)()) {
            return std::nullopt;
        }
        const EventSubscriptionId id = ++next_subscription_id_;

        auto entry = std::make_shared<SubscriptionEntry>();
        entry->id = id;
        entry->spec = std::move(spec);
        entry->enabled.store(entry->spec.enabled, std::memory_order_relaxed);

        by_event_[entry->spec.event_name].push_back(id);
        by_id_.emplace(id, std::move(entry));
        return id;
    }

    [[nodiscard]] std::optional<EventSubscriptionId> subscribe_node(
        std::string event_name,
        const GraphId target_graph_id,
        const NodeId target_node_id,
        std::string target_node_type_id = {},
        const std::optional<StudioDomain> domain_filter = std::nullopt,
        const bool one_shot = false)
    {
        EventSubscriptionSpec spec;
        spec.event_name = std::move(event_name);
        spec.domain_filter = domain_filter;
        spec.target_graph_id = target_graph_id;
        spec.target_node_id = target_node_id;
        spec.target_node_type_id = std::move(target_node_type_id);
        spec.delivery_mode = EventDeliveryMode::QueuedNodeTrigger;
        spec.one_shot = one_shot;
        return subscribe(std::move(spec));
    }

    [[nodiscard]] std::optional<EventSubscriptionId> subscribe_callback(
        std::string event_name,
        EventListenerCallback callback,
        const std::optional<StudioDomain> domain_filter = std::nullopt,
        const bool one_shot = false)
    {
        EventSubscriptionSpec spec;
        spec.event_name = std::move(event_name);
        spec.domain_filter = domain_filter;
        spec.delivery_mode = EventDeliveryMode::ImmediateCallback;
        spec.one_shot = one_shot;
        spec.callback = std::move(callback);
        return subscribe(std::move(spec));
    }

    bool unsubscribe(const EventSubscriptionId id)
    {
        if (id == 0U) {
            return false;
        }
        std::scoped_lock lock(mutex_);
        return erase_subscription_locked(id);
    }

    std::size_t unsubscribe_graph(const GraphId graph_id)
    {
        if (graph_id == 0U) {
            return 0U;
        }
        std::vector<EventSubscriptionId> to_remove;
        std::scoped_lock lock(mutex_);
        for (const auto& [id, entry] : by_id_) {
            if (entry->spec.target_graph_id == graph_id) {
                to_remove.push_back(id);
            }
        }
        for (const EventSubscriptionId id : to_remove) {
            (void)erase_subscription_locked(id);
        }
        return to_remove.size();
    }

    bool set_subscription_enabled(
        const EventSubscriptionId id,
        const bool enabled)
    {
        if (id == 0U) {
            return false;
        }
        std::scoped_lock lock(mutex_);
        const auto it = by_id_.find(id);
        if (it == by_id_.end()) {
            return false;
        }
        it->second->enabled.store(enabled, std::memory_order_relaxed);
        return true;
    }

    EventDispatchReport publish(
        const BlueprintRuntimeEvent& incoming,
        BlueprintExecutionQueue* queue = nullptr,
        BlueprintGraphScheduler* scheduler = nullptr)
    {
        EventDispatchReport report;
        if (!valid_event(incoming)) {
            report.status = EventDispatchStatus::InvalidEvent;
            return report;
        }

        // A callback cannot restart a synchronous cascade by supplying zero.
        // Widen before incrementing to avoid wraparound at UINT32_MAX.
        std::uint64_t depth = incoming.event_depth;
        if (active_depth_ != nullptr) {
            depth = (std::max)(depth, std::uint64_t{*active_depth_} + 1U);
        }
        if (depth > options_.max_event_cascade_depth) {
            std::scoped_lock lock(mutex_);
            total_depth_blocked_ = saturating_add(total_depth_blocked_, 1U);
            report.status = EventDispatchStatus::DepthLimitExceeded;
            return report;
        }

        const auto effective_depth = static_cast<std::uint32_t>(depth);
        std::optional<BlueprintRuntimeEvent> normalized;
        if (effective_depth != incoming.event_depth) {
            normalized.emplace(incoming);
            normalized->event_depth = effective_depth;
        }
        const BlueprintRuntimeEvent& event = normalized ? *normalized : incoming;
        const CascadeScope cascade(effective_depth);

        std::vector<std::shared_ptr<SubscriptionEntry>> matches;
        {
            std::scoped_lock lock(mutex_);
            total_events_published_ =
                saturating_add(total_events_published_, 1U);

            collect_matches_locked(event.event_name, event, matches);
            if (event.event_name != "*") {
                collect_matches_locked("*", event, matches);
            }

            for (const auto& sub : matches) {
                if (sub->spec.one_shot) {
                    if (erase_subscription_locked(sub->id)) {
                        ++report.one_shot_removed;
                    }
                }
            }
        }

        report.matched_subscriptions = matches.size();
        if (matches.empty()) {
            report.status = EventDispatchStatus::IgnoredNoSubscribers;
            return report;
        }

        for (const auto& sub : matches) {
            const bool wants_node =
                sub->spec.delivery_mode == EventDeliveryMode::QueuedNodeTrigger ||
                sub->spec.delivery_mode == EventDeliveryMode::Both;
            const bool wants_cb =
                sub->spec.delivery_mode == EventDeliveryMode::ImmediateCallback ||
                sub->spec.delivery_mode == EventDeliveryMode::Both;

            if (wants_node && queue != nullptr) {
                const ExecutionPriority prio = sub->spec.use_event_priority
                    ? event.priority
                    : sub->spec.priority_override;

                bool queued_ok = false;
                if (scheduler != nullptr)
                {
                    const auto sres = scheduler->schedule_node(
                        sub->spec.target_graph_id,
                        sub->spec.target_node_id,
                        *queue,
                        event.payload,
                        event.source_node_id,
                        event.event_depth,
                        event.delay_ticks,
                        prio);
                    queued_ok = static_cast<bool>(sres);
                } else {
                    QueuedNodeTask task;
                    task.graph_id = sub->spec.target_graph_id;
                    task.node_id = sub->spec.target_node_id;
                    task.node_type_id = sub->spec.target_node_type_id;
                    task.priority = prio;
                    task.delay_ticks = event.delay_ticks;
                    task.source_node_id = event.source_node_id;
                    task.depth = event.event_depth;
                    task.inputs = event.payload;
                    queued_ok = static_cast<bool>(queue->enqueue(std::move(task)));
                }

                if (queued_ok) {
                    ++report.nodes_queued;
                } else {
                    ++report.queue_rejections;
                }
            } else if (wants_node && queue == nullptr) {
                ++report.queue_rejections;
            }

            if (wants_cb && sub->spec.callback) {
                ++report.callbacks_invoked;
                try {
                    sub->spec.callback(event);
                } catch (...) {
                    ++report.callback_exceptions;
                }
            }
        }

        {
            std::scoped_lock lock(mutex_);
            total_deliveries_ = saturating_add(
                total_deliveries_,
                static_cast<std::uint64_t>(
                    report.nodes_queued + report.callbacks_invoked));
            total_callback_exceptions_ = saturating_add(
                total_callback_exceptions_,
                static_cast<std::uint64_t>(report.callback_exceptions));
            total_dropped_ = saturating_add(
                total_dropped_,
                static_cast<std::uint64_t>(report.queue_rejections));
        }

        if (report.callback_exceptions > 0U || report.queue_rejections > 0U) {
            const std::size_t successes =
                report.nodes_queued +
                (report.callbacks_invoked - report.callback_exceptions);
            report.status = successes > 0U
                ? EventDispatchStatus::PartialFailure
                : EventDispatchStatus::Failed;
        } else {
            report.status = EventDispatchStatus::Dispatched;
        }

        return report;
    }

    [[nodiscard]] bool enqueue_event(BlueprintRuntimeEvent event)
    {
        if (!valid_event(event)) {
            return false;
        }
        std::scoped_lock lock(mutex_);
        if (deferred_events_.size() >= options_.max_deferred_events) {
            total_dropped_ = saturating_add(total_dropped_, 1U);
            return false;
        }
        deferred_events_.push_back(std::move(event));
        total_events_deferred_ = saturating_add(total_events_deferred_, 1U);
        return true;
    }

    std::size_t flush_deferred(
        BlueprintExecutionQueue* queue = nullptr,
        BlueprintGraphScheduler* scheduler = nullptr,
        const std::size_t max_events = 0U)
    {
        std::vector<BlueprintRuntimeEvent> batch;
        {
            std::scoped_lock lock(mutex_);
            const std::size_t count = max_events == 0U
                ? deferred_events_.size()
                : (std::min)(max_events, deferred_events_.size());
            batch.reserve(count);
            for (std::size_t i = 0U; i < count; ++i) {
                batch.push_back(std::move(deferred_events_.front()));
                deferred_events_.pop_front();
            }
        }

        for (const auto& ev : batch) {
            (void)publish(ev, queue, scheduler);
        }
        return batch.size();
    }

    [[nodiscard]] std::size_t subscription_count(
        const std::optional<std::string_view> event_name = std::nullopt) const
    {
        std::scoped_lock lock(mutex_);
        if (!event_name.has_value()) {
            return by_id_.size();
        }
        const auto it = by_event_.find(*event_name);
        return it == by_event_.end() ? 0U : it->second.size();
    }

    [[nodiscard]] std::size_t deferred_count() const
    {
        std::scoped_lock lock(mutex_);
        return deferred_events_.size();
    }

    void clear()
    {
        std::scoped_lock lock(mutex_);
        by_id_.clear();
        by_event_.clear();
        deferred_events_.clear();
    }

    void reset()
    {
        std::scoped_lock lock(mutex_);
        by_id_.clear();
        by_event_.clear();
        deferred_events_.clear();
        // Keep issued identities retired even across reset().
        total_events_published_ = 0U;
        total_events_deferred_ = 0U;
        total_deliveries_ = 0U;
        total_callback_exceptions_ = 0U;
        total_depth_blocked_ = 0U;
        total_dropped_ = 0U;
    }

    [[nodiscard]] EventDispatcherSnapshot snapshot() const
    {
        std::scoped_lock lock(mutex_);
        return EventDispatcherSnapshot{
            by_id_.size(),
            deferred_events_.size(),
            total_events_published_,
            total_events_deferred_,
            total_deliveries_,
            total_callback_exceptions_,
            total_depth_blocked_,
            total_dropped_
        };
    }

    [[nodiscard]] EventDispatcherOptions options() const noexcept
    {
        return options_;
    }

private:
    // A thread-local scope follows synchronous calls, including calls between
    // dispatchers, without sharing depth between independent worker threads.
    inline static thread_local const std::uint32_t* active_depth_ = nullptr;

    class CascadeScope final {
    public:
        explicit CascadeScope(std::uint32_t depth) noexcept
            : previous_(active_depth_), depth_(depth)
        {
            active_depth_ = &depth_;
        }
        ~CascadeScope() noexcept { active_depth_ = previous_; }
        CascadeScope(const CascadeScope&) = delete;
        CascadeScope& operator=(const CascadeScope&) = delete;
    private:
        const std::uint32_t* previous_;
        const std::uint32_t depth_;
    };

    struct SubscriptionEntry {
        EventSubscriptionId id = 0;
        EventSubscriptionSpec spec{};
        std::atomic<bool> enabled{true};
    };

    struct TransparentStringHash {
        using is_transparent = void;

        [[nodiscard]] std::size_t operator()(
            const std::string_view sv) const noexcept
        {
            return std::hash<std::string_view>{}(sv);
        }

        [[nodiscard]] std::size_t operator()(
            const std::string& s) const noexcept
        {
            return std::hash<std::string_view>{}(s);
        }
    };

    [[nodiscard]] static EventDispatcherOptions sanitize_options(
        EventDispatcherOptions opts) noexcept
    {
        if (opts.max_subscriptions == 0U) {
            opts.max_subscriptions = 1U;
        }
        if (opts.max_event_name_bytes == 0U) {
            opts.max_event_name_bytes = 128U;
        }
        if (opts.max_type_id_bytes == 0U) {
            opts.max_type_id_bytes = 128U;
        }
        if (opts.max_payload_values == 0U) {
            opts.max_payload_values = 1U;
        }
        if (opts.max_deferred_events == 0U) {
            opts.max_deferred_events = 1U;
        }
        return opts;
    }

    [[nodiscard]] static constexpr std::uint64_t saturating_add(
        const std::uint64_t a,
        const std::uint64_t b) noexcept
    {
        const std::uint64_t max_val =
            (std::numeric_limits<std::uint64_t>::max)();
        return b > (max_val - a) ? max_val : a + b;
    }

    [[nodiscard]] bool valid_subscription(
        const EventSubscriptionSpec& spec) const noexcept
    {
        if (spec.event_name.empty() ||
            spec.event_name.size() > options_.max_event_name_bytes ||
            spec.target_node_type_id.size() > options_.max_type_id_bytes)
        {
            return false;
        }
        const bool needs_node =
            spec.delivery_mode == EventDeliveryMode::QueuedNodeTrigger ||
            spec.delivery_mode == EventDeliveryMode::Both;
        const bool needs_cb =
            spec.delivery_mode == EventDeliveryMode::ImmediateCallback ||
            spec.delivery_mode == EventDeliveryMode::Both;

        if (needs_node &&
            (spec.target_graph_id == 0U || spec.target_node_id == 0U))
        {
            return false;
        }
        if (needs_cb && !spec.callback) {
            return false;
        }
        return true;
    }

    [[nodiscard]] bool valid_event(
        const BlueprintRuntimeEvent& event) const noexcept
    {
        return !event.event_name.empty() &&
            event.event_name.size() <= options_.max_event_name_bytes &&
            event.payload.size() <= options_.max_payload_values;
    }

    void collect_matches_locked(
        const std::string_view key,
        const BlueprintRuntimeEvent& event,
        std::vector<std::shared_ptr<SubscriptionEntry>>& out) const
    {
        const auto ev_it = by_event_.find(key);
        if (ev_it == by_event_.end()) {
            return;
        }
        for (const EventSubscriptionId sub_id : ev_it->second) {
            const auto id_it = by_id_.find(sub_id);
            if (id_it == by_id_.end()) {
                continue;
            }
            const auto& entry = id_it->second;
            if (!entry->enabled.load(std::memory_order_relaxed)) {
                continue;
            }
            if (entry->spec.domain_filter.has_value() &&
                *entry->spec.domain_filter != event.source_domain)
            {
                continue;
            }
            if (event.target_graph_filter.has_value() &&
                entry->spec.target_graph_id != 0U &&
                entry->spec.target_graph_id != *event.target_graph_filter)
            {
                continue;
            }
            out.push_back(entry);
        }
    }

    bool erase_subscription_locked(const EventSubscriptionId id)
    {
        const auto it = by_id_.find(id);
        if (it == by_id_.end()) {
            return false;
        }
        const std::string ev_name = it->second->spec.event_name;
        by_id_.erase(it);

        const auto ev_it = by_event_.find(ev_name);
        if (ev_it != by_event_.end()) {
            auto& vec = ev_it->second;
            vec.erase(std::remove(vec.begin(), vec.end(), id), vec.end());
            if (vec.empty()) {
                by_event_.erase(ev_it);
            }
        }
        return true;
    }

    mutable std::mutex mutex_;
    EventDispatcherOptions options_{};
    std::unordered_map<EventSubscriptionId, std::shared_ptr<SubscriptionEntry>>
        by_id_{};
    std::unordered_map<
        std::string,
        std::vector<EventSubscriptionId>,
        TransparentStringHash,
        std::equal_to<>> by_event_{};
    std::deque<BlueprintRuntimeEvent> deferred_events_{};
    EventSubscriptionId next_subscription_id_ = 0U;
    std::uint64_t total_events_published_ = 0U;
    std::uint64_t total_events_deferred_ = 0U;
    std::uint64_t total_deliveries_ = 0U;
    std::uint64_t total_callback_exceptions_ = 0U;
    std::uint64_t total_depth_blocked_ = 0U;
    std::uint64_t total_dropped_ = 0U;
};

} // namespace mtb::blueprint

#include "../Source/Core/blueprint_execution_queue.hpp"

#include <atomic>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <thread>
#include <vector>

namespace {

using namespace mtb::blueprint;

void test_validation_and_priority_fifo_ordering()
{
    BlueprintExecutionQueue queue;

    assert(queue.try_enqueue(0U, 10U).status == QueueEnqueueStatus::InvalidRequest);
    assert(queue.try_enqueue(1U, 0U).status == QueueEnqueueStatus::InvalidRequest);

    QueuedNodeTask oversized_type;
    oversized_type.graph_id = 1U;
    oversized_type.node_id = 2U;
    oversized_type.node_type_id.assign(200U, 'x');
    assert(queue.enqueue(oversized_type).status == QueueEnqueueStatus::InvalidRequest);

    QueuedNodeTask oversized_inputs;
    oversized_inputs.graph_id = 1U;
    oversized_inputs.node_id = 2U;
    oversized_inputs.inputs.resize(100U);
    assert(queue.enqueue(oversized_inputs).status == QueueEnqueueStatus::InvalidRequest);

    const auto r1 = queue.try_enqueue(1U, 101U, ExecutionPriority::Low, {RuntimeValue(1)});
    const auto r2 = queue.try_enqueue(1U, 102U, ExecutionPriority::Normal, {RuntimeValue(2)});
    const auto r3 = queue.try_enqueue(1U, 103U, ExecutionPriority::Immediate, {RuntimeValue(3)});
    const auto r4 = queue.try_enqueue(1U, 104U, ExecutionPriority::Normal, {RuntimeValue(4)});
    const auto r5 = queue.try_enqueue(1U, 105U, ExecutionPriority::Background, {RuntimeValue(5)});
    const auto r6 = queue.try_enqueue(1U, 106U, ExecutionPriority::High, {RuntimeValue(6)});

    assert(r1 && r2 && r3 && r4 && r5 && r6);
    assert(r1.sequence < r2.sequence && r2.sequence < r3.sequence);
    assert(queue.size() == 6U);

    const auto peeked = queue.peek();
    assert(peeked.has_value() && peeked->node_id == 103U);
    assert(queue.size() == 6U);

    const auto d1 = queue.try_dequeue();
    const auto d2 = queue.try_dequeue();
    const auto d3 = queue.try_dequeue();
    const auto d4 = queue.try_dequeue();
    const auto d5 = queue.try_dequeue();
    const auto d6 = queue.try_dequeue();
    const auto d7 = queue.try_dequeue();

    assert(d1.has_value() && d1->node_id == 103U); // Immediate
    assert(d2.has_value() && d2->node_id == 106U); // High
    assert(d3.has_value() && d3->node_id == 102U); // Normal (first)
    assert(d4.has_value() && d4->node_id == 104U); // Normal (second FIFO)
    assert(d5.has_value() && d5->node_id == 101U); // Low
    assert(d6.has_value() && d6->node_id == 105U); // Background
    assert(!d7.has_value());
    assert(queue.empty());
}

void test_capacity_and_overflow_policies()
{
    ExecutionQueueOptions reject_opts;
    reject_opts.max_capacity = 4U;
    reject_opts.max_per_graph = 2U;
    reject_opts.overflow_policy = QueueOverflowPolicy::RejectNew;

    BlueprintExecutionQueue reject_q(reject_opts);
    assert(reject_q.try_enqueue(10U, 1U).status == QueueEnqueueStatus::Enqueued);
    assert(reject_q.try_enqueue(10U, 2U).status == QueueEnqueueStatus::Enqueued);
    assert(reject_q.try_enqueue(10U, 3U, ExecutionPriority::Immediate).status ==
           QueueEnqueueStatus::CapacityExceeded);
    assert(reject_q.try_enqueue(20U, 1U).status == QueueEnqueueStatus::Enqueued);
    assert(reject_q.try_enqueue(20U, 2U).status == QueueEnqueueStatus::Enqueued);
    assert(reject_q.try_enqueue(30U, 1U).status == QueueEnqueueStatus::CapacityExceeded);

    const auto reject_snap = reject_q.snapshot();
    assert(reject_snap.pending_count == 4U);
    assert(reject_snap.peak_size == 4U);
    assert(reject_snap.total_dropped == 2U);

    ExecutionQueueOptions evict_opts;
    evict_opts.max_capacity = 3U;
    evict_opts.max_per_graph = 2U;
    evict_opts.overflow_policy = QueueOverflowPolicy::DropLowestPriority;

    BlueprintExecutionQueue evict_q(evict_opts);
    assert(evict_q.try_enqueue(1U, 10U, ExecutionPriority::Background).status ==
           QueueEnqueueStatus::Enqueued);
    assert(evict_q.try_enqueue(1U, 11U, ExecutionPriority::Low).status ==
           QueueEnqueueStatus::Enqueued);
    // Per-graph limit hit for graph 1 (2/2): Normal should evict graph 1's Background (10)
    assert(evict_q.try_enqueue(1U, 12U, ExecutionPriority::Normal).status ==
           QueueEnqueueStatus::Enqueued);
    assert(!evict_q.contains(1U, 10U));
    assert(evict_q.contains(1U, 11U));
    assert(evict_q.contains(1U, 12U));

    // Fill global capacity (3/3) with graph 2 Normal
    assert(evict_q.try_enqueue(2U, 20U, ExecutionPriority::Normal).status ==
           QueueEnqueueStatus::Enqueued);
    assert(evict_q.size() == 3U);

    // Same or lower priority cannot evict global Low -> dropped
    assert(evict_q.try_enqueue(3U, 30U, ExecutionPriority::Low).status ==
           QueueEnqueueStatus::CapacityExceeded);

    // Immediate evicts global lowest (graph 1 Low node 11)
    assert(evict_q.try_enqueue(3U, 31U, ExecutionPriority::Immediate).status ==
           QueueEnqueueStatus::Enqueued);
    assert(!evict_q.contains(1U, 11U));
    assert(evict_q.contains(3U, 31U));

    const auto evict_snap = evict_q.snapshot();
    assert(evict_snap.total_evicted == 2U);
    assert(evict_snap.total_dropped == 1U);
    assert(evict_snap.total_enqueued ==
           evict_snap.total_dequeued + evict_snap.total_evicted +
           evict_snap.total_cancelled + evict_snap.pending_count);
}

void test_deduplication_and_delayed_ticks()
{
    ExecutionQueueOptions opts;
    opts.deduplicate_nodes = true;
    BlueprintExecutionQueue queue(opts);

    assert(queue.try_enqueue(1U, 50U).status == QueueEnqueueStatus::Enqueued);
    assert(queue.try_enqueue(1U, 50U).status == QueueEnqueueStatus::DuplicateIgnored);

    QueuedNodeTask explicit_dup;
    explicit_dup.graph_id = 1U;
    explicit_dup.node_id = 50U;
    explicit_dup.allow_duplicate = true;
    assert(queue.enqueue(explicit_dup).status == QueueEnqueueStatus::Enqueued);

    // Cancel node removes both instances of (1, 50)
    assert(queue.cancel_node(1U, 50U) == 2U);
    assert(!queue.contains(1U, 50U));
    assert(queue.try_enqueue(1U, 50U).status == QueueEnqueueStatus::Enqueued);
    (void)queue.try_dequeue();

    // Delayed execution scheduling
    QueuedNodeTask delayed_hi;
    delayed_hi.graph_id = 7U;
    delayed_hi.node_id = 1U;
    delayed_hi.priority = ExecutionPriority::Immediate;
    delayed_hi.delay_ticks = 2U;

    QueuedNodeTask delayed_other_graph;
    delayed_other_graph.graph_id = 8U;
    delayed_other_graph.node_id = 2U;
    delayed_other_graph.priority = ExecutionPriority::High;
    delayed_other_graph.delay_ticks = 1U;

    assert(queue.enqueue(delayed_hi).status == QueueEnqueueStatus::Enqueued);
    assert(queue.enqueue(delayed_other_graph).status == QueueEnqueueStatus::Enqueued);
    assert(queue.try_enqueue(7U, 3U, ExecutionPriority::Low).status ==
           QueueEnqueueStatus::Enqueued);

    assert(queue.ready_size() == 1U);
    assert(queue.snapshot().delayed_count == 2U);

    // Ready low-priority item dequeues immediately while delayed high-priority items wait
    const auto ready_first = queue.try_dequeue();
    assert(ready_first.has_value() && ready_first->node_id == 3U);
    assert(!queue.try_dequeue().has_value());

    // Advance graph 7 once: still 1 tick remaining on node (7,1)
    assert(queue.advance_tick(7U) == 0U);
    assert(!queue.try_dequeue(7U).has_value());

    // Advance graph 7 again: node (7,1) becomes ready; graph 8 still delayed
    assert(queue.advance_tick(7U) == 1U);
    assert(!queue.try_dequeue(8U).has_value());
    const auto g7_ready = queue.try_dequeue(7U);
    assert(g7_ready.has_value() && g7_ready->node_id == 1U);

    // Advance globally: graph 8 becomes ready
    assert(queue.advance_tick() == 1U);
    const auto g8_ready = queue.try_dequeue();
    assert(g8_ready.has_value() && g8_ready->graph_id == 8U);
}

void test_batch_drain_close_and_reset()
{
    BlueprintExecutionQueue queue;
    std::vector<QueuedNodeTask> batch_in;
    for (NodeId id = 1U; id <= 5U; ++id) {
        QueuedNodeTask t;
        t.graph_id = (id % 2U == 0U) ? 2U : 1U;
        t.node_id = id;
        t.priority = (id == 4U) ? ExecutionPriority::Immediate : ExecutionPriority::Normal;
        batch_in.push_back(std::move(t));
    }

    const auto results = queue.enqueue_batch(batch_in);
    assert(results.size() == 5U);
    for (const auto& r : results) {
        assert(r);
    }

    std::vector<QueuedNodeTask> drained_g2;
    assert(queue.drain_graph(2U, drained_g2) == 2U);
    assert(drained_g2.size() == 2U);
    assert(drained_g2[0].node_id == 4U); // Immediate before Normal
    assert(drained_g2[1].node_id == 2U);
    assert(queue.size(2U) == 0U);
    assert(queue.size(1U) == 3U);

    const auto batch_out = queue.dequeue_batch(2U, 1U);
    assert(batch_out.size() == 2U);
    assert(batch_out[0].node_id == 1U);
    assert(batch_out[1].node_id == 3U);

    queue.close();
    assert(queue.is_closed());
    assert(queue.try_enqueue(1U, 99U).status == QueueEnqueueStatus::Closed);
    // Remaining ready item can still be drained/dequeued after close
    const auto tail = queue.try_dequeue();
    assert(tail.has_value() && tail->node_id == 5U);

    queue.reopen();
    assert(!queue.is_closed());
    assert(queue.try_enqueue(1U, 100U).status == QueueEnqueueStatus::Enqueued);
    assert(queue.cancel_graph(1U) == 1U);

    queue.reset();
    const auto snap = queue.snapshot();
    assert(snap.pending_count == 0U);
    assert(snap.total_enqueued == 0U);
    assert(snap.total_dequeued == 0U);
    assert(!snap.closed);
}

void test_multithreaded_producers_and_consumers()
{
    ExecutionQueueOptions opts;
    opts.max_capacity = 2048U;
    opts.max_per_graph = 2048U;
    BlueprintExecutionQueue queue(opts);

    constexpr int kProducers = 4;
    constexpr int kItemsPerProducer = 400;
    std::atomic<bool> producers_done{false};
    std::atomic<std::size_t> consumed{0U};

    std::vector<std::thread> producers;
    for (int p = 0; p < kProducers; ++p) {
        producers.emplace_back([&queue, p]() {
            const GraphId gid = static_cast<GraphId>(p + 1);
            for (int i = 1; i <= kItemsPerProducer; ++i) {
                const auto prio = (i % 5 == 0)
                    ? ExecutionPriority::High
                    : ExecutionPriority::Normal;
                (void)queue.try_enqueue(
                    gid, static_cast<NodeId>(i), prio);
            }
        });
    }

    std::vector<std::thread> consumers;
    for (int c = 0; c < 4; ++c) {
        consumers.emplace_back([&queue, &producers_done, &consumed]() {
            while (!producers_done.load(std::memory_order_acquire) ||
                   !queue.empty())
            {
                if (auto item = queue.try_dequeue()) {
                    assert(item->graph_id >= 1U && item->graph_id <= 4U);
                    consumed.fetch_add(1U, std::memory_order_relaxed);
                } else {
                    std::this_thread::yield();
                }
            }
        });
    }

    for (auto& t : producers) {
        t.join();
    }
    producers_done.store(true, std::memory_order_release);
    for (auto& t : consumers) {
        t.join();
    }

    const auto snap = queue.snapshot();
    assert(snap.pending_count == 0U);
    assert(consumed.load() == snap.total_dequeued);
    assert(snap.total_enqueued + snap.total_dropped ==
           static_cast<std::uint64_t>(kProducers * kItemsPerProducer));
    assert(snap.total_enqueued == snap.total_dequeued);
}

} // namespace

int main()
{
    test_validation_and_priority_fifo_ordering();
    test_capacity_and_overflow_policies();
    test_deduplication_and_delayed_ticks();
    test_batch_drain_close_and_reset();
    test_multithreaded_producers_and_consumers();

    std::cout << "blueprint_execution_queue_test: ALL PASSED\n";
    return 0;
}
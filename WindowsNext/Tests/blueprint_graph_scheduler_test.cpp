#include "../Source/Core/blueprint_graph_scheduler.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <thread>
#include <vector>

namespace {

using namespace mtb::blueprint;

void test_registration_validation_and_cycles()
{
    GraphSchedulerOptions opts;
    opts.max_graphs = 2U;
    opts.max_nodes_per_graph = 8U;
    opts.max_edges_per_graph = 16U;
    BlueprintGraphScheduler scheduler(opts);

    // Invalid graph ID
    BlueprintGraphDefinition invalid_g;
    invalid_g.graph_id = 0U;
    assert(scheduler.register_graph(invalid_g) == SchedulerError::InvalidArgument);

    // Unknown edge node
    BlueprintGraphDefinition bad_edge;
    bad_edge.graph_id = 1U;
    bad_edge.nodes = {{10U, "core.entry", StudioDomain::Core}};
    bad_edge.edges = {{10U, 99U, GraphEdgeKind::Execution}};
    assert(scheduler.register_graph(bad_edge) == SchedulerError::InvalidArgument);

    // Data cycle rejected on register
    BlueprintGraphDefinition data_cycle;
    data_cycle.graph_id = 1U;
    data_cycle.nodes = {
        {1U, "core.a", StudioDomain::Core},
        {2U, "core.b", StudioDomain::Core}
    };
    data_cycle.edges = {
        {1U, 2U, GraphEdgeKind::DataDependency},
        {2U, 1U, GraphEdgeKind::DataDependency}
    };
    assert(scheduler.register_graph(data_cycle) == SchedulerError::CycleDetected);

    // Execution cycle IS allowed (bounded at runtime by max_invocations_per_tick)
    BlueprintGraphDefinition exec_cycle;
    exec_cycle.graph_id = 1U;
    exec_cycle.domain = StudioDomain::Simulation;
    exec_cycle.nodes = {
        {1U, "sim.start", StudioDomain::Simulation, ExecutionPriority::High, true, true, 1U},
        {2U, "sim.loop", StudioDomain::Simulation, ExecutionPriority::Normal, false, true, 3U}
    };
    exec_cycle.edges = {
        {1U, 2U, GraphEdgeKind::Execution},
        {2U, 2U, GraphEdgeKind::Execution}
    };
    assert(scheduler.register_graph(exec_cycle) == SchedulerError::None);
    assert(scheduler.register_graph(exec_cycle) == SchedulerError::GraphAlreadyRegistered);

    const auto topo_exec = scheduler.compute_topological_order(
        1U, DependencyFilter::ExecutionOnly);
    assert(topo_exec.has_value());
    assert(!topo_exec->acyclic);
    assert(topo_exec->cycle_nodes.size() == 1U);
    assert(topo_exec->cycle_nodes[0] == 2U);

    // Capacity limit check on max_graphs = 2
    BlueprintGraphDefinition g2{2U, StudioDomain::Audio, {{1U, "audio.entry"}}, {}};
    BlueprintGraphDefinition g3{3U, StudioDomain::Video, {{1U, "video.entry"}}, {}};
    assert(scheduler.register_graph(g2) == SchedulerError::None);
    assert(scheduler.register_graph(g3) == SchedulerError::CapacityExceeded);
    assert(scheduler.register_or_replace_graph(g2) == SchedulerError::None);
    assert(scheduler.unregister_graph(2U));
    assert(scheduler.register_graph(g3) == SchedulerError::None);
}

void test_topological_order_and_priority_tie_breaking()
{
    BlueprintGraphScheduler scheduler;
    BlueprintGraphDefinition def;
    def.graph_id = 10U;
    def.domain = StudioDomain::Hybrid;
    def.nodes = {
        {1U, "entry", StudioDomain::Core, ExecutionPriority::Normal, true},
        {2U, "low_branch", StudioDomain::Audio, ExecutionPriority::Low, false},
        {3U, "high_branch", StudioDomain::Game, ExecutionPriority::High, false},
        {4U, "join", StudioDomain::Hybrid, ExecutionPriority::Normal, false}
    };
    def.edges = {
        {1U, 2U, GraphEdgeKind::Execution},
        {1U, 3U, GraphEdgeKind::Execution},
        {2U, 4U, GraphEdgeKind::DataDependency},
        {3U, 4U, GraphEdgeKind::DataDependency}
    };
    assert(scheduler.register_graph(def) == SchedulerError::None);

    const auto topo = scheduler.compute_topological_order(10U);
    assert(topo.has_value() && topo->acyclic);
    assert(topo->order.size() == 4U);
    assert(topo->order[0] == 1U);
    assert(topo->order[1] == 3U); // High priority before Low priority
    assert(topo->order[2] == 2U);
    assert(topo->order[3] == 4U);
}

void test_hybrid_execution_and_data_dependency_wakeup()
{
    BlueprintGraphScheduler scheduler;
    BlueprintExecutionQueue queue;

    BlueprintGraphDefinition def;
    def.graph_id = 42U;
    def.domain = StudioDomain::Animation;
    def.nodes = {
        {1U, "anim.entry", StudioDomain::Animation, ExecutionPriority::Normal, true},
        {2U, "anim.ik_solve", StudioDomain::Animation, ExecutionPriority::Normal, false},
        {3U, "anim.pose_eval", StudioDomain::Animation, ExecutionPriority::High, false},
        {4U, "anim.output", StudioDomain::Animation, ExecutionPriority::Normal, false}
    };
    // Node 1 triggers both Node 2 (fast) and Node 4 (output),
    // but Node 4 also has a DataDependency on Node 3 (pose_eval) which depends on Node 2!
    def.edges = {
        {1U, 2U, GraphEdgeKind::Execution},
        {1U, 4U, GraphEdgeKind::Execution},
        {2U, 3U, GraphEdgeKind::Execution},
        {3U, 4U, GraphEdgeKind::DataDependency}
    };
    assert(scheduler.register_graph(def) == SchedulerError::None);

    const auto tick = scheduler.begin_tick(42U, queue);
    assert(tick.tick_number == 1U);
    assert(tick.entry_nodes_enqueued == 1U);

    // Run Node 1
    const auto t1 = queue.try_dequeue(42U);
    assert(t1.has_value() && t1->node_id == 1U);
    const std::vector<RuntimeValue> fwd{RuntimeValue(99)};
    const auto s1 = scheduler.on_node_completed(
        42U, 1U, queue, {}, true, t1->depth, fwd);
    // Node 2 scheduled; Node 4 deferred waiting on DataDependency from Node 3!
    assert(s1.scheduled_nodes.size() == 1U && s1.scheduled_nodes[0] == 2U);
    assert(s1.deferred_nodes.size() == 1U && s1.deferred_nodes[0] == 4U);
    assert(scheduler.waiting_node_count(42U) == 1U);

    // Run Node 2 -> triggers Node 3
    const auto t2 = queue.try_dequeue(42U);
    assert(t2.has_value() && t2->node_id == 2U);
    assert(t2->inputs.size() == 1U && t2->inputs[0].as_int64() == 99);
    const auto s2 = scheduler.on_node_completed(
        42U, 2U, queue, {}, true, t2->depth);
    assert(s2.scheduled_nodes.size() == 1U && s2.scheduled_nodes[0] == 3U);
    assert(scheduler.waiting_node_count(42U) == 1U);

    // Run Node 3 -> satisfies DataDependency for Node 4 and wakes it with original inputs!
    const auto t3 = queue.try_dequeue(42U);
    assert(t3.has_value() && t3->node_id == 3U);
    const auto s3 = scheduler.on_node_completed(
        42U, 3U, queue, {}, true, t3->depth);
    assert(s3.scheduled_nodes.size() == 1U && s3.scheduled_nodes[0] == 4U);
    assert(scheduler.waiting_node_count(42U) == 0U);

    const auto t4 = queue.try_dequeue(42U);
    assert(t4.has_value() && t4->node_id == 4U);
    assert(t4->inputs.size() == 1U && t4->inputs[0].as_int64() == 99);
    assert(t4->source_node_id == 1U);
    (void)scheduler.on_node_completed(42U, 4U, queue, {}, true, t4->depth);
    assert(scheduler.is_node_completed_in_tick(42U, 4U));
}

void test_invocation_limits_explicit_branch_and_delay()
{
    BlueprintGraphScheduler scheduler;
    BlueprintExecutionQueue queue;

    BlueprintGraphDefinition def;
    def.graph_id = 77U;
    def.nodes = {
        {1U, "branch", StudioDomain::Core, ExecutionPriority::Normal, true, true, 1U},
        {2U, "loop_body", StudioDomain::Core, ExecutionPriority::Normal, false, true, 3U},
        {3U, "delayed_end", StudioDomain::Core, ExecutionPriority::Normal, false, true, 1U}
    };
    def.edges = {
        {1U, 2U, GraphEdgeKind::Execution, 0U, true},
        {1U, 3U, GraphEdgeKind::Execution, 1U, true}, // delay 1 tick
        {2U, 2U, GraphEdgeKind::Execution, 0U, true}
    };
    assert(scheduler.register_graph(def) == SchedulerError::None);

    (void)scheduler.begin_tick(77U, queue);
    const auto n1 = queue.try_dequeue(77U);
    assert(n1.has_value() && n1->node_id == 1U);

    // Explicitly route only to loop_body (node 2), skipping delayed_end for now
    const std::vector<NodeId> only_loop{2U};
    const auto branch_res = scheduler.on_node_completed(
        77U, 1U, queue, only_loop, false, n1->depth);
    assert(branch_res.scheduled_nodes.size() == 1U &&
           branch_res.scheduled_nodes[0] == 2U);

    // Loop body runs 3 times then is stopped by max_invocations_per_tick = 3
    int runs = 0;
    while (auto task = queue.try_dequeue(77U)) {
        assert(task->node_id == 2U);
        ++runs;
        const auto loop_res = scheduler.on_node_completed(
            77U, 2U, queue, {}, true, task->depth);
        if (runs < 3) {
            assert(loop_res.scheduled_nodes.size() == 1U);
        } else {
            assert(loop_res.blocked_nodes.size() == 1U &&
                   loop_res.blocked_nodes[0] == 2U);
        }
    }
    assert(runs == 3);
    assert(scheduler.invocations_in_current_tick(77U, 2U) == 3U);

    // Schedule node 3 with delay = 1 tick, then verify next begin_tick wakes it
    const auto delayed_res = scheduler.schedule_node(
        77U, 3U, queue, {}, 1U, 1U, 1U);
    assert(delayed_res);
    assert(!queue.try_dequeue(77U).has_value());

    const auto tick2 = scheduler.begin_tick(77U, queue, true);
    assert(tick2.tick_number == 2U);
    assert(tick2.delayed_woken_count == 1U);
    assert(tick2.entry_nodes_enqueued == 1U);

    // Disable node 3 and verify cancel_tick clears queue
    assert(scheduler.set_node_enabled(77U, 3U, false));
    assert(scheduler.cancel_tick(77U, queue) == 2U);
    assert(queue.empty());
}

void test_multithreaded_multi_graph_scheduling()
{
    BlueprintGraphScheduler scheduler;
    BlueprintExecutionQueue queue;

    for (GraphId gid = 1U; gid <= 4U; ++gid) {
        BlueprintGraphDefinition def;
        def.graph_id = gid;
        def.nodes = {
            {1U, "entry", StudioDomain::Core, ExecutionPriority::Normal, true},
            {2U, "step", StudioDomain::Core, ExecutionPriority::Normal, false},
            {3U, "exit", StudioDomain::Core, ExecutionPriority::Normal, false}
        };
        def.edges = {
            {1U, 2U, GraphEdgeKind::Execution},
            {2U, 3U, GraphEdgeKind::Execution}
        };
        assert(scheduler.register_graph(def) == SchedulerError::None);
    }

    std::vector<std::thread> threads;
    for (GraphId gid = 1U; gid <= 4U; ++gid) {
        threads.emplace_back([&scheduler, &queue, gid]() {
            for (int tick = 0; tick < 25; ++tick) {
                const auto summary = scheduler.begin_tick(gid, queue, true);
                assert(summary.entry_nodes_enqueued == 1U);
                int executed = 0;
                while (auto task = queue.try_dequeue(gid)) {
                    ++executed;
                    (void)scheduler.on_node_completed(
                        gid, task->node_id, queue, {}, true, task->depth);
                }
                assert(executed == 3);
            }
        });
    }

    for (auto& t : threads) {
        t.join();
    }

    const auto snap = scheduler.snapshot();
    assert(snap.graph_count == 4U);
    assert(snap.total_nodes == 12U);
    assert(snap.total_edges == 8U);
    assert(snap.total_scheduled == 300U);
    assert(snap.total_completed == 300U);
}

} // namespace

int main()
{
    test_registration_validation_and_cycles();
    test_topological_order_and_priority_tie_breaking();
    test_hybrid_execution_and_data_dependency_wakeup();
    test_invocation_limits_explicit_branch_and_delay();
    test_multithreaded_multi_graph_scheduling();

    std::cout << "blueprint_graph_scheduler_test: ALL PASSED\n";
    return 0;
}
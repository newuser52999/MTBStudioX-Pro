#include "../Source/Core/blueprint_debugger.hpp"
#include "../Source/Core/blueprint_profiler.hpp"

#include <array>
#include <chrono>
#include <cstdlib>
#include <limits>
#include <span>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace mtb::blueprint;

static_assert(
    debug_run_mode_name(DebugRunMode::Paused) == "Paused");
static_assert(
    debug_event_kind_name(DebugEventKind::BreakpointHit) == "BreakpointHit");

int main()
{
    BlueprintDebugger dbg(3U);

    if (!dbg.add_breakpoint(1U, 10U) ||
        dbg.add_breakpoint(1U, 10U) ||
        dbg.add_breakpoint(0U, 10U) ||
        dbg.add_breakpoint(1U, 0U) ||
        !dbg.has_breakpoint(1U, 10U))
    {
        return 1;
    }

    if (!dbg.should_break_before(1U, 10U) ||
        dbg.should_break_before(1U, 11U))
    {
        return 2;
    }

    dbg.on_node_started(1U, 10U, 100U, 7U);
    auto state = dbg.snapshot();
    if (state.mode != DebugRunMode::Paused ||
        state.current_node != 10U ||
        state.retained_events != 2U)
    {
        return 3;
    }

    if (!dbg.remove_breakpoint(1U, 10U) ||
        dbg.has_breakpoint(1U, 10U))
    {
        return 4;
    }

    dbg.step_node(1U);
    dbg.on_node_started(1U, 11U);
    dbg.on_node_finished(1U, 11U);
    if (dbg.snapshot().mode != DebugRunMode::Paused) {
        return 5;
    }

    dbg.mark_resumed(1U);
    dbg.on_node_finished(1U, 12U, true);
    state = dbg.snapshot();
    if (state.mode != DebugRunMode::Running ||
        state.retained_events != 3U ||
        state.dropped_events == 0U)
    {
        return 6;
    }

    std::array<DebugEvent, 2> copied{};
    if (dbg.copy_events(copied) != 2U ||
        copied[0].sequence >= copied[1].sequence)
    {
        return 17;
    }

    const auto events = dbg.events_for(1U);
    if (events.size() != 3U ||
        events[0].sequence >= events[1].sequence ||
        events[1].sequence >= events[2].sequence ||
        events.back().kind != DebugEventKind::NodeFailed)
    {
        return 18;
    }

    const auto newer = dbg.events_since(events[0].sequence, 1U);
    if (newer.size() != 2U) {
        return 19;
    }

    // Multi-graph isolation: pausing graph 2 must not pause graph 1.
    dbg.pause(2U, 200U, 8U);
    if (!dbg.should_break_before(2U, 99U) ||
        dbg.should_break_before(1U, 99U) ||
        dbg.snapshot_for(1U).mode != DebugRunMode::Running ||
        dbg.snapshot_for(2U).mode != DebugRunMode::Paused)
    {
        return 20;
    }

    dbg.step_graph(2U);
    if (dbg.should_break_before(2U, 50U)) {
        return 21;
    }
    dbg.on_graph_finished(2U);
    if (dbg.snapshot_for(2U).mode != DebugRunMode::Paused) {
        return 22;
    }

    dbg.stop(2U);
    if (dbg.snapshot_for(2U).mode != DebugRunMode::Stopped ||
        !dbg.should_break_before(2U, 50U))
    {
        return 23;
    }

    if (!dbg.clear_graph_state(2U) || dbg.clear_graph_state(0U)) {
        return 24;
    }

    BlueprintProfiler prof(0.5);
    if (!prof.record(1U, 10U, 2.0) ||
        !prof.record(1U, 10U, 4.0, true))
    {
        return 25;
    }
    NodeProfile profile;
    if (!prof.find(1U, 10U, profile) ||
        profile.calls != 2U ||
        profile.failures != 1U ||
        profile.ema_ms != 3.0)
    {
        return 26;
    }

    return EXIT_SUCCESS;
}

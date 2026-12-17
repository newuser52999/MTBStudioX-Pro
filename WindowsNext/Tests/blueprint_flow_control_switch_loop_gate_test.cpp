#include "../Source/Core/blueprint_flow_control.hpp"

#include <cstdint>
#include <vector>

int main()
{
    using namespace mtb::blueprint;

    BlueprintFlowController flow;

    // Switch selects the first matching case and otherwise uses its default.
    SwitchSpec switch_spec;
    switch_spec.cases.push_back({RuntimeValue(std::int64_t{2}), 22U});
    switch_spec.cases.push_back({RuntimeValue(std::int64_t{3}), 33U});
    switch_spec.default_node = 99U;

    const auto switch_match =
        flow.evaluate_switch(switch_spec, RuntimeValue(std::int64_t{3}));
    if (!switch_match.allowed || switch_match.next_nodes != std::vector<NodeId>{33U}) {
        return 1;
    }
    const auto switch_default =
        flow.evaluate_switch(switch_spec, RuntimeValue(std::int64_t{8}));
    if (!switch_default.allowed || switch_default.next_nodes != std::vector<NodeId>{99U}) {
        return 2;
    }

    // While loop routes to its body while true and to completion when false.
    WhileLoopSpec while_spec;
    while_spec.op = ConditionOp::GreaterThan;
    while_spec.rhs = RuntimeValue(std::int64_t{0});
    while_spec.body_node = 40U;
    while_spec.completed_node = 41U;

    for (std::uint32_t i = 0; i < 3U; ++i) {
        const auto iteration = flow.step_while_loop(
            1U, 30U, while_spec, RuntimeValue(std::int64_t{1}));
        if (!iteration.allowed ||
            iteration.status != FlowDecisionStatus::LoopIterated ||
            iteration.next_nodes != std::vector<NodeId>{40U}) {
            return 3;
        }
    }
    const auto finished = flow.step_while_loop(
        1U, 30U, while_spec, RuntimeValue(std::int64_t{0}));
    if (!finished.allowed ||
        finished.status != FlowDecisionStatus::LoopFinished ||
        finished.next_nodes != std::vector<NodeId>{41U}) {
        return 4;
    }

    // Gate starts closed, opens, routes entry, then closes again.
    const auto blocked = flow.step_gate(1U, 50U, GateMode::Enter, 51U);
    if (!blocked.allowed || !blocked.next_nodes.empty()) {
        return 5;
    }
    const auto opened = flow.step_gate(1U, 50U, GateMode::Open, 51U);
    if (!opened.allowed) {
        return 6;
    }
    const auto entered = flow.step_gate(1U, 50U, GateMode::Enter, 51U);
    if (!entered.allowed || entered.next_nodes != std::vector<NodeId>{51U}) {
        return 7;
    }
    const auto closed = flow.step_gate(1U, 50U, GateMode::Close, 51U);
    if (!closed.allowed ||
        !flow.step_gate(1U, 50U, GateMode::Enter, 51U).next_nodes.empty()) {
        return 8;
    }

    // Explicit routing must survive conversion to the registry dispatch outcome.
    const auto explicit_decision = flow.evaluate_sequence(
        std::vector<NodeId>{60U, 0U, 61U});
    const NodeDispatchOutcome dispatch = explicit_decision.to_dispatch_outcome();
    if (!dispatch.succeeded || !dispatch.explicit_routing ||
        dispatch.next_nodes != std::vector<NodeId>{60U, 61U}) {
        return 9;
    }

    return 0;
}

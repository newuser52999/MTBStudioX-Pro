#include "../Source/Core/blueprint_flow_control.hpp"

#include <cstdint>
#include <vector>

int main()
{
    using namespace mtb::blueprint;

    BlueprintNodeRegistry registry;
    BlueprintFlowController flow;
    if (!register_standard_flow_nodes(registry, flow)) return 1;

    BlueprintExecutionContext context;

    // Switch: explicit case routing must select exactly one target.
    const std::vector<RuntimeValue> switch_inputs{
        RuntimeValue(std::int64_t{7}),
        RuntimeValue(std::uint64_t{99}),
        RuntimeValue(std::int64_t{7}),
        RuntimeValue(std::uint64_t{22}),
        RuntimeValue(std::int64_t{8}),
        RuntimeValue(std::uint64_t{23})
    };
    const auto switched = registry.dispatch(
        "core.switch", 1U, 10U, context, switch_inputs);
    if (switched.error != NodeRegistryError::None ||
        !switched.outcome.succeeded ||
        !switched.outcome.explicit_routing ||
        switched.outcome.next_nodes != std::vector<NodeId>{22U}) return 2;

    // WhileLoop: true condition routes to body; break routes to completion.
    const std::vector<RuntimeValue> while_inputs{
        RuntimeValue(true),
        RuntimeValue(std::uint64_t{40}),
        RuntimeValue(std::uint64_t{41})
    };
    const auto looped = registry.dispatch(
        "core.while_loop", 1U, 11U, context, while_inputs);
    if (looped.error != NodeRegistryError::None ||
        !looped.outcome.explicit_routing ||
        looped.outcome.next_nodes != std::vector<NodeId>{40U}) return 3;

    const std::vector<RuntimeValue> break_inputs{
        RuntimeValue(true),
        RuntimeValue(std::uint64_t{40}),
        RuntimeValue(std::uint64_t{41}),
        RuntimeValue(true)
    };
    const auto finished = registry.dispatch(
        "core.while_loop", 1U, 11U, context, break_inputs);
    if (finished.error != NodeRegistryError::None ||
        !finished.outcome.explicit_routing ||
        finished.outcome.next_nodes != std::vector<NodeId>{41U}) return 4;

    // Gate: open it, then Enter must route to the exit node.
    const std::vector<RuntimeValue> open_inputs{
        RuntimeValue(std::uint64_t{static_cast<std::uint64_t>(GateMode::Open)}),
        RuntimeValue(std::uint64_t{50})
    };
    const auto opened = registry.dispatch(
        "core.gate", 1U, 12U, context, open_inputs);
    if (opened.error != NodeRegistryError::None ||
        !opened.outcome.explicit_routing) return 5;

    const std::vector<RuntimeValue> enter_inputs{
        RuntimeValue(std::uint64_t{static_cast<std::uint64_t>(GateMode::Enter)}),
        RuntimeValue(std::uint64_t{51})
    };
    const auto entered = registry.dispatch(
        "core.gate", 1U, 12U, context, enter_inputs);
    if (entered.error != NodeRegistryError::None ||
        !entered.outcome.explicit_routing ||
        entered.outcome.next_nodes != std::vector<NodeId>{51U}) return 6;

    // Invalid switch shape must fail rather than silently route.
    const std::vector<RuntimeValue> invalid_switch{
        RuntimeValue(std::int64_t{1})
    };
    const auto rejected = registry.dispatch(
        "core.switch", 1U, 13U, context, invalid_switch);
    if (rejected.error != NodeRegistryError::ExecutionFailed ||
        rejected.outcome.succeeded) return 7;

    return 0;
}

#include "../Source/Core/blueprint_execution_context.hpp"

#include <cstdint>

int main()
{
    using namespace mtb::blueprint;

    ExecutionContextOptions options;
    options.max_steps_per_tick = 2U;
    options.max_variables = 4U;
    BlueprintExecutionContext context(options);

    if (context.begin_tick(1U) != ContextError::None) return 1;
    if (context.consume_step_budget() != ContextError::None) return 2;
    if (context.consume_step_budget() != ContextError::None) return 3;
    if (context.consume_step_budget() != ContextError::BudgetExhausted) return 4;

    if (context.set_graph_variable(1U, "persistent", RuntimeValue(std::int64_t{7})) !=
        ContextError::None) return 5;
    if (context.set_transient_variable(1U, "frame", RuntimeValue(true)) !=
        ContextError::None) return 6;

    const auto persistent = context.get_variable(
        VariableScope::Graph, 1U, 0U, "persistent");
    const auto transient = context.get_variable(
        VariableScope::FrameTransient, 1U, 0U, "frame");
    if (!persistent || persistent->as_int64() != 7) return 7;
    if (!transient || transient->as_bool() != true) return 8;

    context.end_tick();
    if (context.get_variable(VariableScope::FrameTransient, 1U, 0U, "frame")) return 9;
    if (!context.get_variable(VariableScope::Graph, 1U, 0U, "persistent")) return 10;

    context.request_cancel();
    if (context.begin_tick(1U) != ContextError::Cancelled) return 11;
    context.clear_cancel();
    if (context.begin_tick(1U) != ContextError::None) return 12;
    context.end_tick();

    if (context.begin_tick(0U) != ContextError::InvalidArgument) return 13;
    return 0;
}

#include "../Source/Core/blueprint_execution_context.hpp"

#include <cstdint>
#include <limits>
#include <string>

using namespace mtb::blueprint;

static_assert(context_error_name(ContextError::BudgetExhausted) == "BudgetExhausted");
static_assert(runtime_value_kind_name(RuntimeValueKind::String) == "String");

int main()
{
    ExecutionContextOptions options;
    options.max_variables = 4U;
    options.max_steps_per_tick = 2U;
    options.max_ticks = 1U;
    BlueprintExecutionContext context(options);

    if (context.begin_tick(0U) != ContextError::InvalidArgument)
        return 1;
    if (context.begin_tick(42U) != ContextError::None)
        return 2;

    if (context.set_global_variable("global", RuntimeValue(std::int64_t{7})) != ContextError::None)
        return 3;
    if (context.set_graph_variable(42U, "graph", RuntimeValue(true)) != ContextError::None)
        return 4;
    if (context.set_node_variable(42U, 9U, "node", RuntimeValue("value")) != ContextError::None)
        return 5;
    if (context.set_transient_variable(42U, "frame", RuntimeValue(std::uint32_t{3U})) != ContextError::None)
        return 6;

    const auto global = context.get_global_variable("global");
    const auto graph = context.get_graph_variable(42U, "graph");
    const auto node = context.get_node_variable(42U, 9U, "node");
    if (!global || global->as_int64() != 7 ||
        !graph || graph->as_bool() != true ||
        !node || node->as_string() != std::string_view("value"))
        return 7;

    if (context.get_graph_variable(7U, "graph").has_value())
        return 8;
    if (context.consume_step_budget(2U) != ContextError::None)
        return 9;
    if (context.consume_step_budget(1U) != ContextError::BudgetExhausted)
        return 10;

    context.end_tick();
    if (context.get_transient_variable(42U, "frame").has_value())
        return 11;
    if (!context.get_global_variable("global") ||
        !context.get_graph_variable(42U, "graph") ||
        !context.get_node_variable(42U, 9U, "node"))
        return 12;

    if (context.begin_tick(42U) != ContextError::TickLimitExceeded)
        return 13;
    context.request_cancel();
    if (!context.is_cancelled() ||
        context.begin_tick(43U) != ContextError::Cancelled ||
        context.consume_step_budget(1U) != ContextError::Cancelled)
        return 14;
    context.clear_cancel();
    if (context.is_cancelled())
        return 15;

    return 0;
}

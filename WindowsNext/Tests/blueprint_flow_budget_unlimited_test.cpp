#include "../Source/Core/blueprint_flow_control.hpp"

int main()
{
    using namespace mtb::blueprint;

    ExecutionContextOptions context_options;
    context_options.max_steps_per_tick = 0U; // Explicitly unlimited.
    BlueprintExecutionContext context(context_options);

    FlowControlOptions flow_options;
    flow_options.max_nodes_per_tick = 3U;
    BlueprintFlowController flow(flow_options);

    if (context.consume_step_budget(100U) != ContextError::None)
        return 1;

    if (!flow.check_execution_budget(context, 0U, 0U).allowed)
        return 2;
    if (!flow.check_execution_budget(context, 0U, 2U).allowed)
        return 3;

    const auto exhausted = flow.check_execution_budget(context, 0U, 3U);
    if (exhausted.allowed ||
        exhausted.status != FlowDecisionStatus::TickBudgetExceeded)
        return 4;

    // A finite context limit still constrains the effective budget.
    ExecutionContextOptions finite_options;
    finite_options.max_steps_per_tick = 2U;
    BlueprintExecutionContext finite_context(finite_options);
    if (!flow.check_execution_budget(finite_context, 0U, 1U).allowed)
        return 5;
    const auto finite_exhausted =
        flow.check_execution_budget(finite_context, 0U, 2U);
    if (finite_exhausted.allowed ||
        finite_exhausted.status != FlowDecisionStatus::TickBudgetExceeded)
        return 6;

    return 0;
}

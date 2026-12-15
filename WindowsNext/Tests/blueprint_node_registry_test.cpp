#include "../Source/Core/blueprint_node_registry.hpp"

#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

using namespace mtb::blueprint;

static_assert(studio_domain_name(StudioDomain::Hybrid) == "Hybrid");
static_assert(node_kind_name(NodeKind::Branch) == "Branch");
static_assert(node_registry_error_name(NodeRegistryError::AlreadyRegistered) == "AlreadyRegistered");

int main()
{
    NodeRegistryOptions options;
    options.max_registered_types = 2U;
    options.max_pins_per_node = 2U;
    options.max_error_message_bytes = 8U;
    BlueprintNodeRegistry registry(options);
    BlueprintExecutionContext context;

    NodeDescriptor descriptor;
    descriptor.type_id = "test.add";
    descriptor.display_name = "Add";
    descriptor.domain = StudioDomain::Game;
    descriptor.kind = NodeKind::Action;
    descriptor.inputs.push_back({"value", RuntimeValueKind::Int64, true});
    descriptor.outputs.push_back({"result", RuntimeValueKind::Int64, false});

    if (registry.register_node(descriptor, [](const NodeInvocation& invocation) {
            const auto value = invocation.inputs.front().as_int64();
            if (!value)
                return NodeDispatchOutcome::fail("bad input");
            return NodeDispatchOutcome::ok(
                {RuntimeValue(*value + 1)}, {20U});
        }) != NodeRegistryError::None)
        return 1;

    if (!registry.contains("test.add") || registry.contains("missing") ||
        registry.size() != 1U)
        return 2;
    if (registry.register_node(descriptor, [](const NodeInvocation&) {
            return NodeDispatchOutcome::ok();
        }) != NodeRegistryError::AlreadyRegistered)
        return 3;
    if (registry.register_node(descriptor, {}) != NodeRegistryError::InvalidCallback)
        return 4;

    const std::vector<RuntimeValue> inputs{RuntimeValue(std::int64_t{41})};
    const auto dispatched = registry.dispatch("test.add", 1U, 10U, context, inputs);
    if (!dispatched || dispatched.outcome.outputs.size() != 1U ||
        dispatched.outcome.outputs.front().as_int64() != 42 ||
        dispatched.outcome.next_nodes != std::vector<NodeId>{20U})
        return 5;

    const auto summary = registry.summary("test.add");
    if (!summary || summary->dispatch_count != 1U ||
        summary->failure_count != 0U || summary->domain != StudioDomain::Game)
        return 6;
    if (registry.dispatch("missing", 1U, 10U, context).error != NodeRegistryError::NotFound)
        return 7;
    if (registry.dispatch("test.add", 0U, 10U, context).error != NodeRegistryError::InvalidArgument)
        return 8;
    if (registry.dispatch("test.add", 1U, 10U, context).error != NodeRegistryError::InvalidArgument)
        return 9;

    if (!registry.set_enabled("test.add", false) ||
        registry.dispatch("test.add", 1U, 10U, context, inputs).error != NodeRegistryError::Disabled)
        return 10;
    if (!registry.set_enabled("test.add", true))
        return 11;

    NodeDescriptor throwing;
    throwing.type_id = "test.throw";
    if (registry.register_node(throwing, [](const NodeInvocation&) -> NodeDispatchOutcome {
            throw std::runtime_error("callback failure exceeds limit");
        }) != NodeRegistryError::None)
        return 12;
    const auto failed = registry.dispatch("test.throw", 1U, 11U, context);
    if (failed.error != NodeRegistryError::ExceptionThrown ||
        failed.outcome.succeeded || failed.outcome.error_message.size() > 8U)
        return 13;

    const auto game_nodes = registry.list_nodes(StudioDomain::Game);
    if (game_nodes.size() != 1U || game_nodes.front().type_id != "test.add")
        return 14;

    NodeDescriptor overflow;
    overflow.type_id = "test.overflow";
    if (registry.register_node(overflow, [](const NodeInvocation&) {
            return NodeDispatchOutcome::ok();
        }) != NodeRegistryError::CapacityExceeded)
        return 15;

    if (!registry.unregister_node("test.throw") ||
        registry.unregister_node("test.throw") ||
        registry.contains("test.throw"))
        return 16;

    registry.clear();
    if (!registry.list_nodes().empty() || registry.size() != 0U)
        return 17;

    return 0;
}

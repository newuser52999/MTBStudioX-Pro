#include "../Source/Core/blueprint_node_registry.hpp"

#include <cstdint>

int main()
{
    using namespace mtb::blueprint;

    NodeRegistryOptions options;
    options.max_registered_types = 2U;
    BlueprintNodeRegistry registry(options);
    BlueprintExecutionContext context;

    NodeDescriptor descriptor{
        "core.test", "Test", StudioDomain::Core, NodeKind::Action
    };
    const auto callback = [](const NodeInvocation&) {
        return NodeDispatchOutcome::ok({RuntimeValue(std::uint64_t{42})});
    };
    if (registry.register_node(descriptor, callback) != NodeRegistryError::None) return 1;
    if (registry.register_node(descriptor, callback) !=
        NodeRegistryError::AlreadyRegistered) return 2;

    const auto dispatched = registry.dispatch("core.test", 1U, 1U, context);
    if (dispatched.error != NodeRegistryError::None ||
        !dispatched.outcome.succeeded ||
        dispatched.outcome.outputs.size() != 1U ||
        dispatched.outcome.outputs[0].as_uint64() != 42U) return 3;

    if (!registry.set_enabled("core.test", false)) return 4;
    const auto disabled = registry.dispatch("core.test", 1U, 2U, context);
    if (disabled.error != NodeRegistryError::Disabled) return 5;
    if (!registry.set_enabled("core.test", true)) return 6;

    NodeDescriptor second{
        "core.second", "Second", StudioDomain::Core, NodeKind::Action
    };
    if (registry.register_node(second, callback) != NodeRegistryError::None) return 7;

    NodeDescriptor third{
        "core.third", "Third", StudioDomain::Core, NodeKind::Action
    };
    if (registry.register_node(third, callback) !=
        NodeRegistryError::CapacityExceeded) return 8;

    const auto listed = registry.list_nodes();
    if (listed.size() != 2U || listed[0].type_id != "core.second" ||
        listed[1].type_id != "core.test") return 9;

    return 0;
}

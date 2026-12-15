#include "../Source/Core/blueprint_event_dispatcher.hpp"

#include <cstdlib>
#include <iostream>

int main()
{
    using namespace mtb::blueprint;
    BlueprintEventDispatcher dispatcher;
    int deliveries = 0;
    const auto stale = dispatcher.subscribe_callback(
        "before", [](const BlueprintRuntimeEvent&) {});
    if (!stale) return EXIT_FAILURE;
    dispatcher.reset();
    const auto current = dispatcher.subscribe_callback(
        "after", [&](const BlueprintRuntimeEvent&) { ++deliveries; });
    if (!current || *current == *stale) {
        std::cerr << "subscription identity reused after reset\n";
        return EXIT_FAILURE;
    }
    if (dispatcher.unsubscribe(*stale)) return EXIT_FAILURE;
    if (dispatcher.set_subscription_enabled(*stale, false)) return EXIT_FAILURE;
    BlueprintRuntimeEvent event;
    event.event_name = "after";
    if (dispatcher.publish(event).status != EventDispatchStatus::Dispatched ||
        deliveries != 1) return EXIT_FAILURE;
    dispatcher.clear();
    const auto next = dispatcher.subscribe_callback(
        "after", [](const BlueprintRuntimeEvent&) {});
    if (!next || *next <= *current) return EXIT_FAILURE;
    return EXIT_SUCCESS;
}

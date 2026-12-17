#include "../Source/Core/blueprint_event_dispatcher.hpp"

using namespace mtb::blueprint;

int main()
{
    BlueprintEventDispatcher dispatcher;
    BlueprintExecutionQueue queue;
    BlueprintGraphScheduler scheduler;
    if (!dispatcher.subscribe_node("test.event", 42U, 1U, "core.test"))
        return 1;
    BlueprintRuntimeEvent event;
    event.event_name = "test.event";
    const auto rejected = dispatcher.publish(event, &queue, &scheduler);
    if (rejected.nodes_queued != 0U || rejected.queue_rejections != 1U ||
        !queue.empty())
        return 2;
    const auto direct = dispatcher.publish(event, &queue);
    if (direct.nodes_queued != 1U || queue.empty())
        return 3;
    return 0;
}

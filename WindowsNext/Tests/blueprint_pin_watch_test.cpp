// Blueprint Studio watch list: Core PinWatchList, format_watch_value and the
// executor's last_value() that feeds it.
#include "../Source/Core/blueprint_pin_watch.hpp"

#include <cassert>
#include <cstdio>
#include <limits>
#include <random>
#include <string>
#include <vector>

using namespace mtb::blueprint;

namespace {
enum : std::uint32_t { Event = 1, Log, Add, Const, Counter, Fail };

GraphPin exec_in(PinId id) { return {id, PinDirection::Input, PinType::Execution, false}; }
GraphPin exec_out(PinId id) { return {id, PinDirection::Output, PinType::Execution, false}; }
GraphPin data_in(PinId id, PinType t, bool required = false) { return {id, PinDirection::Input, t, required}; }
GraphPin data_out(PinId id, PinType t) { return {id, PinDirection::Output, t, false}; }

GraphNode node(NodeId id, std::uint32_t type)
{
    switch (type) {
    case Event: return {id, type, {exec_out(2)}};
    case Log: return {id, type, {exec_in(1), exec_out(2), data_in(3, PinType::Any)}};
    case Add: return {id, type, {data_in(1, PinType::Integer, true), data_in(2, PinType::Integer, true), data_out(3, PinType::Integer)}};
    case Const: return {id, type, {data_out(1, PinType::Integer)}};
    case Counter: return {id, type, {exec_in(1), exec_out(2), data_out(3, PinType::Integer), data_out(4, PinType::Boolean)}};
    default: return {id, type, {exec_in(1), exec_out(2), data_in(3, PinType::Any)}};
    }
}
GraphConnection wire(NodeId a, PinId ap, NodeId b, PinId bp) { return {{a, ap}, {b, bp}}; }

std::int64_t counter_value = 0;
std::int64_t const_bump = 0;

NodeRegistry registry()
{
    NodeRegistry r;
    auto add = [&r](std::uint32_t t, const char* name, NodeFunction f) { const bool ok = r.add(t, {name, std::move(f)}); assert(ok); (void)ok; };
    add(Event, "Event", [](NodeContext& c) { c.fire(2); return NodeStatus::Ok; });
    add(Log, "Log", [](NodeContext& c) { (void)c.input(3); c.fire(2); return NodeStatus::Ok; });
    add(Add, "Add", [](NodeContext& c) {
        const auto a = c.input_as<std::int64_t>(1, 0);
        const auto b = c.input_as<std::int64_t>(2, 0);
        c.set_output(3, a + b);
        return NodeStatus::Ok;
    });
    add(Const, "Const", [](NodeContext& c) { c.set_output(1, std::int64_t(c.node()) * 10 + const_bump); return NodeStatus::Ok; });
    add(Counter, "Counter", [](NodeContext& c) {
        ++counter_value;
        c.set_output(3, counter_value);
        c.set_output(4, counter_value % 2 == 0);
        c.fire(2);
        return NodeStatus::Ok;
    });
    add(Fail, "Fail", [](NodeContext& c) { c.fail("deliberate"); return NodeStatus::Ok; });
    return r;
}

// Event(1) -> Counter(2) -> Log(3) reading Add(4) = Const(5) + Const(6).
GraphDocument sample()
{
    GraphDocument d;
    d.id = 7;
    d.nodes = {node(1, Event), node(2, Counter), node(3, Log), node(4, Add), node(5, Const), node(6, Const)};
    d.connections = {wire(1, 2, 2, 1), wire(2, 2, 3, 1), wire(4, 3, 3, 3), wire(5, 1, 4, 1), wire(6, 1, 4, 2)};
    return d;
}

std::vector<std::pair<NodeId, PinId>> keys(const PinWatchList& w)
{
    std::vector<std::pair<NodeId, PinId>> out;
    for (const auto& e : w.entries()) out.emplace_back(e.node, e.pin);
    return out;
}

bool valid_utf8(const std::string& s)
{
    for (std::size_t i = 0; i < s.size();) {
        const auto c = static_cast<unsigned char>(s[i]);
        const std::size_t len = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 0;
        if (len == 0 || i + len > s.size()) return false;
        for (std::size_t k = 1; k < len; ++k)
            if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
        i += len;
    }
    return true;
}

void test_basics()
{
    PinWatchList w(4);
    assert(w.empty() && w.limit() == 4);
    assert(!w.add(0, 1) && !w.add(1, 0));
    assert(w.add(5, 1) && w.add(2, 3) && w.add(2, 1));
    assert(!w.add(2, 3));                                  // duplicate
    assert((keys(w) == std::vector<std::pair<NodeId, PinId>>{{2, 1}, {2, 3}, {5, 1}}));
    assert(w.add(9, 9) && !w.add(10, 1));                  // limit
    assert(w.contains(2, 3) && !w.contains(3, 2) && w.get(9, 9) && !w.get(1, 1));
    assert(w.remove(2, 3) && !w.remove(2, 3) && w.size() == 3);
    assert(w.remove_node(9) == 1 && w.remove_node(9) == 0);
    w.clear();
    assert(w.empty());
}

void test_outputs_and_toggle()
{
    const auto d = sample();
    PinWatchList w;
    assert((PinWatchList::data_outputs(d, 2) == std::vector<PinId>{3, 4}));  // exec out 2 skipped
    assert(PinWatchList::data_outputs(d, 1).empty());
    assert(PinWatchList::data_outputs(d, 99).empty());
    assert(is_watchable(d, 4, 3) && !is_watchable(d, 4, 1) && !is_watchable(d, 2, 2) && !is_watchable(d, 99, 1));
    assert(!w.watches_node(d, 1) && w.add_outputs(d, 1) == 0);            // nothing to watch
    assert(w.add(2, 4));
    assert(!w.watches_node(d, 2));
    assert(w.add_outputs(d, 2) == 1 && w.watches_node(d, 2));             // only the missing one
    assert(w.add_outputs(d, 2) == 0);
    assert(!w.toggle_node(d, 2) && w.empty());                            // all watched -> off
    assert(w.toggle_node(d, 2) && w.size() == 2);                         // off -> all on
    assert(!w.toggle_node(d, 3) && w.size() == 2);                        // Log has no data outputs
    // All or nothing at the limit.
    PinWatchList small(3);
    assert(small.add(5, 1) && small.add(6, 1));
    assert(small.add_outputs(d, 2) == 0 && small.size() == 2);
    assert(!small.toggle_node(d, 2) && small.size() == 2);
    assert(small.add_outputs(d, 4) == 1 && small.size() == 3);
}

void test_prune()
{
    auto d = sample();
    PinWatchList w;
    w.add_outputs(d, 2);
    w.add(4, 3);
    w.add(4, 1);                                           // an input: never watchable
    w.add(50, 1);                                          // missing node
    assert(w.prune(d) == 2);
    assert((keys(w) == std::vector<std::pair<NodeId, PinId>>{{2, 3}, {2, 4}, {4, 3}}));
    d.nodes.erase(d.nodes.begin() + 3);                    // delete Add (node 4)
    assert(w.prune(d) == 1 && !w.contains(4, 3));
    d.nodes[1].pins[3].type = PinType::Execution;          // Counter pin 4 becomes exec
    assert(w.prune(d) == 1 && (keys(w) == std::vector<std::pair<NodeId, PinId>>{{2, 3}}));
    assert(w.prune(d) == 0);
}

void test_refresh()
{
    PinWatchList w;
    w.add(1, 1);
    w.add(2, 1);
    Value one = std::int64_t(1);
    std::optional<Value> second;
    auto read = [&](NodeId n, PinId) -> std::optional<Value> { return n == 1 ? std::optional<Value>(one) : second; };
    w.refresh(read);
    const auto* a = w.get(1, 1);
    const auto* b = w.get(2, 1);
    assert(a->has_value && a->changed && a->changes == 1 && a->value == Value(std::int64_t(1)));
    assert(!b->has_value && !b->changed && b->changes == 0);
    w.refresh(read);                                      // same value: not changed
    assert(!a->changed && a->changes == 1);
    one = std::int64_t(2);
    second = Value(std::string("x"));
    w.refresh(read);
    assert(a->changed && a->changes == 2 && b->changed && b->has_value && b->changes == 1);
    one = 2.0;                                             // same number, other type: a change
    w.refresh(read);
    assert(a->changed && a->changes == 3);
    second.reset();                                        // no value now: last one kept
    w.refresh(read);
    assert(b->has_value && !b->changed && b->value == Value(std::string("x")));
    w.forget_values();
    assert(!a->has_value && !a->changed && a->changes == 0 && std::holds_alternative<std::monostate>(a->value));
    assert(w.size() == 2);
}

void test_format()
{
    assert(format_watch_value(Value{}) == "(none)");
    assert(format_watch_value(true) == "true" && format_watch_value(false) == "false");
    assert(format_watch_value(std::numeric_limits<std::int64_t>::min()) == "-9223372036854775808");
    assert(format_watch_value(std::int64_t(42)) == "42");
    assert(format_watch_value(0.5) == "0.5" && format_watch_value(1.0 / 3.0) == "0.333333");
    assert(format_watch_value(1e300) == "1e+300");
    assert(format_watch_value(std::numeric_limits<double>::quiet_NaN()) == "NaN");
    assert(format_watch_value(-std::numeric_limits<double>::infinity()) == "-inf");
    assert(format_watch_value(Vec3{1, -2.5, 0}) == "(1, -2.5, 0)");
    assert(format_watch_value(std::string("hi")) == "\"hi\"");
    assert(format_watch_value(std::string("a\nb\tc")) == "\"a b c\"");     // controls shown as spaces
    // Long strings: cut with "...", inside the limit, quotes kept, UTF-8 kept whole.
    const std::string long_text(200, 'z');
    const auto cut = format_watch_value(long_text, 20);
    assert(cut.size() <= 20 && cut.front() == '"' && cut.back() == '"' && cut.find("...") != std::string::npos);
    std::string accents;
    for (int i = 0; i < 50; ++i) accents += "\xC3\xA9";                      // é
    for (std::size_t limit = 0; limit < 40; ++limit) {
        const auto t = format_watch_value(accents, limit);
        assert(t.size() <= limit && valid_utf8(t));
    }
    // Damaged UTF-8 becomes '?', never passed through.
    const std::string bad = std::string("ok\xFF\xC3") + "\xE0\x80\x80" + "\xED\xA0\x80" + "\xF5\x80\x80\x80";
    const auto shown = format_watch_value(bad);
    assert(valid_utf8(shown) && shown.substr(0, 3) == "\"ok" && shown.find('?') != std::string::npos);
    const auto vec = format_watch_value(Vec3{1e10, 2e10, 3e10}, 12);
    assert(vec.size() <= 12 && vec.find("...") != std::string::npos);
    assert(format_watch_value(std::int64_t(123456), 3) == "...");
    assert(format_watch_value(std::int64_t(123456), 2) == "..");
    assert(format_watch_value(std::int64_t(1), 0).empty());
}

void test_executor_last_value()
{
    counter_value = 0;
    const_bump = 0;
    const auto types = registry();
    BlueprintExecutionHooks hooks;
    GraphExecutor ex(types, hooks);
    const auto d = sample();
    assert(!ex.last_value(d.id, 4, 3));                    // not loaded
    assert(ex.load(d).ok());
    assert(!ex.last_value(d.id, 4, 3) && !ex.last_value(d.id, 2, 3));
    PinWatchList w;
    w.add_outputs(d, 2);
    w.add_outputs(d, 4);
    w.add_outputs(d, 5);
    w.add(1, 2);                                           // exec pin: never written
    const auto read = [&](NodeId n, PinId p) { return ex.last_value(d.id, n, p); };
    w.refresh(read);
    for (const auto& e : w.entries()) assert(!e.has_value);
    assert(ex.trigger(d.id, 1));
    assert(ex.tick(d.id) == TickResult::Completed);
    w.refresh(read);
    assert(w.get(2, 3)->value == Value(std::int64_t(1)) && w.get(2, 4)->value == Value(false));
    assert(w.get(4, 3)->value == Value(std::int64_t(110)));   // pure Add kept after its dispatch
    assert(w.get(5, 1)->value == Value(std::int64_t(50)) && !w.get(1, 2)->has_value);
    // Impure outputs keep using output(); last_value agrees.
    assert(ex.output(d.id, 2, 3) == *ex.last_value(d.id, 2, 3));
    assert(std::holds_alternative<std::monostate>(ex.output(d.id, 4, 3)));   // pure: not in output()
    // Second run: changed values flagged, unchanged ones not.
    const_bump = 1;
    assert(ex.trigger(d.id, 1) && ex.tick(d.id) == TickResult::Completed);
    w.refresh(read);
    assert(w.get(2, 3)->changed && w.get(2, 3)->value == Value(std::int64_t(2)));
    assert(w.get(2, 4)->changed && w.get(2, 4)->value == Value(true));
    assert(w.get(4, 3)->changed && w.get(4, 3)->value == Value(std::int64_t(112)));
    const_bump = 1;
    assert(ex.trigger(d.id, 1) && ex.tick(d.id) == TickResult::Completed);
    w.refresh(read);
    assert(!w.get(4, 3)->changed && w.get(4, 3)->changes == 2);
    // Stop keeps values for inspection; unload drops them.
    ex.stop(d.id);
    assert(ex.last_value(d.id, 4, 3) && ex.last_value(d.id, 2, 3));
    assert(ex.unload(d.id));
    assert(!ex.last_value(d.id, 4, 3));
    w.refresh(read);
    assert(w.get(4, 3)->has_value);                       // panel keeps the last shown value
    // Reload: a fresh run starts with nothing.
    assert(ex.load(d).ok() && !ex.last_value(d.id, 4, 3));
    w.forget_values();
    w.refresh(read);
    for (const auto& e : w.entries()) assert(!e.has_value);
}

void test_executor_fault_keeps_earlier_values()
{
    counter_value = 0;
    const_bump = 0;
    const auto types = registry();
    BlueprintExecutionHooks hooks;
    GraphExecutor ex(types, hooks);
    // Event(1) -> Counter(2) -> Fail(3) reading Add(4).
    GraphDocument d = sample();
    d.nodes[2] = node(3, Fail);
    assert(ex.load(d).ok());
    assert(ex.trigger(d.id, 1) && ex.tick(d.id) == TickResult::Faulted);
    assert(ex.last_value(d.id, 2, 3) == Value(std::int64_t(1)));
    assert(!ex.last_value(d.id, 4, 3));                    // Fail never read it
}

void test_random_rounds()
{
    std::mt19937 rng(1234);
    for (int round = 0; round < 300; ++round) {
        GraphDocument d;
        d.id = 1;
        const auto count = 1 + rng() % 12;
        for (NodeId id = 1; id <= count; ++id) d.nodes.push_back(node(id, static_cast<std::uint32_t>(1 + rng() % 5)));
        PinWatchList w(1 + rng() % 10);
        for (int op = 0; op < 40; ++op) {
            const NodeId n = rng() % (count + 2);
            switch (rng() % 5) {
            case 0: w.add(n, rng() % 5); break;
            case 1: w.add_outputs(d, n); break;
            case 2: w.toggle_node(d, n); break;
            case 3: w.remove_node(n); break;
            default: w.prune(d); break;
            }
            assert(w.size() <= w.limit());
            for (std::size_t i = 1; i < w.size(); ++i) {
                const auto& a = w.entries()[i - 1];
                const auto& b = w.entries()[i];
                assert(a.node < b.node || (a.node == b.node && a.pin < b.pin));
            }
        }
        w.prune(d);
        for (const auto& e : w.entries()) assert(is_watchable(d, e.node, e.pin));
    }
}
} // namespace

int main()
{
    test_basics();
    test_outputs_and_toggle();
    test_prune();
    test_refresh();
    test_format();
    test_executor_last_value();
    test_executor_fault_keeps_earlier_values();
    test_random_rounds();
    std::puts("blueprint_pin_watch_test: all 8 groups passed");
    return 0;
}

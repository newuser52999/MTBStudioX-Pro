#include "../Source/Core/platformer_physics_character.hpp"

int main()
{
    using namespace mtb::stage;
    using namespace mtb::platformer;

    PhysicsBodyState body{};
    bool accept_velocity = false;
    PhysicsCallbacks callbacks;
    callbacks.ready = [] { return true; };
    callbacks.add_body = [&body](const PhysicsBodyState& value) {
        body = value;
        return true;
    };
    callbacks.set_velocity = [&body, &accept_velocity](
        std::uint64_t id, double vx, double vy) {
        if (!accept_velocity || id != body.object_id) return false;
        body.vx = vx;
        body.vy = vy;
        return true;
    };
    callbacks.set_position = [&body](std::uint64_t id, double x, double y) {
        if (id != body.object_id) return false;
        body.x = x;
        body.y = y;
        return true;
    };
    callbacks.remove_body = [&body](std::uint64_t id) {
        if (id != body.object_id) return false;
        body = {};
        return true;
    };
    callbacks.step = [](double) { return true; };
    callbacks.read_body = [&body](std::uint64_t id, PhysicsBodyState& out) {
        if (id != body.object_id) return false;
        out = body;
        return true;
    };
    callbacks.clear = [] {};

    PhysicsBridge physics;
    if (!physics.select(PhysicsProvider::External, callbacks)) return 1;

    PhysicsCharacter character;
    character.motion().grounded = true;
    character.motion().x = 3.0;
    character.motion().y = 4.0;
    if (!character.attach(physics, 91U, 1.0, 2.0)) return 2;

    const Motion before = character.motion();
    if (character.prepare(physics, Tuning{}, Input{0.0, true, false}, 0.016))
        return 3;
    const Motion after_rejection = character.motion();
    if (after_rejection.x != before.x || after_rejection.y != before.y ||
        after_rejection.vx != before.vx || after_rejection.vy != before.vy ||
        after_rejection.coyote_left != before.coyote_left ||
        after_rejection.jump_buffer_left != before.jump_buffer_left ||
        after_rejection.dash_left != before.dash_left ||
        after_rejection.grounded != before.grounded ||
        after_rejection.can_dash != before.can_dash ||
        after_rejection.double_jump_available != before.double_jump_available)
        return 4;

    accept_velocity = true;
    if (!character.prepare(physics, Tuning{}, Input{0.0, true, false}, 0.016))
        return 5;
    if (character.motion().x != before.x || character.motion().y != before.y ||
        character.motion().vy >= 0.0)
        return 6;

    return 0;
}

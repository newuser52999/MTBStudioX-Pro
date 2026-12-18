#pragma once
// A playable first-person test level built only from the FPS Engine's own
// modules:
//  - fps_player_controller / fps_movement_provider: look and move, resolved by
//    this level's query-only grid movement provider (gravity, jumping, sliding
//    along walls). No collision-free fallback: a refused step keeps the body.
//  - fps_player_vitals: health, a recharging shield, respawn delay and spawn
//    protection.
//  - fps_equipment_inventory: the tagger's abstract charge (loaded + reserve).
//  - fps_npc_behavior: sentry drones that patrol, engage when they see the
//    player, then search where they last saw them or where they heard a shot.
// Collect the three data cores and reach the exit. Tagging a drone twice
// switches it off. World units are metres; the floor is y=0. Map cell (c,r)
// covers x in [c*cell,(c+1)*cell) and z in [r*cell,(r+1)*cell); row 0 is south.
#include "fps_equipment_inventory.hpp"
#include "fps_movement_provider.hpp"
#include "fps_npc_behavior.hpp"
#include "fps_player_controller.hpp"
#include "fps_player_vitals.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

namespace mtb::fps {

struct FpsPlayInput {
    ControllerInput controller{};   // mouse deltas apply once per update()
    bool fire = false;
    bool reload = false;
};

class FpsPlay {
public:
    static constexpr int map_w = 20, map_h = 14;
    static constexpr double cell = 2.0;
    static constexpr double step_seconds = 0.02;         // fixed simulation step
    static constexpr std::uint32_t step_ms = 20;
    static constexpr double gravity = 9.81, jump_speed = 4.6;
    static constexpr double drone_radius = 0.45, drone_height = 1.5;
    static constexpr double drone_sight = 12.0, drone_hearing = 3.0, shot_noise = 14.0;
    static constexpr double drone_fov_degrees = 120.0;
    static constexpr double drone_hit = 10.0, drone_fire_interval = 0.9;
    static constexpr double fire_interval = 0.25, reload_seconds = 1.0, tag_range = 30.0;
    static constexpr double pickup_reach = 1.0;
    static constexpr std::size_t cores_needed = 3;
    static constexpr std::uint64_t player_actor = 1, tagger_id = 1;
    // '#' wall, 'P' start, 'C' data core, '+' medkit, 'a' charge pack, 'E' exit.
    // Row 0 (first string) is the south edge.
    static constexpr std::array<const char*, map_h> layout{{
        "####################",
        "#P....#.......#...C#",
        "#.....#.......#....#",
        "#..##.#.......##.###",
        "#..#..........#....#",
        "#..#.###..###.#.+..#",
        "#.....#....#.......#",
        "###.###....#####.###",
        "#.......#..#.......#",
        "#.C.....#..#.......#",
        "#..###..#..........#",
        "#..#a...####.###...#",
        "#..#........#C...E.#",
        "####################",
    }};

    enum class ItemKind : std::uint8_t { Core, Medkit, Charge };
    struct Item { ItemKind kind; double x, z; bool taken; };
    struct Point { double x, z; };
    struct Drone {
        std::uint64_t id = 0;
        double x = 0, z = 0, heading = 0;   // heading in degrees, 0 = +z
        std::array<Point, 2> route{};
        std::size_t next = 0;
        NpcBehavior brain{};
        int hp = 2;
        double fire_wait = 0;
        Point last_seen{}, marker{};
        bool active = true;
    };
    struct RayHit { double distance = 0; bool x_side = false; int c = 0, r = 0; bool hit = false; };

private:
    PlayerState player_{};
    ControllerTuning tuning_{};
    CharacterShape shape_{0.3, 1.8};
    PlayerVitals vitals_{};
    EquipmentInventory gear_{};
    std::vector<Item> items_;
    std::vector<Drone> drones_;
    Point start_{}, exit_{};
    std::size_t cores_ = 0;
    std::uint64_t next_marker_ = 1;
    double accumulator_ = 0, fire_wait_ = 0, reload_wait_ = 0, message_time_ = 0;
    unsigned deaths_ = 0, tagged_ = 0;
    bool won_ = false, fire_noise_ = false;
    const char* message_ = "";

    void say(const char* text) { message_ = text; message_time_ = 3.0; }
    static Point centre(int c, int r) { return {(c + 0.5) * cell, (r + 0.5) * cell}; }

public:
    FpsPlay() { (void)reset(); }

    [[nodiscard]] static bool wall(int c, int r) noexcept {
        if (c < 0 || r < 0 || c >= map_w || r >= map_h) return true;
        return layout[static_cast<std::size_t>(r)][static_cast<std::size_t>(c)] == '#';
    }
    // Whether a circle of this radius at (x,z) overlaps any wall cell.
    [[nodiscard]] static bool blocked(double x, double z, double radius) noexcept {
        if (!std::isfinite(x) || !std::isfinite(z)) return true;
        const int c0 = static_cast<int>(std::floor((x - radius) / cell));
        const int c1 = static_cast<int>(std::floor((x + radius) / cell));
        const int r0 = static_cast<int>(std::floor((z - radius) / cell));
        const int r1 = static_cast<int>(std::floor((z + radius) / cell));
        for (int r = r0; r <= r1; ++r)
            for (int c = c0; c <= c1; ++c) {
                if (!wall(c, r)) continue;
                const double nx = std::clamp(x, c * cell, (c + 1) * cell);
                const double nz = std::clamp(z, r * cell, (r + 1) * cell);
                if ((x - nx) * (x - nx) + (z - nz) * (z - nz) < radius * radius) return true;
            }
        return false;
    }
    // Grid ray march (DDA) from (x,z) along a unit direction. Used for drawing,
    // drone sight and tag line-of-fire.
    [[nodiscard]] static RayHit cast(double x, double z, double dx, double dz,
                                     double max_distance) noexcept {
        RayHit out;
        int c = static_cast<int>(std::floor(x / cell)), r = static_cast<int>(std::floor(z / cell));
        const double inf = 1e30;
        const double step_x = dx == 0 ? inf : std::abs(cell / dx);
        const double step_z = dz == 0 ? inf : std::abs(cell / dz);
        const int sc = dx < 0 ? -1 : 1, sr = dz < 0 ? -1 : 1;
        double side_x = dx == 0 ? inf : (dx < 0 ? (x - c * cell) / -dx : ((c + 1) * cell - x) / dx);
        double side_z = dz == 0 ? inf : (dz < 0 ? (z - r * cell) / -dz : ((r + 1) * cell - z) / dz);
        for (int guard = 0; guard < 4 * (map_w + map_h); ++guard) {
            double travelled;
            if (side_x < side_z) { travelled = side_x; side_x += step_x; c += sc; out.x_side = true; }
            else { travelled = side_z; side_z += step_z; r += sr; out.x_side = false; }
            if (travelled > max_distance) break;
            if (wall(c, r)) { out.distance = travelled; out.c = c; out.r = r; out.hit = true; return out; }
        }
        out.distance = max_distance;
        return out;
    }
    [[nodiscard]] static bool clear_line(double ax, double az, double bx, double bz) noexcept {
        const double d = std::hypot(bx - ax, bz - az);
        if (d < 1e-9) return true;
        return !cast(ax, az, (bx - ax) / d, (bz - az) / d, d).hit;
    }

    [[nodiscard]] bool reset() {
        player_ = PlayerState{};
        items_.clear();
        drones_.clear();
        cores_ = 0; tagged_ = 0; deaths_ = 0; won_ = false;
        accumulator_ = fire_wait_ = reload_wait_ = 0;
        next_marker_ = 1;
        for (int r = 0; r < map_h; ++r)
            for (int c = 0; c < map_w; ++c) {
                const char t = layout[static_cast<std::size_t>(r)][static_cast<std::size_t>(c)];
                const auto p = centre(c, r);
                if (t == 'P') start_ = p;
                else if (t == 'E') exit_ = p;
                else if (t == 'C') items_.push_back({ItemKind::Core, p.x, p.z, false});
                else if (t == '+') items_.push_back({ItemKind::Medkit, p.x, p.z, false});
                else if (t == 'a') items_.push_back({ItemKind::Charge, p.x, p.z, false});
            }
        // Sentries and their two-point patrol routes, in cells.
        const int routes[4][4] = {{8, 2, 12, 2}, {16, 4, 18, 6}, {2, 8, 6, 8}, {13, 9, 17, 10}};
        std::uint64_t id = 100;
        for (const auto& route : routes) {
            Drone d;
            d.id = id++;
            d.route = {centre(route[0], route[1]), centre(route[2], route[3])};
            d.x = d.route[0].x; d.z = d.route[0].z; d.next = 1;
            if (!d.brain.configure(NpcRules{3000, 1500})) return false;
            drones_.push_back(d);
        }
        VitalsRules rules;
        rules.maximum_health = 100; rules.maximum_shield = 50;
        rules.shield_recharge_per_second = 12; rules.shield_recharge_delay_ms = 3000;
        rules.respawn_delay_ms = 2000; rules.spawn_protection_ms = 1500;
        if (!vitals_.configure_new_match(rules)) return false;
        gear_ = EquipmentInventory{};
        EquipmentItem tagger{tagger_id, ItemResource::Limited, 8, 48, 8, 24};
        if (!gear_.equip(0, tagger) || !gear_.select(0)) return false;
        place_at_start();
        say("Find 3 data cores, then reach the exit");
        return true;
    }

    // Advances real time; runs fixed 20 ms steps. False only if the controller
    // or movement provider refused a step, which the host treats as a restart.
    [[nodiscard]] bool update(double seconds, const FpsPlayInput& input) {
        if (!std::isfinite(seconds) || seconds < 0) return false;
        accumulator_ += (std::min)(seconds, 0.1);
        FpsPlayInput step_input = input;
        bool first = true;
        while (accumulator_ >= step_seconds) {
            accumulator_ -= step_seconds;
            if (!first) { step_input.controller.mouse_right = 0; step_input.controller.mouse_up = 0; }
            first = false;
            if (!step(step_input)) return false;
        }
        // Mouse movement between steps still turns the view.
        if (first && (input.controller.mouse_right != 0 || input.controller.mouse_up != 0)) {
            ControllerInput look{};
            look.mouse_right = input.controller.mouse_right;
            look.mouse_up = input.controller.mouse_up;
            look.jump = player_.controller.previous_jump;
            MotionIntent ignored;
            if (!update_controller(player_.controller, tuning_, look, 1e-6, ignored)) return false;
        }
        return true;
    }

    // Read access for the play window and tests.
    [[nodiscard]] const PlayerState& player() const noexcept { return player_; }
    [[nodiscard]] const ControllerTuning& tuning() const noexcept { return tuning_; }
    [[nodiscard]] const CharacterShape& shape() const noexcept { return shape_; }
    [[nodiscard]] VitalsSnapshot vitals() const noexcept { return vitals_.snapshot(); }
    [[nodiscard]] const VitalsRules& vitals_rules() const noexcept { return vitals_.rules(); }
    [[nodiscard]] std::optional<EquipmentItem> tagger() const noexcept { return gear_.item(0); }
    [[nodiscard]] const std::vector<Item>& items() const noexcept { return items_; }
    [[nodiscard]] const std::vector<Drone>& drones() const noexcept { return drones_; }
    [[nodiscard]] Point start() const noexcept { return start_; }
    [[nodiscard]] Point exit() const noexcept { return exit_; }
    [[nodiscard]] std::size_t cores() const noexcept { return cores_; }
    [[nodiscard]] unsigned deaths() const noexcept { return deaths_; }
    [[nodiscard]] unsigned tagged() const noexcept { return tagged_; }
    [[nodiscard]] bool won() const noexcept { return won_; }
    [[nodiscard]] bool reloading() const noexcept { return reload_wait_ > 0; }
    [[nodiscard]] const char* message() const noexcept { return message_time_ > 0 ? message_ : ""; }
    [[nodiscard]] bool camera(CameraIntent& out) const noexcept {
        return camera_intent(player_.controller, tuning_, player_.body.foot_position, out);
    }

    // Test hooks: move the player or a drone to a known place.
    [[nodiscard]] bool teleport(double x, double z, double yaw_degrees) {
        if (blocked(x, z, shape_.radius) || !std::isfinite(yaw_degrees)) return false;
        player_.body.foot_position = {x, 0, z};
        player_.body.velocity = {};
        player_.body.grounded = true;
        player_.controller.yaw_degrees = yaw_degrees;
        player_.controller.pitch_degrees = 0;
        return true;
    }
    [[nodiscard]] bool place_drone(std::size_t index, double x, double z, double heading) {
        if (index >= drones_.size() || blocked(x, z, drone_radius)) return false;
        drones_[index].x = x; drones_[index].z = z; drones_[index].heading = heading;
        return true;
    }

private:
    void place_at_start() {
        player_.body = BodyState{};
        player_.body.foot_position = {start_.x, 0, start_.z};
        player_.body.grounded = true;
        player_.controller.yaw_degrees = 0;
        player_.controller.pitch_degrees = 0;
    }

    // Query-only movement provider over the level grid: never writes to the
    // level; the result is published by advance_player only when valid.
    [[nodiscard]] std::optional<BodyState> resolve(const MovementQuery& q) const {
        if (q.seconds <= 0 || !q.previous.valid()) return std::nullopt;
        BodyState b = q.previous;
        double vy = b.velocity.y;
        if (b.grounded && q.intent.jump_pressed) vy = jump_speed;
        vy -= gravity * q.seconds;
        double y = b.foot_position.y + vy * q.seconds;
        bool grounded = false;
        if (y <= 0) { y = 0; vy = 0; grounded = true; }
        const double ox = b.foot_position.x, oz = b.foot_position.z;
        double x = ox + q.intent.horizontal_velocity.x * q.seconds;
        if (blocked(x, oz, q.shape.radius)) x = ox;
        double z = oz + q.intent.horizontal_velocity.z * q.seconds;
        if (blocked(x, z, q.shape.radius)) z = oz;
        b.foot_position = {x, y, z};
        b.velocity = {(x - ox) / q.seconds, vy, (z - oz) / q.seconds};
        b.grounded = grounded;
        return b;
    }

    [[nodiscard]] bool step(const FpsPlayInput& input) {
        message_time_ = (std::max)(0.0, message_time_ - step_seconds);
        fire_wait_ = (std::max)(0.0, fire_wait_ - step_seconds);
        fire_noise_ = false;
        if (!vitals_.tick(step_ms)) return false;
        auto life = vitals_.snapshot();
        if (life.eliminated) {
            if (vitals_.can_respawn() && vitals_.respawn()) { place_at_start(); say("Back at the start. Your cores are safe"); }
            update_drones();
            return true;
        }
        if (won_) return true;

        ControllerInput move = input.controller;
        PlayerFrame frame;
        const MovementProvider provider = [this](const MovementQuery& q) { return resolve(q); };
        if (!advance_player(player_, tuning_, shape_, move, step_seconds, provider, frame)) return false;

        if (reload_wait_ > 0) {
            reload_wait_ -= step_seconds;
            if (reload_wait_ <= 0) { reload_wait_ = 0; (void)gear_.replenish_selected(); }
        } else if (input.reload) {
            const auto t = gear_.item(0);
            if (t && t->loaded < t->loaded_capacity && t->reserve > 0) { reload_wait_ = reload_seconds; say("Recharging the tagger"); }
        }
        if (input.fire && fire_wait_ <= 0 && reload_wait_ <= 0) fire();

        collect();
        update_drones();
        if (cores_ >= cores_needed &&
            std::hypot(player_.body.foot_position.x - exit_.x, player_.body.foot_position.z - exit_.z) < pickup_reach) {
            won_ = true;
            say("Level complete");
        }
        return true;
    }

    void fire() {
        fire_wait_ = fire_interval;
        const auto used = gear_.use_selected(1);
        if (used == ItemUseResult::InsufficientResource) {
            const auto t = gear_.item(0);
            say(t && t->reserve > 0 ? "Empty. Press R to recharge" : "Out of charge. Find a charge pack");
            return;
        }
        if (used != ItemUseResult::Used) return;
        fire_noise_ = true;
        const double yaw = radians(player_.controller.yaw_degrees);
        const double fx = std::sin(yaw), fz = std::cos(yaw);
        const double px = player_.body.foot_position.x, pz = player_.body.foot_position.z;
        const double wall_at = cast(px, pz, fx, fz, tag_range).distance;
        Drone* target = nullptr;
        double best = wall_at;
        for (auto& d : drones_) {
            if (!d.active) continue;
            const double vx = d.x - px, vz = d.z - pz;
            const double along = vx * fx + vz * fz;
            if (along <= 0 || along >= best) continue;
            const double across = std::abs(vx * fz - vz * fx);
            if (across <= drone_radius) { best = along; target = &d; }
        }
        if (!target) return;
        if (--target->hp <= 0) {
            target->active = false;
            ++tagged_;
            (void)target->brain.update(NpcObservation{false, 0, 0, 0, false}, step_ms);
            say("Drone switched off");
        } else {
            say("Drone tagged");
        }
    }

    void collect() {
        const double px = player_.body.foot_position.x, pz = player_.body.foot_position.z;
        for (auto& item : items_) {
            if (item.taken || std::hypot(item.x - px, item.z - pz) > pickup_reach) continue;
            switch (item.kind) {
            case ItemKind::Core:
                item.taken = true; ++cores_;
                say(cores_ >= cores_needed ? "All cores found. Get to the exit" : "Data core collected");
                break;
            case ItemKind::Medkit:
                if (vitals_.restore_health(50) > 0) { item.taken = true; say("Health restored"); }
                break;
            case ItemKind::Charge:
                if (gear_.add_reserve(0, 24) > 0) { item.taken = true; say("Charge pack collected"); }
                break;
            }
        }
    }

    [[nodiscard]] bool sees_player(const Drone& d) const {
        const auto life = vitals_.snapshot();
        if (life.eliminated) return false;
        const double px = player_.body.foot_position.x, pz = player_.body.foot_position.z;
        const double dist = std::hypot(px - d.x, pz - d.z);
        if (dist > drone_sight) return false;
        if (dist > drone_hearing) {
            const double h = radians(d.heading);
            const double cosine = ((px - d.x) * std::sin(h) + (pz - d.z) * std::cos(h)) / dist;
            if (cosine < std::cos(radians(drone_fov_degrees / 2))) return false;
        }
        return clear_line(d.x, d.z, px, pz);
    }
    // Moves toward a point, sliding along walls; true when it has arrived.
    static bool walk(Drone& d, Point goal, double speed) {
        const double dx = goal.x - d.x, dz = goal.z - d.z, dist = std::hypot(dx, dz);
        if (dist < 0.3) return true;
        d.heading = std::atan2(dx, dz) * 57.29577951308232;
        const double s = (std::min)(dist, speed * step_seconds);
        const double nx = d.x + dx / dist * s;
        if (!blocked(nx, d.z, drone_radius)) d.x = nx;
        const double nz = d.z + dz / dist * s;
        if (!blocked(d.x, nz, drone_radius)) d.z = nz;
        return false;
    }

    void update_drones() {
        const double px = player_.body.foot_position.x, pz = player_.body.foot_position.z;
        for (auto& d : drones_) {
            if (!d.active) continue;
            const auto before = d.brain.snapshot();
            NpcObservation seen;
            seen.patrol_route_id = d.id;
            const bool sees = sees_player(d);
            if (sees) { seen.observed_actor_id = player_actor; d.last_seen = {px, pz}; }
            if (fire_noise_ && std::hypot(px - d.x, pz - d.z) <= shot_noise) {
                seen.new_interest_marker_id = next_marker_++;
                d.marker = {px, pz};
            }
            if (before.mode == NpcMode::Investigate) {
                const Point goal = before.goal_kind == NpcGoalKind::InterestMarker ? d.marker : d.last_seen;
                seen.arrived_at_previous_goal = std::hypot(goal.x - d.x, goal.z - d.z) < 0.5;
            }
            if (!d.brain.update(seen, step_ms)) continue;
            d.fire_wait = (std::max)(0.0, d.fire_wait - step_seconds);
            const auto now = d.brain.snapshot();
            switch (now.mode) {
            case NpcMode::Patrol:
                if (walk(d, d.route[d.next], 2.2)) d.next = 1 - d.next;
                break;
            case NpcMode::Investigate:
                (void)walk(d, now.goal_kind == NpcGoalKind::InterestMarker ? d.marker : d.last_seen, 2.6);
                break;
            case NpcMode::Engage: {
                const double dist = std::hypot(px - d.x, pz - d.z);
                d.heading = std::atan2(px - d.x, pz - d.z) * 57.29577951308232;
                if (dist > 5.0) (void)walk(d, {px, pz}, 2.8);
                if (d.fire_wait <= 0) {
                    d.fire_wait = drone_fire_interval;
                    const auto hit = vitals_.apply_hit(drone_hit);
                    if (hit.status == VitalHitStatus::Eliminated) { ++deaths_; say("You were taken down"); }
                }
                break;
            }
            case NpcMode::Disabled: case NpcMode::Idle:
                break;
            }
        }
    }
};

} // namespace mtb::fps

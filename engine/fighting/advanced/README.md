# Recovered advanced Fighting candidate
This is the existing standalone draft, not another production runtime. The
WindowsNext MatchRuntime remains authoritative. Namespace isolation prevents
collisions with its Move, InputSample and InputBuffer. Do not instantiate both
authoritative combat simulations in a game.

## Provenance
Recovered source from MTB_Fighting_Future_Input_Verification.zip:
SHA-256 28b4cae65afa9b74aaa9adb935d7b7758ff3775ab1dc322947797d8a76a65eee.
Original recovered implementation SHA-256
68025d092c14c2d62522c46117a044c5889ef7461013320a4434930fcea19f6e;
header 75f63bdcf3773e77f92fe012a72f01dcd37e42a175cc8397c2220f8e12dd5986.
Retained existing future-input fix and snapshot bytes/schema (standalone MBT2;
not project format v9). Changed namespace to mtb::fighting::advanced and parry
activation to an input rising edge, using current and preceding frame samples.
Host must submit inputs for their intended simulation tick in advance.
A parry pressed while locked/paused is not buffered by this change. Existing
five-frame duration and strike/guard/grab policy otherwise unchanged.
No full grapple, ragdoll, rollback networking or nine-device binding claim.

## Integration gate
Claude: review candidate, design a single-authority migration and provider
contract before wiring. Use World::tick_with_workspace(scratch) with a distinct heap-resident World
allocated at setup; do not share it across simultaneous ticks. On this GCC 14.2
host World was 790104 bytes and the workspace tick stack frame measured 49328
bytes (old tick 839440). The legacy tick() wrapper is retained for compatibility
and still has a large stack frame; do not use it on the host thread. External
callback side effects remain outside the transaction. The staging test passed
300 checksum-equivalent ticks, alias/refusal checks and zero ordinary allocations
during workspace tick, plus ASan/UBSan with leak detection disabled. MSVC stack
usage and actual host integration still require verification.
The scoped CMake/CTest harness is a candidate, not executed on this host (CMake
and CTest unavailable). GCC 14.2 strict C++20 direct compilation passed:
original 43 checks, future-input probe, held-parry regression, and coexistence
against fetched WindowsNext headers. Original suite and parry regression
ASan/UBSan passed with leak detection disabled. No hardware/Windows run.

## Timed recovery interruption repair
This incremental patch follows the staging-workspace patch. A timed explicit
transition into Grappled, Knockdown or Recovery cancels the fighter's current
attack, closes its hitbox and emits AttackEnded. If there is no capacity for
both events, the transition leaves state untouched. Further manual transitions
are rejected while the timer is nonzero, consistent with the existing timed
Grappled lock; legacy snapshots containing an attack in a locked state are
normalized at the next unpaused tick. Existing timer expiry and input processing
are retained. No new grapple constraint, throw, ragdoll solver, damage immunity,
or recovery animation is introduced. Inbound hits and scripted damage retain
their existing behavior. MBT2 snapshot layout and project format are unchanged.
The host's actual MTBX recovery policies must still be integrated by Claude.

## Input-history snapshot consistency repair
Apply after the timed-recovery patch. Direction sequences skip queued future
samples before applying the existing tolerance; future input never supplies an
earlier command. The MBT2 loader now enforces strictly increasing occupied
input timestamps (including legal initial tick zero) and the canonical partial
ring head used by InputBuffer::push. A completely filled ring may wrap normally.
Future-window comparisons in submit/load use subtraction after ordering checks
instead of potentially wrapping frame + MaxHistory. No new snapshot fields,
network rollback coordinator, input replay transport or project format changes.

## Grapple and rig-driven ragdoll candidate (20 Dec 2026)

This extends the recovered World, not the existing WindowsNext MatchRuntime.
It incorporates the owner's reference physics design while preserving the
recovered fixed-point combat authority. No WindowsNext production file changed.

- `GrappleDesc` uses World units and explicit 120 Hz ticks. Capture is an
  explicit host-confirmed contact via `begin_grapple`. Existing Level::Grab
  moves retain legacy semantics until authored mappings are reconciled.
  Disjoint generation-checked pairs own both roots, interrupt old move state,
  accept rising-edge BtnTech only in the authored window, and apply one
  bounded release velocity and damage on convergence. The attacker is the
  kinematic anchor, with facing mirrored along X. Four correction substeps
  consume only one gameplay tick. Third-party contact, removal, KO or a
  blocked anchor interrupts ownership. The collision callback is read-only;
  a refusal aborts the entire staged tick. No direct teleports while held.
- Standalone combat snapshot magic MBT2 now has schema **3**. Schema 2
  checkpoints remain readable and are canonicalized to schema 3 on save.
  Active pairs are explicitly serialized, sorted and validated; this is NOT
  a change to Project v9. Older binaries cannot read schema 3. Do not publish
  it as a network/checkpoint protocol until migration and cross-host tests.
- `mtb_fighting_ragdoll` is presentation-only and uses supplied rig and
  world-space animation data (metres). It implements bounded four-substep
  XPBD centre-distance constraints (per-substep multipliers), relative
  quaternion swing/twist limits, spherical floor/nonadjacent self-contact,
  position/rotation animation drives, velocity reconstruction, sleep and
  wake. It is not a full capsule, joint-anchor/inertia-tensor, stage or MTBX
  rigid-body solver. Rig revisions must be immutable and assigned by the
  asset loader. Production rig assets were not available in this pass.
- Presentation `bind` and `advance` consume const World, one post-tick update
  per authoritative frame. The host provides metres per World position unit.
  Knockdown/KO activates from supplied animated pose and root release
  velocity. Previous hitstop freezes the presentation solve; recovery blends
  to animation over 24 simulation ticks. `sample` writes a separate pose.
  Snapshot presentation by value alongside World checkpoints or rebind after
  a seek. The float solver is tested for same-build replay only; never hash
  raw padding or include presentation floats in cross-platform combat hashes.

### SINGLE-AUTHORITY production wiring (Claude-owned)

1. Review the isolated candidate and existing MatchRuntime and team roster.
   Choose either to extend MatchRuntime with the fixed-point constraints or
   deliberately replace its combat lane with World. Do not run two damage,
   movement, team or tick authorities. The current app still uses MatchRuntime.
2. Map the existing nine logical controller slots to fighter generation IDs;
   keep physical enumeration, team ownership and physical Tech binding in
   the shared input/router layer. Use one shared fixed 120 Hz clock; submit
   tick-stamped input and call `tick_with_workspace` on heap-owned scratch.
   Never call the large legacy stack wrapper on the default host thread.
3. Author validated grapple contact definitions and rig assets, configure units
   and local axes, wire stage/MTBX collision without external side effects in
   staging, then route release and tech events from committed simulation
   only. Consume ragdoll presentation poses through the animation/LSR renderer.
   Current root constraint does not implement arbitrary 3D angular anchors,
   multi-anchor joint forces, mass-ratio wrestling, capsule contacts or
   inter-fighter ragdoll collisions. Those remain required for full physics.
4. Register these targets in Claude's integration graph and verify full MSVC
   /W4 /WX, CTest, Clang/GCC sanitizers and rollback transport, v9 project
   loading, 9 physical devices, actual rigs and AMD Ryzen AI 9 HX 470 / 890M
   32 GiB UMA performance. Validate local/online split-screen and exports
   separately. No GPU dependence, external package or CUDA added.

Isolated CMake project: `cmake -S tests/fighting_advanced_recovery -B build/fighting-advanced -DCMAKE_BUILD_TYPE=Release`;
`cmake --build build/fighting-advanced --config Release`;
`ctest --test-dir build/fighting-advanced -C Release --output-on-failure`.
Do not interpret an existing CI pass on the base revision as candidate
verification.

### Evidence from this isolated pass

GCC 14.2.0 Linux x64 C++20 Release, NDEBUG, strict warning flags,
FP contraction disabled and no fast math: all nine direct-compiled test
executables passed (including original 43/43 and 300 workspace parity ticks
with zero measured ordinary allocations, existing input/parry/recovery tests,
new grapple and ragdoll regressions). New grapple and ragdoll test executables
also passed GCC address/undefined sanitizers with leak detection disabled.
See `tests/fighting_advanced_recovery/verification-20261220.log`.
Coexistence headers were retrieved at and matched the observed physics and
graphics-reconcile branches. CMake/CTest, MSVC, Clang, hardware and application
integration were not executed here.

## Follow-up on PR #98 — paired rig constraints and capsule contacts

This pass extends only the existing presentation solver. The prior section's
limitations on sphere-only/inter-fighter presentation collision and multi-anchor
presentation constraints are superseded as follows. Gameplay `World` and its
MBT2 schema 3 bytes remain unchanged.

- Bone proxy now supports an authored local capsule axis and half-length (0 is
  a sphere). Finite segment closest points handle endpoints, parallel overlap,
  crossed capsules, and sphere/capsule degeneracy. Nonadjacent self-collision,
  cross-rig collision, and orientation-dependent flat-floor support are solved
  within each existing substep; broad bounding-sphere rejection avoids obvious
  noncontacts. An isotropic inverse inertia and bounded correction approximate
  contact torque. Adjacent self contacts remain suppressed by design.
- Up to four authored local bone-anchor pairs use accumulated per-substep XPBD
  multipliers on three fixed world axes, inverse mass and scalar inverse inertia,
  with optional relative swing/twist limits and explicit held-pair contact
  suppression. All four 120 Hz substeps and eight iterations are common to both
  rigs; velocity reconstruction occurs once per participating substep. Distinct
  state objects, same floor, valid immutable rigs and anchors required. Pair
  solve keeps both awake; individual sleep resumes after release.
- `apply_pair_impulse` is an OPTIONAL presentation helper, not a gameplay throw.
  It applies equal/opposite impulse at a shared midpoint when authored contacts
  are within 2 cm, including lever-arm angular impulse. It rejects the entire
  operation if velocity caps would be exceeded or a contact is separated.
  A pinned body represents an external support. Never combine this helper with
  World release velocity for the same throw.
- `advance_grapple_pair` is the read-only post-tick adapter. It checks exact
  authoritative attacker/defender generations and a single consecutive frame,
  requires at least one supplied anchor, and stages both presentation updates
  atomically. It rejects reversed owners, duplicate frames, and ended grapples.
  Call it INSTEAD OF individual `advance` on held ticks. Individual `advance`
  refuses a previously bound presentation while World still holds that fighter.
  After release/tech, call individual `advance` once: falling fighter preserves
  the final held pose and takes World's root linear release velocity exactly
  once (angular velocity resets because World does not author angular impulse);
  normal recovery/tech blends toward animation. Prior hitstop gates the joint
  presentation solve. Copy presentation checkpoints together with World and
  immutable asset revisions; anchors and rig data must be replayed identically.
- These are bounded discrete capsule proxies and point constraints, NOT a full
  production rigid-body/MTBX solver, continuous swept collision, arbitrary
  environment triangles or anisotropic inertia, actual imported skeletons,
  network-deterministic floats, or mass-weighted AUTHORITATIVE World wrestling.
  The existing authoritative root lock and combat damage/release policies have
  not changed. Float presentation cannot make gameplay or collision decisions.

Claude: use the new optional presentation adapter only after deciding a single
combat authority and wiring imported rig definitions, actual MTBX/LSR stage
providers, shared input and 120 Hz clock. Do not create a duplicate host solver.
The new tests use authored synthetic fixtures, including 48 bodies and four
anchors, not production asset/performance certification.

Verification: GCC 14.2 strict C++20 Release 10/10 direct executables passed,
including the original 43/43 and 300 workspace parity ticks. Both ragdoll
executables passed ASan/UBSan (leaks disabled); see
`tests/fighting_advanced_recovery/verification-pair-20261220.log` for compiler,
SHA-256 source provenance and literal results. CMake/CTest target is registered
in the isolated project but CMake/CTest/MSVC/Clang/AMD hardware were not run.

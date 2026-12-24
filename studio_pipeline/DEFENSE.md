# Sparring defense

Open **AI sparring**. Normal is selected initially. Click a level or press
**1** Easy, **2** Normal, **3** Hard or **4** Extra Hard. Selecting a level
resets the fight, clears queued attacks and pauses. The choice survives
restarts and reopening sparring in this editor session. **P** plays or pauses.
**R** restarts paused. **D** compares the trained opponent with the original
policy. Both use the same health, collision rules, move timing and damage.

With an XInput controller use D-pad left or right while paused, then Start.
Hold the left stick to move. A jabs, B guards, X throws a roundhouse, Y an
uppercut, LB a spinning heel, RB a side kick and right stick click a palm break.

| Keyboard | Action |
| --- | --- |
| Left and right | Move |
| Z / X | Jab / guard |
| C / V | Roundhouse / uppercut |
| N / J | Spinning heel / side kick |
| K | Two-palm guard break |

Watch both hands draw back. Step away or release guard before the palm hits.
After 18 startup ticks, the palm deals 155 HP against a guard or 60 HP against
an open opponent. The range is 49 stage units, compared with 60 for a jab.
It takes 46 ticks to complete. A guarded jab still deals 25 HP. The HUD counts
the opponent's blocks, landed defense counters and successful guard breaks.

## Difficulty

| Level | First defensive read in ticks | Counter delay after block | Target chance to try a counter | Learned attack choices |
| --- | --- | --- | --- | --- |
| Easy | 10 to 18 | 9 | 30% | None |
| Normal | 7 to 18 | 5 | 80% | 1 in 3 |
| Hard | 5 to 13 | 2 | 80% | 2 in 3 |
| Extra Hard | 1 | 0 | 100% | All |

Simulation runs at 120 Hz. A read is the earliest tick the defense policy can
respond to a visible attack. It still has to finish any committed move. The
extra delay starts after contact. A deterministic sequence varies reactions
and counter attempts within a round. Extra Hard reacts faster than a person.
It cannot read future controller input. Training and evaluation use scripts.

## Learning how to open a guard

The neutral network picks an attack opportunity. The attack selector uses
the last four initiated contacts and recent enemy activity to estimate guard
frequency, range and whether to expect pressure. Forced counter hits are
excluded. Reads reset each round. The five possible plans are a jab, a side
kick, a jab followed by a side kick only after an unguarded hit, a palm break
and a footwork feint. The feint advances five ticks and withdraws nine ticks.
A visible threat can interrupt a plan before its next move begins.
When a palm misses, a longer side kick can replace the next palm attempt
so repeated backsteps do not trap the policy in a loop.

The C++ trainer tests all five plans against 256 matched situations in each
of 20 contexts, for 25,600 exchanges. Each runs for 84 fixed ticks. The score
is total damage dealt less damage received. The small table of scores is
compiled into the game. To reproduce it, build train_pressure, pressure_test,
palm_break_test and difficulty_test alongside the targets below. Run CTest
with the filter "^(pressure.*|palm_break|difficulty)_test$". The training
test writes pressure.csv and pressure.inc and the score check compares that
file against pressure_scores.inc. The level benchmark covers 100 patient,
100 rushing, 100 mixed and 100 evasive scripted matches per level. To run
against a custom neutral model, give difficulty_test the directory containing
active-combat.mtb.

## What the AI learned

The trainer plays 100 scripted exchanges in MTB's MatchRuntime with the same
controllers, hitboxes, move timings, movement and damage as live sparring.
Each must show quarter damage on guard followed by one successful counter.
Each of five original drills covers the original five attacks at four starting gaps,
alternating sides. This gives 60 kick and 40 hand-strike demonstrations.

| Design reference | Drill | Attacker behavior |
| --- | --- | --- |
| Mortal Kombat Trilogy | rush | Fast direct approach |
| Mortal Kombat 9 (2011) | stagger | Stop and start |
| Mortal Kombat X | advance | Continue forward during startup |
| Street Fighter IV | spacing | Retreat and re-enter |
| Street Fighter V | delay | Wait before closing |

These are design prompts. No commercial games were run and no proprietary
assets, frame data, human inputs or recordings were used. There is one shared
policy. The drills do not simulate each title's specific high/low rules,
combos, special moves or cancel windows.

A CART decision tree clones the defender's choices from spacing, the visible
technique's timing and confirmed guard contact. It can wait, advance, guard,
advance under guard or answer with jab, uppercut or side kick. It sees no
pending player input. The game requires confirmed contact before a learned
counter. The original bundled or active-combat.mtb network still plays neutral.
This is a compiled policy. New play sessions do not rewrite the model.

## Reproduce

From the repository root with CMake and a C++17 compiler, run

    cmake -S WindowsNext -B build -DBUILD_TESTING=ON -DMTB_FULL_TEST_SUITE=ON
    cmake --build build --config Release --target train_defense defense_test sparring_test
    ctest --test-dir build -C Release -V -R "^(defense.*|sparring)_test$"

The training test writes defensive-demos.csv and retrained.inc to the build
directory. Each row contains pre-step positions, controller inputs,
observations, the teacher action (- outside decision frames) and post-step HP.
Gap and reach difference use quarter units. Move IDs 1 through 5 are jab,
roundhouse, uppercut, spinning heel and side kick. The next test compares
the generated tree to defense_tree.inc. To adopt changed demonstrations,
review the CSV and tree, replace the include and rebuild before retesting. Retrain the pressure scores too if the defense tree changes.

The defense match test compares Extra Hard and the original policy against the same scripts.
It uses 100 rounds per repeated move across five approach distances and
20 delays, plus 200 seeded mixed rounds with varying intervals, guards
and sides. Move 0 in the report means mixed. Each round has a 20 second
limit. Damage-based block rates exclude KOs because HP clips at zero.
Wins against scripted players cannot predict win rates against people.

## Stress test

Build and run sparring_endurance_test for 2,400 additional bouts across
all four levels. The player scripts punish recovery, bait guard breaks or
switch from guard to rush. The test checks that neither fighter overlaps
the other and that each match finishes within 30 simulated seconds.
A pass does not require the AI to win. The original 100 demonstrations,
the attack training exchanges and the evaluation scripts serve separate roles.

# Sparring defense

Open the Windows sparring preview. P starts or pauses play. D switches between
the original opponent and learned defense, restarting the round paused.
The HUD counts guarded hits and unguarded hits from confirmed counter attempts.
Try C (roundhouse), N (spinning heel) or J (side kick). Use X to guard and Z
to punish an opening. V is an uppercut. The training runs at 120 simulation
steps per second, independent of rendering speed.

## What the AI learned

The trainer plays 100 scripted exchanges in MTB's MatchRuntime with the same
controllers, hitboxes, move timings, movement and damage as live sparring.
Each must show quarter damage on guard followed by one successful counter.
Each of five original drills covers all five attacks at four starting gaps,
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
review the CSV and tree, replace the include and rebuild before retesting.

The independent match test runs both policies against the same scripts.
It uses 100 rounds per repeated move across five approach distances and
20 delays, plus 200 seeded mixed rounds with varying intervals, guards
and sides. Move 0 in the report means mixed. Each round has a 20 second
limit. Damage-based block rates exclude KOs because HP clips at zero.
Wins against scripted players cannot predict win rates against people.

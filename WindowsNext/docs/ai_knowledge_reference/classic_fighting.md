# Classic arcade fighting knowledge — Project V9
User-supplied MKT-inspired formulas; historical fidelity unverified. Reference only, not original game source. Preserve existing fighting engine.
- Health preset Hmax=166 (configurable); damage percent=floor(100*raw/Hmax), use widened arithmetic. Clamp health to [0,Hmax].
- Binary protection: applied=base/2 (nonnegative integer truncation) when flag active, otherwise base. Optional aggressor additive bonus; order and amount configurable, not verified historical behavior.
- Negative-up coordinates: v'=v+g; y'=min(0,y+v'); clear downward velocity at landing. This is semi-implicit Euler, correcting supplied ground clamp. Use fixed-point units and checked widened intermediates. Convert 60 Hz tuning to 120 Hz: velocity per tick halves, acceleration per tick quarters; retain fractional precision. Do not claim exact trajectory parity.
- Juggle admission: compare current count against configured limit before accepting hit; increment only accepted airborne hits; reset on explicit combo termination. Specify inclusive/exclusive boundary in ruleset.
- Stamina: R'=clamp(R-runDrain-attackDrain,0,Rmax); regeneration after cooldown, use fixed-point per-tick rates.
- AABB inclusive overlap: axmin<=bxmax && axmax>=bxmin && aymin<=bymax && aymax>=bymin. Reject inverted boxes; use per-frame active hitboxes, hit deduplication and swept tests when necessary.
- AI: difficulty 0..9, probability threshold 0..100, deterministic RNG, configurable reaction delay; input-reading only as explicitly selected arcade behavior. Historical difficulty thresholds unverified.
- LCG: uint32 state = a*state+c modulo 2^32; separate frame counter; constants unknown for original game. Prefer independent deterministic RNG streams and unbiased bounded sampling for new runtime.
- Snapshot all combat flags, counters, timers and RNG state for rollback; nine internal slots, maximum four local; no CUDA, CPU fallback, 120 Hz.
## User-provided reference candidates
https://gamegenie.com/cheats/gameshark/ps1/mkt.html
https://wiki.supercombo.gg/w/Ultimate_Mortal_Kombat_3/HUD
https://wiki.supercombo.gg/w/Ultimate_Mortal_Kombat_3/System
https://www.youtube.com/watch?v=l4GqxipJugA
https://www.youtube.com/watch?v=F08SrSh71dM
These links have not been independently verified; UMK3 references do not establish MKT implementation identity. No proprietary code or assets imported.
## Tests required
Odd damage, zero health, overflow, landing, 60/120 Hz comparison, juggle boundary, cooldown, touching/inverted boxes, RNG replay and rollback parity. No runtime wiring or tests claimed.

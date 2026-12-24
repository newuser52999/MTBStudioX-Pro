# RPG progression and economy — reference candidates

Source: user-supplied Fable II, Witcher 3, Amalur and Dragon's Dogma 2 inspired formulas and C++20 examples. Historical fidelity and third-party source licensing not independently verified; no proprietary game code imported. Reference only, not runtime integration.

## Shared mechanics
- Toxicity multiplier 1+min(0.75,0.0075*toxicity); validate nonnegative toxicity, adrenaline 0..3, resistance bounds and explicit immunity before minimum damage. Shield absorbs min(shield,damage); overflow passes through once. Track active potion floors and expiry independently.
- Fate combo multiplier 1+0.05*min(combo,10). Use confirmed hit events, explicit activation and expiry boundaries, rational local time scale 1/4 with global 120 Hz authority. XP awards use unique encounter IDs; damage-derived XP is illustrative, not verified original behavior.
- Loss gauge: actual HP damage D=min(current HP,post-mitigation damage); cap'=max(floor,cap-alpha*D); HP'=min(cap',max(0,HP-D)). Rest restores cap under explicit rules. Knockdown uses shared poise and MTBX contact events, bounded decay, recovery state and configurable weak-point multipliers.
- Will charge: candidate tier=min(cap,1+held_ticks/78) for 0.65 seconds per tier at 120 Hz. Validate cap 1..5, require active charge, consume release edge once. Precompute tier multipliers L^1.45 with documented rounding; targeted 1.35 and area 0.85 are illustrative. Rhythm windows authored at 30 Hz convert to four ticks per frame, with half-open bounds.
- Property rent candidate floor(0.025*value*(1+0.15*(stars-1))*town_factor*(1+slider)); stars 1..5, slider -1..1, nonnegative bounded value and town factor. Use checked fixed-point currency, unique property/period transaction IDs, event scheduling every 36000 simulation ticks if simulation-time rent is selected. Wall-clock/offline rent is a separate explicit policy; never replay external transactions during rollback. Morality and purity independently clamp to [-1000,1000]; appearance is derived, not authoritative gameplay state.

## Regression fixtures
Fable sample: 330 charge ticks => tier 5; headshot 92*2*3=552; rent 8400 per period, 3 periods => gold 30200, purity 46. Loss gauge example: cap 2253, HP 1980 after 420 damage from 2400. Test zero HP, immunity, exact charge boundaries, duplicate rent events, overflow, shield overflow, time dilation and rollback parity. Supplied benchmark uses deprecated volatile compound assignment; replace with observable checksum and measure actual work. No compilation or runtime tests performed for this record.

## Integration
Recover existing combat, status, ability, progression, SIM MAKE economy and MTBX interfaces before implementing. No new gameplay profile or duplicate engine. Project V9, C++20, CPU fallback, AMD 32 GiB UMA. Protected GUI/build files untouched.

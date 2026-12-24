# Classic fighting 120 Hz timing — Project V9
User supplied Python explicit Euler example, positive-up coordinates. Reference only.
60 Hz: y'=y+v; v'=v-g. Two 120 Hz steps displace 2u-h, where h=g/4. Set u=v/2+g/8 so 2u-h=v. (Positive-up gravity magnitude g.) After two steps u'=u-g/2, preserving correspondence. Negative-up signed acceleration convention instead uses u=v/2-a/8.
Use widened integer representation with eight fractional subdivisions of original fixed-point units: U=4*v+g, G=2*g, Y=8*y. Update Y+=U; U-=G. Exact paired samples before clamping if no overflow. Bound inputs and checked arithmetic. Do not truncate with shifts.
Strict parity of peak/landing/events requires authoritative 60 Hz samples and interpolation or explicitly quantized event timing; intermediate 120 Hz samples can exceed sampled peak or cross ground earlier.
Double startup/active/recovery tick counts with overflow checks. Define transition order and zero-duration phase skipping; reject invalid move data. Store move ID rather than raw pointer in rollback snapshots. Reset damage protection on configured combo termination, not necessarily landing. Prevent duplicate hits per swing/target.
Test paired sample parity, odd constants, negative velocity, ground crossing, zero-duration phases, rollback and overflow. Existing fighting engine remains authoritative. No implementation or test execution claimed.

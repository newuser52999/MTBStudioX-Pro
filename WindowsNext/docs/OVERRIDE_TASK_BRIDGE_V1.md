# Override Task Bridge V1

## Purpose

Connect the strict chat/TXT parser and scoped override policy into a bounded, single-use task-authorisation lifecycle. This is a task-permission bridge, not an arbitrary command shell and not a task executor.

## API

Header: `WindowsNext/Source/Core/intelligence/override_task_bridge.hpp`

- `OverrideTaskBridge::submit(...)`: parse request, evaluate policy, and create a bounded grant only when both stages pass.
- `begin_task(grant_id, task_id, now_ms, out)`: consume the grant exactly once and issue a task authorization.
- `TaskAuthorization` is an opaque token: its grant ID, task, scope and expiry are private; callers can only default-construct an invalid token or copy a token issued by the bridge.\n- `task_authorized(auth, now_ms)`: validate that the task remains active, within its exact scope and before expiry, including a match against the original grant expiry.
- `finish_task(grant_id)`: revoke task authorization immediately.
- `prune(now_ms)`: reclaim finished and expired grant state.
- Grant capacity is bounded (default 256); capacity exhaustion fails closed.

## Lifecycle

1. Chat/TXT content is parsed into a proposal.
2. Trusted caller provides source, monotonic time, current privacy permissions and trusted UI authorization separately.
3. Policy validates mode, scope, boundary, user confirmation, project-owner authority and independent external permissions.
4. A grant is created only after policy approval.
5. The executor starts the exact named task once.
6. The executor checks task authorization before each protected operation and at safe cancellation points.
7. The executor calls finish_task on completion/cancellation; expired grants are rejected and can be pruned.

Zero-duration requests are one-start grants and must be consumed at the same monotonic tick at which they were issued. Temporary grants must be consumed before expiry and remain valid only until expiry. The executor must stop/revoke work when task_authorized returns false.

## Security integration requirements

- The executor must map each operation to a specific `OverrideScope`; do not treat any grant as a universal capability.
- A LearningApproval grant must not implicitly grant file writes, internet access, provider use, or project-protection changes.
- Internet/provider/private-data permissions remain separately configured and checked at the point of use.
- Never interpret a task description as executable shell, C++, JavaScript or SQL. Use typed task handlers.
- Chat/TXT content cannot supply trusted confirmation or project ownership.
- The executor must use a trusted monotonic clock and not accept timestamps from user text.
- Call `task_authorized` at every permission-sensitive boundary, not only at task start.
- Call `finish_task` in a scope guard/finally path on success, failure or cancellation.
- Do not share one UserOverridePolicy instance across unsynchronised callers outside this bridge; the current policy object itself is not internally thread-safe.

## Verification

Standalone test: `WindowsNext/Tests/intelligence/override_task_bridge_test.cpp`.

CTest target: `override_task_bridge_test`, registered in `WindowsNext/Tests/intelligence/user_override_policy_standalone/CMakeLists.txt`.

Run:

```sh
cmake -S WindowsNext/Tests/intelligence/user_override_policy_standalone -B build/user-override
cmake --build build/user-override --config Release
ctest --test-dir build/user-override -C Release --output-on-failure
```

Compilation and test execution remain pending. This bridge is not yet wired to the product chat UI, TXT importer, or real learning/task executor.

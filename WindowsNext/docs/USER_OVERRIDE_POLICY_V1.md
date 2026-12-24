# MTBStudioX Pro — User Override Policy V1

## Purpose

Provide a user-invoked, task-scoped way to relax MTBStudioX Pro's own workflow gates for a requested task or learning operation. The same request format can be entered in the AI chat box or imported from TXT.

## Chat/TXT request format

```text
Override mode: Temporary
Task: learn-restir-reservoir-resampling
Scope: LearningApproval
Reason: Research and retain formulas, references, implementation notes and benchmark ideas.
Duration: 30 minutes
```

A TXT file is an instruction proposal, not proof of user consent. Parsing a chat message or TXT file must never set the trusted confirmation or project-owner authorisation fields. The UI must show the exact scope, target project, duration, network/data implications and affected files, then obtain a separate user confirmation. Project ownership must be established by the application's project/identity service.

## Modes

- Protected: default; no override.
- Unprotect: one explicitly authorised MTB-owned or user-owned project protection at a time.
- Selective: one named MTB-owned workflow scope.
- Temporary: one named scope with a maximum duration of 24 hours.
- Advanced: explicit multi-step configuration through trusted settings UI; never a blanket disable switch.

Chat/TXT grants are never permanent. Persistent preferences must be changed separately in Settings with an explicit confirmation and audit event.

## Scope and boundaries

Overridable, when properly authorised: MTB-owned workflow approvals, learning approvals, model routing, research scope, sandboxed experiments, and user-owned project protections.

Independent permissions remain independent: internet access, external provider access, external data consent, and private-project-data consent must each be enabled in their own privacy controls. An override cannot manufacture those permissions.

Never overridable by this feature: third-party DRM or access-control circumvention, unauthorised access, privacy/security boundaries, licensing restrictions, or safeguards against serious harm. When denied, the assistant should explain the reason and offer a safe alternative.

## Implementation contract

- Header: `WindowsNext/Source/Core/intelligence/user_override_policy.hpp`
- Namespace: `mtb::ai::override_v1`
- Trusted confirmation is supplied separately using `AuthorizationContext`; never deserialize it from user-authored content.
- Every grant and denial is recorded in a bounded in-memory audit log.
- One-request grants are returned to the caller and must be consumed once then discarded.
- Temporary grants expire; duration is capped at 24 hours and checked for integer overflow.
- Scope and boundary classes must match exactly.
- This module is a policy foundation, not yet wired to the React/Qt chat UI, TXT importer, persistent audit storage, or execution router.

## Verification

A standalone C++20 test is provided at `WindowsNext/Tests/intelligence/user_override_policy_test.cpp`, with a standalone CMake target under `WindowsNext/Tests/intelligence/user_override_policy_standalone`. Run:

```sh
cmake -S WindowsNext/Tests/intelligence/user_override_policy_standalone -B build/user-override
cmake --build build/user-override --config Release
ctest --test-dir build/user-override -C Release --output-on-failure
```

Compilation and test execution are pending CI/local runner verification; source files and tests have been committed to the feature branch only.

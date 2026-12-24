# Override Command Interpreter V1

## Purpose

Convert explicit user-authored chat or TXT instructions into a bounded override proposal. This parser does not grant permissions, execute tasks, change settings, or infer user consent.

## Command format

```text
mode=Temporary
task=learn-restir
scope=LearningApproval
reason=Research formulas, references and candidate implementations
duration_ms=1800000
```

Required fields: `mode`, `task`, `scope`, `reason`.
Optional field: `duration_ms` (required for Temporary mode).
Comments begin with `#`.

Supported modes: Protected, Unprotect, Selective, Temporary, Advanced.

Supported scopes: WorkflowApproval, LearningApproval, ModelRouting, ResearchScope, ProjectOwnedProtection, SandboxedExperimentExecution, InternetAccess, ExternalProviderUse, ExternalDataDisclosure.

## Trust model

- The caller supplies RequestSource (Chat/TextFile/Settings); source is not trusted from the text.
- The caller supplies monotonic time; the file cannot set expiry start time.
- The parser rejects unknown keys, including confirmation, owner-authority and universal-bypass assertions.
- Parsing only returns an OverrideRequest proposal. The policy engine must evaluate it.
- Trusted UI confirmation and project-owner authorisation are passed separately using AuthorizationContext.
- Internet, provider and data permissions remain independent settings; the parser cannot enable them.

## Bounds

- Maximum command size: 4096 bytes.
- Maximum non-empty, non-comment fields: 12.
- Maximum field value: 2048 bytes.
- Task ID and reason retain policy-level limits.
- Temporary duration: 1 ms to 24 hours.
- Duplicate fields, malformed lines, unknown keys, unknown enums and arithmetic overflow are rejected.

## Current integration state

Implemented:
- `override_command_parser.hpp`
- `override_command_parser_test.cpp`
- Standalone CMake/CTest registration alongside the policy test.

Not yet wired:
- Product chat UI and Qt bridge.
- TXT upload/import flow.
- Task execution router and one-request grant consumption.
- Durable audit storage and settings UI.

Do not claim the user override feature is production-operational until those integrations and tests pass.

# Voice Generator providers

**Owner's rule (2026-12-14): free providers only.** No paid or API-key voice
services (ElevenLabs, Azure, OpenAI and similar) are to be added, by any
assistant. The online slot in `SpeechGenerationService` stays unused.

| Provider | Runs | Licence / cost | Status |
| --- | --- | --- | --- |
| Windows built-in voices (SAPI 5) | Offline, every Windows 10/11 PC | Free, part of Windows | Claude: `Source/AppShell/windows_speech_provider.hpp` |
| Kokoro | Offline, local Python worker | Free, Apache-2.0 (check each voice's terms) | Researched in `integrations/Kokoro`; not installed or wired |
| Piper | Offline, local | Free (check each voice's licence before shipping) | Not started |

All providers plug into `Core/speech_generation_service.hpp` as the local
provider, run in `LocalOnly` mode, and produce a WAV that is imported into
the project like any other audio. Nothing is downloaded or sent anywhere
without the user's explicit action.

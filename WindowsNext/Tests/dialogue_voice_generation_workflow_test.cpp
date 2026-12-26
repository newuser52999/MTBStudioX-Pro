#include "../Source/Core/dialogue_voice_generation_workflow.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace {
void tag(std::vector<std::uint8_t>& out, const char* value)
{
    for (int i = 0; i < 4; ++i)
        out.push_back(static_cast<std::uint8_t>(value[i]));
}
void u16(std::vector<std::uint8_t>& out, std::uint16_t value)
{
    out.push_back(static_cast<std::uint8_t>(value & 0xffU));
    out.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xffU));
}
void u32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    for (unsigned shift = 0; shift < 32U; shift += 8U)
        out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xffU));
}
std::vector<std::uint8_t> make_wav()
{
    std::vector<std::uint8_t> out;
    tag(out, "RIFF"); u32(out, 44U); tag(out, "WAVE");
    tag(out, "fmt "); u32(out, 16U); u16(out, 1U); u16(out, 1U);
    u32(out, 48000U); u32(out, 96000U); u16(out, 2U); u16(out, 16U);
    tag(out, "data"); u32(out, 8U);
    u16(out, 0U); u16(out, 4096U); u16(out, 8192U); u16(out, 4096U);
    return out;
}
class LocalProvider final : public mtb::audio::SpeechProvider {
public:
    unsigned calls = 0;
    mtb::audio::SpeechProviderKind kind() const override
    { return mtb::audio::SpeechProviderKind::Local; }
    bool available() const override { return true; }
    bool synthesize(const mtb::audio::SpeechRequest&,
                    std::vector<std::uint8_t>& output) override
    { ++calls; output = make_wav(); return true; }
};
}

int main()
{
    namespace fs = std::filesystem;
    using namespace mtb::audio;
    using namespace mtb::sim_make;

    const auto root = fs::temp_directory_path() /
        ("mtb_dialogue_voice_workflow_" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(root)) return 1;
    struct Cleanup {
        fs::path path;
        ~Cleanup() { std::error_code error; fs::remove_all(path, error); }
    } cleanup{root};

    AssetCatalog catalog;
    if (!catalog.add({100U, EngineId::Fighting, AssetKind::Character,
                      "Hero", "Characters/hero.glb", "hero-hash",
                      AssetState::Imported})) return 2;

    LocalProvider provider;
    SpeechGenerationService service;
    service.set_local_provider(&provider);
    service.set_routing_mode(SpeechRoutingMode::LocalOnly);

    SpeechRequest request;
    request.text = "Welcome back";
    request.locale = "en-AU";
    request.voice_id = "narrator";

    DialogueTrack track;
    if (!track.add({7U, 100U, 2500U, "Welcome back", "en-AU", 0U}))
        return 3;

    mtb::character::CharacterVoiceAssignments assignments;
    VoiceParameters parameters;
    parameters.pitch_semitones = 1.5f;
    parameters.speed = 1.1f;
    parameters.volume = 0.75f;

    const auto outcome = generate_assign_dialogue_voice(
        service, request, root, 200U, "Hero narrator", EngineId::Fighting,
        100U, 7U, parameters, catalog, assignments, track);
    if (!outcome.generated || !outcome.assigned || !outcome.cue_updated ||
        outcome.used_online || outcome.voice_asset_id != 200U ||
        provider.calls != 1U) return 4;

    const auto* cue = track.find(7U);
    const auto* assignment = assignments.find(100U);
    if (!cue || cue->voice_asset_id != 200U ||
        cue->text != "Welcome back" || cue->start_ms != 100U ||
        cue->end_ms != 2500U || !assignment ||
        assignment->voice_asset_id != 200U ||
        assignment->parameters.pitch_semitones != 1.5f ||
        assignment->parameters.speed != 1.1f ||
        assignment->parameters.volume != 0.75f) return 5;

    DialogueVoiceBinding binding;
    if (!resolve_dialogue_voice(100U, EngineId::Fighting,
                                assignments, catalog, binding) ||
        binding.voice_asset_id != cue->voice_asset_id) return 6;

    // Invalid character/cue requests are rejected before synthesis starts.
    const auto calls_before = provider.calls;
    const auto rejected = generate_assign_dialogue_voice(
        service, request, root, 201U, "Invalid", EngineId::Fighting,
        999U, 7U, parameters, catalog, assignments, track);
    if (rejected.generated || provider.calls != calls_before ||
        catalog.find(201U) != nullptr) return 7;

    // Reusing an existing asset ID is rejected without overwriting it.
    const auto duplicate = generate_assign_dialogue_voice(
        service, request, root, 200U, "Duplicate", EngineId::Fighting,
        100U, 7U, parameters, catalog, assignments, track);
    if (duplicate.generated || provider.calls != calls_before ||
        track.find(7U)->voice_asset_id != 200U) return 8;

    return 0;
}

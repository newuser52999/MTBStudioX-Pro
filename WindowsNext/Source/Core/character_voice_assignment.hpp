#pragma once

#include "character_model.hpp"
#include "sim_make_asset_catalog.hpp"
#include "voice_parameters.hpp"

#include <algorithm>
#include <cstdint>
#include <iomanip>
#include <istream>
#include <limits>
#include <ostream>
#include <utility>
#include <vector>

namespace mtb::character {

// Kept beside the shared character/asset models rather than embedding runtime
// pointers in CharacterModel. Assignments therefore survive model save/load and
// can be shared by the editor, dialogue system and runtime.
struct VoiceAssignment final {
    std::uint64_t character_asset_id = 0;
    std::uint64_t voice_asset_id = 0;
    audio::VoiceParameters parameters{};
};

class CharacterVoiceAssignments final {
    std::vector<VoiceAssignment> assignments_;

    static bool valid_assets(const VoiceAssignment& assignment,
                             sim_make::EngineId engine,
                             const sim_make::AssetCatalog& assets)
    {
        if (assignment.character_asset_id == 0U ||
            assignment.voice_asset_id == 0U ||
            assignment.character_asset_id == assignment.voice_asset_id ||
            !assignment.parameters.valid()) {
            return false;
        }

        const auto* character = assets.find(assignment.character_asset_id);
        const auto* voice = assets.find(assignment.voice_asset_id);
        return character && voice &&
               character->engine == engine &&
               voice->engine == engine &&
               character->kind == sim_make::AssetKind::Character &&
               voice->kind == sim_make::AssetKind::Audio &&
               character->state == sim_make::AssetState::Imported &&
               voice->state == sim_make::AssetState::Imported;
    }

public:
    const std::vector<VoiceAssignment>& records() const noexcept
    {
        return assignments_;
    }

    const VoiceAssignment* find(std::uint64_t character_asset_id) const noexcept
    {
        for (const auto& assignment : assignments_) {
            if (assignment.character_asset_id == character_asset_id) {
                return &assignment;
            }
        }
        return nullptr;
    }

    bool assign(std::uint64_t character_asset_id,
                std::uint64_t voice_asset_id,
                sim_make::EngineId engine,
                const audio::VoiceParameters& parameters,
                const sim_make::AssetCatalog& assets)
    {
        VoiceAssignment candidate{
            character_asset_id, voice_asset_id, parameters};
        if (!valid_assets(candidate, engine, assets)) {
            return false;
        }

        auto existing = std::find_if(
            assignments_.begin(), assignments_.end(),
            [character_asset_id](const VoiceAssignment& item) {
                return item.character_asset_id == character_asset_id;
            });

        if (existing != assignments_.end()) {
            *existing = candidate;
            return true;
        }

        if (assignments_.size() >= 100'000U) {
            return false;
        }
        assignments_.push_back(candidate);
        return true;
    }

    bool remove(std::uint64_t character_asset_id) noexcept
    {
        const auto existing = std::find_if(
            assignments_.begin(), assignments_.end(),
            [character_asset_id](const VoiceAssignment& item) {
                return item.character_asset_id == character_asset_id;
            });
        if (existing == assignments_.end()) {
            return false;
        }
        assignments_.erase(existing);
        return true;
    }

    bool save(std::ostream& out) const
    {
        if (assignments_.size() > 100'000U) {
            return false;
        }

        out << std::setprecision(
                   std::numeric_limits<float>::max_digits10)
            << "MTB_CHARACTER_VOICES_1 " << assignments_.size() << '\n';
        for (const auto& assignment : assignments_) {
            if (assignment.character_asset_id == 0U ||
                assignment.voice_asset_id == 0U ||
                !assignment.parameters.valid()) {
                return false;
            }
            out << assignment.character_asset_id << ' '
                << assignment.voice_asset_id << ' '
                << assignment.parameters.pitch_semitones << ' '
                << assignment.parameters.speed << ' '
                << assignment.parameters.volume << '\n';
        }
        return static_cast<bool>(out);
    }

    bool load(std::istream& in, sim_make::EngineId engine,
              const sim_make::AssetCatalog& assets)
    {
        std::string magic;
        std::size_t count = 0;
        if (!(in >> magic >> count) ||
            magic != "MTB_CHARACTER_VOICES_1" ||
            count > 100'000U) {
            return false;
        }

        std::vector<VoiceAssignment> next;
        next.reserve(count);
        for (std::size_t index = 0; index < count; ++index) {
            VoiceAssignment assignment;
            if (!(in >> assignment.character_asset_id >>
                  assignment.voice_asset_id >>
                  assignment.parameters.pitch_semitones >>
                  assignment.parameters.speed >>
                  assignment.parameters.volume) ||
                !valid_assets(assignment, engine, assets)) {
                return false;
            }

            for (const auto& existing : next) {
                if (existing.character_asset_id ==
                    assignment.character_asset_id) {
                    return false;
                }
            }
            next.push_back(assignment);
        }

        in >> std::ws;
        if (!in.eof()) {
            return false;
        }

        assignments_ = std::move(next);
        return true;
    }
};

} // namespace mtb::character

#pragma once
// Offline, deterministic prompt planning for "AI Assisted" and "Hybrid"
// creation. It reads keywords from the user's prompt or TXT file and turns
// them into Core generation requests. No network, no paid service, and the
// same prompt always gives the same result (the seed is a hash of the text).
// A local model can replace this later behind the same PromptPlan interface.
#include "../Core/character_generation.hpp"
#include "../Core/stage_generation.hpp"
#include <QRegularExpression>
#include <QString>
#include <QStringList>

namespace mtb::editor {
enum class Framework;

struct PromptPlan {
 character::GenerationRequest character;
 stage::StageGenerationRequest stage;
 QString summary;
};

inline std::uint32_t prompt_seed(const QString& text){
 std::uint32_t h=2166136261u;
 for(const QChar c:text.toLower())if(!c.isSpace()){h^=c.unicode();h*=16777619u;}
 return h?h:1u;
}

inline PromptPlan interpret_prompt(const QString& prompt,Framework){
 PromptPlan plan;
 const QString text=prompt.toLower();
 auto has=[&](std::initializer_list<const char*> words){
  for(const char* w:words)if(text.contains(QRegularExpression(QStringLiteral("\\b%1").arg(QLatin1String(w)))))return true;
  return false;
 };
 QStringList notes;
 plan.character.seed=plan.stage.seed=prompt_seed(prompt);
 using character::BodyType;
 if(has({"slim","thin","lean","agile","ninja"}))plan.character.type=BodyType::Slim;
 else if(has({"muscular","strong","brawler","bodybuilder","wrestler"}))plan.character.type=BodyType::Muscular;
 else if(has({"large","giant","heavy","big","tank"}))plan.character.type=BodyType::Large;
 else if(has({"curvy"}))plan.character.type=BodyType::Curvy;
 else plan.character.type=BodyType::Athletic;
 static const char* type_names[]={"slim","athletic","curvy","muscular","large"};
 notes<<QStringLiteral("%1 character").arg(type_names[static_cast<unsigned>(plan.character.type)]);
 plan.character.variation=has({"unique","varied","random","wild"})?0.4:has({"standard","plain","simple"})?0.05:0.15;

 // A name is one or two capitalised words after "named"/"called": "named Rex Storm".
 const QRegularExpression named(QStringLiteral("\\b(?:named|called)\\s+([A-Z][\\w'-]{0,23}(?:\\s+[A-Z][\\w'-]{0,23})?)"));
 const auto match=named.match(prompt);
 if(match.hasMatch())plan.character.name=match.captured(1).trimmed().toStdWString();

 using stage::GenerationPreset;
 if(has({"terrace","cliff","step","temple","ruin","castle"}))plan.stage.preset=GenerationPreset::Terraces;
 else if(has({"hill","mountain","forest","rolling","valley"}))plan.stage.preset=GenerationPreset::Hills;
 else plan.stage.preset=GenerationPreset::Plains;
 static const char* preset_names[]={"plains","hills","terraces"};
 if(has({"huge","long","vast","epic"}))plan.stage.segments=64;
 else if(has({"short","small","tiny","arena"}))plan.stage.segments=8;
 else plan.stage.segments=24;
 notes<<QStringLiteral("%1 stage, %2 segments").arg(preset_names[static_cast<unsigned>(plan.stage.preset)]).arg(plan.stage.segments);
 notes<<QStringLiteral("seed %1").arg(plan.stage.seed);
 plan.summary=notes.join(QStringLiteral(", "));
 return plan;
}
}

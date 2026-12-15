#pragma once
#include "speech_generation_service.hpp"
#include "kokoro_provider_contract.hpp"
#include "kokoro_worker_process.hpp"
#include <functional>
#include <utility>

namespace mtb::audio::kokoro {
// Host supplies a configured local worker transport. No implicit network fallback.
class KokoroSpeechProvider final : public SpeechProvider {
public:
 using Worker = std::function<bool(const KokoroSynthesisRequest&, std::vector<std::uint8_t>&)>;
 explicit KokoroSpeechProvider(Worker worker, bool enabled=false)
  : worker_(std::move(worker)), enabled_(enabled) {}
 explicit KokoroSpeechProvider(const KokoroWorkerProcess& process, bool enabled=false)
  : worker_([&process](const KokoroSynthesisRequest& request,
                       std::vector<std::uint8_t>& output) {
      const auto result = process.synthesize(request);
      if (!result) return false;
      output = result.wav_bytes;
      return true;
    }), enabled_(enabled) {}
 SpeechProviderKind kind() const override { return SpeechProviderKind::Local; }
 bool available() const override { return enabled_ && static_cast<bool>(worker_); }
 bool synthesize(const SpeechRequest& request, std::vector<std::uint8_t>& output) override {
  if (!available()) return false;
  KokoroSynthesisRequest input;
  input.text=request.text;
  input.language=request.locale=="en" || request.locale=="en-US" ? "a" :
                 request.locale=="en-GB" ? "b" : request.locale;
  input.voice=request.voice_id;
  input.relative_output_path=request.output_name;
  if (KokoroProviderContract::validate(input)!=KokoroRequestError::None) return false;
  try {
   std::vector<std::uint8_t> bytes;
   if (!worker_(input,bytes) || bytes.size()>256U*1024U*1024U) return false;
   const auto asset=AudioAssetImporter::import_bytes(request.output_name,bytes);
   if (!asset || asset.asset.metadata.sample_rate!=24000U ||
       asset.asset.metadata.channels!=1U || asset.asset.metadata.frame_count==0U ||
       asset.asset.metadata.codec!=AudioCodec::WavPcm) return false;
   output.swap(bytes);
   return true;
  } catch (...) { return false; }
 }
private:
 Worker worker_;
 bool enabled_;
};
} // namespace mtb::audio::kokoro

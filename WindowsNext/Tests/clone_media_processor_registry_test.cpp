#include "../Source/Core/clone_media_processor_registry.hpp"
#include <array>

using namespace mtb::clone;
int main() {
    CloneMediaProcessorRegistry registry;
    const std::array<std::byte, 3> input{{std::byte{'a'}, std::byte{'b'}, std::byte{'c'}}};
    const MediaProcessRequest request{MediaProcessorKind::Video, "cutscene.mp4"};
    if (registry.process(request, input).error != MediaProcessError::ProviderMissing) return 1;
    if (!registry.register_provider(MediaProcessorKind::Video,
        [](const MediaProcessRequest&, std::span<const std::byte> in,
           std::vector<std::byte>& out) {
            out.assign(in.begin(), in.end());
            out.push_back(std::byte{'!'});
            return true;
        })) return 2;
    const auto result = registry.process(request, input);
    if (!result || result.output.size() != 4U) return 3;
    if (registry.register_provider(MediaProcessorKind::Video,
        [](const MediaProcessRequest&, std::span<const std::byte>,
           std::vector<std::byte>&) { return true; })) return 4;
    if (!CloneMediaProcessorRegistry::requires_provider(ImportedFileKind::Audio) ||
        !CloneMediaProcessorRegistry::requires_provider(ImportedFileKind::ThreeDModel) ||
        CloneMediaProcessorRegistry::requires_provider(ImportedFileKind::Document)) return 5;
    return 0;
}

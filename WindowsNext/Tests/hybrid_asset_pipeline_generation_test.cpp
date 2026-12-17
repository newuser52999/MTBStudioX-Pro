#include "../Source/Core/hybrid_asset_pipeline.hpp"
#include <chrono>
#include <future>
#include <thread>
#include <vector>

int main()
{
    using namespace mtb;

    sim_make::HybridProjectSession project;
    sim_make::ProjectSetup setup;
    setup.project_name = "Asset import generation regression";
    setup.engine = sim_make::EngineId::Fighting;
    if (!project.create(setup)) return 1;

    hybrid::AssetImportPipeline<std::vector<std::uint8_t>> pipeline;
    const sim_make::AssetRecord asset{
        77U, setup.engine, sim_make::AssetKind::Character,
        "Hero", "Assets/hero.bin", "", sim_make::AssetState::Pending
    };

    std::promise<void> release_decode;
    std::shared_future<void> gate(release_decode.get_future());
    if (!pipeline.start(project, asset, [gate] {
            gate.wait();
            return hybrid::DecodedAsset<std::vector<std::uint8_t>>{
                {1U, 2U, 3U}, "sha256:old-project"
            };
        })) return 2;

    // Reuse the same session object and asset ID for a new project while the
    // original asynchronous decode is still running.
    if (!project.create(setup) || !project.add_asset(asset)) return 3;
    release_decode.set_value();

    hybrid::AssetImportCompletion<std::vector<std::uint8_t>> completion;
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::seconds(5);
    while (std::chrono::steady_clock::now() < deadline) {
        if (pipeline.poll(completion)) return 4;
        if (!pipeline.busy()) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    const auto* current = project.assets().find(asset.id);
    if (current == nullptr ||
        current->state != sim_make::AssetState::Pending ||
        !current->content_hash.empty()) return 5;

    return 0;
}

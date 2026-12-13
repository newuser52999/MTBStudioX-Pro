#include "../Source/Core/engine_services.hpp"

int main() {
    using namespace mtb;
    EngineServices services;
    int dxStarts=0, dxStops=0, mtbxStarts=0, mtbxStops=0, physxStarts=0;
    auto yes=[](){return true;};
    auto no=[](){return false;};

    // Graphics and physics providers are independent registries.
    if (services.probe_graphics(settings::Graphics::DirectX12)!=Activation::Unregistered) return 1;
    if (!services.graphics().add(Backend::DirectX12,yes,[&](){++dxStarts;return true;},[&](){++dxStops;})) return 2;
    if (!services.physics().add(Backend::MTBX1,yes,[&](){++mtbxStarts;return true;},[&](){++mtbxStops;})) return 3;
    if (!services.physics().add(Backend::PhysX,yes,[&](){++physxStarts;return true;},[]{})) return 4;
    if (!services.graphics().add(Backend::Vulkan,no,[](){return true;},[]{})) return 18;

    if (services.probe_graphics(settings::Graphics::DirectX12)!=Activation::Active) return 5;
    if (services.probe_physics(settings::Physics::MTBX1)!=Activation::Active) return 6;
    if (services.select_graphics(settings::Graphics::DirectX12)!=Activation::Active) return 7;
    if (services.select_physics(settings::Physics::MTBX1)!=Activation::Active) return 8;
    if (dxStarts!=1 || mtbxStarts!=1) return 9;

    // A selected provider cannot be silently replaced while active.
    if (services.select_physics(settings::Physics::PhysX)!=Activation::Busy) return 10;
    if (services.select_graphics(settings::Graphics::Vulkan)!=Activation::Busy) return 11;

    // A registered provider that reports itself unavailable is not activated.
    if (!services.shutdown()) return 19;
    if (services.probe_graphics(settings::Graphics::Vulkan)!=Activation::Unavailable) return 20;
    if (services.select_graphics(settings::Graphics::Vulkan)!=Activation::Unavailable) return 21;
    if (services.select_graphics(settings::Graphics::DirectX12)!=Activation::Active) return 22;
    if (dxStarts!=2) return 23;

    // Shutdown independently stops both selected services.
    if (!services.shutdown()) return 12;
    if (dxStops!=2 || mtbxStops!=1) return 13;

    // After shutdown a different physics provider can be selected explicitly.
    if (services.select_physics(settings::Physics::PhysX)!=Activation::Active) return 14;
    if (physxStarts!=1) return 15;
    if (!services.shutdown()) return 16;
    if (dxStops!=2 || mtbxStops!=1) return 17;
    return 0;
}

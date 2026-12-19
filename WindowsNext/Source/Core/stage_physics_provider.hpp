#pragma once
// Copyright (c) 2026 MTBSTUDIOX. All rights reserved.
// The physics provider choice on its own, so the engine registry (included by
// the asset catalog and ~150 other files) does not pull in the physics bridge,
// stage objects and <functional> just to name an enum.
namespace mtb::stage {
enum class PhysicsProvider {None,MTBX,PhysX,External};
}

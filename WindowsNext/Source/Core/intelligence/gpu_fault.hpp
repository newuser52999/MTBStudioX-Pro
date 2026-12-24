#pragma once
namespace mtb::ai::v2::gpu {
enum class Fault { None, Budget, Allocation, Dispatch, DeviceLost, Preview, Mismatch, Compile, Reuse, VertexStream, Setup };
}

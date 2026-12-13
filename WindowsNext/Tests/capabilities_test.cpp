#include "../Source/Core/capabilities.hpp"
int main(){
 using namespace mtb::settings;
 Capabilities caps{};
 if(!caps.cpu||caps.gpu||caps.npu)return 1;
 if(available(Graphics::DirectX12,caps)||available(Graphics::Vulkan,caps)||available(Graphics::OpenGL,caps))return 2;
 if(resolve(Compute::Automatic,caps)!=Compute::CPU)return 3;
 if(resolve(Compute::GPU,caps)!=Compute::Automatic||resolve(Compute::NPU,caps)!=Compute::Automatic)return 4;
 caps.gpu=true;caps.npu=true;caps.dx12=true;caps.vulkan=true;
 if(!available(Graphics::DirectX12,caps)||!available(Graphics::Vulkan,caps)||available(Graphics::OpenGL,caps))return 5;
 if(resolve(Compute::Automatic,caps)!=Compute::GPU||resolve(Compute::GPU,caps)!=Compute::GPU||resolve(Compute::NPU,caps)!=Compute::NPU)return 6;
 caps.cpu=false;caps.gpu=false;caps.npu=false;
 if(resolve(Compute::Automatic,caps)!=Compute::Automatic||resolve(Compute::CPU,caps)!=Compute::Automatic)return 7;
 return 0;
}

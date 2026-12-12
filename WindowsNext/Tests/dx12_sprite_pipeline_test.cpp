#include "../Source/Core/dx12_sprite_pipeline.hpp"
#include "../Source/Core/dx12_device.hpp"
int main(){mtb::Dx12Device d;if(!d.start_warp())return 77;mtb::sprites::Dx12SpritePipeline p;if(p.start(nullptr,DXGI_FORMAT_R8G8B8A8_UNORM))return 1;if(!p.start(d.device(),DXGI_FORMAT_R8G8B8A8_UNORM)||!p.root||!p.state)return 2;return 0;}

#include "../Source/Core/dx12_sprite_buffer.hpp"
#include "../Source/Core/dx12_device.hpp"
int main(){
 mtb::Dx12Device device;
 if(!device.start_warp())return 77;
 mtb::sprites::VertexBatch batch;
 batch.vertices.push_back({1,2,0,1});
 mtb::sprites::Dx12SpriteBuffer buffer;
 if(!mtb::sprites::upload_vertices(device.device(),batch,buffer))return 1;
 if(!buffer.resource||buffer.view.SizeInBytes!=sizeof(mtb::sprites::Vertex)||!buffer.view.BufferLocation)return 2;
 if(mtb::sprites::upload_vertices(nullptr,batch,buffer))return 3;
 return 0;
}

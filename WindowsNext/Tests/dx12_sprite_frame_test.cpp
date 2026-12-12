#include "../Source/Core/dx12_sprite_frame.hpp"
int main(){
 mtb::Dx12Viewport viewport;mtb::Dx12Device device;
 mtb::sprites::Dx12SpritePipeline pipeline;mtb::sprites::Dx12SpriteBuffer buffer;mtb::sprites::VertexBatch batch;mtb::sprites::Dx12SpriteTextures textures;
 return mtb::sprites::present_sprites(viewport,device,pipeline,buffer,batch,textures,{})?1:0;
}

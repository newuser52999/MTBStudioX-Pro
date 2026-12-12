#include "../Source/Core/dx12_sprite_draw.hpp"
int main(){
 using namespace mtb::sprites;
 Dx12SpritePipeline pipeline;Dx12SpriteBuffer buffer;VertexBatch batch;Dx12SpriteTextures textures;
 if(record_sprites(nullptr,pipeline,buffer,batch,textures,{}))return 1;
 return 0;
}

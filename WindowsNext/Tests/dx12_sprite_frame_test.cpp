#include "../Source/Core/dx12_character_preview.hpp"
int main(){
 mtb::Dx12Viewport viewport;mtb::Dx12Device device;
 mtb::sprites::Dx12SpritePipeline pipeline;mtb::sprites::Dx12SpriteBuffer buffer;mtb::sprites::VertexBatch batch;mtb::sprites::Dx12SpriteTextures textures;
 if(mtb::sprites::present_sprites(viewport,device,pipeline,buffer,batch,textures,{}))return 1;
 mtb::scene2d::Scene scene;
 if(mtb::sprites::present_characters(viewport,device,pipeline,buffer,scene,{},{},textures,{},100,100))return 2;
 mtb::sprites::CharacterPreview preview;
 if(preview.start(device)||preview.frame(viewport,device,scene,{},{},100,100))return 3;
 return 0;
}

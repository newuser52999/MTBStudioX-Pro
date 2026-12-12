#include "../Source/Core/sprite_render_commands.hpp"
int main(){
 using namespace mtb::sprites;
 std::vector<DrawSprite> sprites{{2,{0,0,10,10},{32,16,32,16,100,0}},{1,{0,0,10,10},{0,0,16,16,100,0}}};
 std::vector<TextureBinding> textures{{2,99,64,32},{1,100,8,8}};
 auto r=render_commands(sprites,textures);
 if(r.size()!=1||r[0].texture_id!=99||r[0].u0!=0.5||r[0].v0!=0.5||r[0].u1!=1||r[0].v1!=1)return 1;
 if(!render_commands(sprites,{}).empty())return 2;
 return 0;
}

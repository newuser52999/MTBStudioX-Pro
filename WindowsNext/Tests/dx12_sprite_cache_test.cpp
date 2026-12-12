#include "../Source/Core/dx12_sprite_cache.hpp"
int main(){
 mtb::sprites::Dx12SpriteCache cache;mtb::RgbaImage image;
 if(cache.start(nullptr,4)||cache.add(nullptr,nullptr,1,image)||cache.contains(1)||!cache.slots().empty())return 1;
 if(cache.allocated_texture_bytes()!=0||cache.budget_bytes()!=256ull*1024*1024)return 2;
 cache.release_staging_after_fence();cache.reset_after_fence();if(cache.allocated_texture_bytes()!=0||!cache.slots().empty())return 3;return 0;
}

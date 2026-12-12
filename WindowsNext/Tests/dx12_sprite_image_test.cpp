#include "../Source/Core/dx12_sprite_image.hpp"
int main(){
 mtb::RgbaImage image;mtb::sprites::TextureUpload output;
 if(mtb::sprites::upload_image(nullptr,nullptr,image,output))return 1;
 if(mtb::sprites::upload_image_file(nullptr,L"",nullptr,nullptr,output))return 2;
 if(mtb::sprites::upload_image_file_bounded(nullptr,L"",nullptr,nullptr,1024ull*1024*1024,0,output))return 4;
 return output.texture||output.staging?3:0;
}

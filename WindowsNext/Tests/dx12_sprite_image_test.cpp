#include "../Source/Core/dx12_sprite_image.hpp"
int main(){
 mtb::RgbaImage image;mtb::sprites::TextureUpload output;
 if(mtb::sprites::upload_image(nullptr,nullptr,image,output))return 1;
 if(mtb::sprites::upload_image_file(nullptr,L"",nullptr,nullptr,output))return 2;
 return output.texture||output.staging?3:0;
}

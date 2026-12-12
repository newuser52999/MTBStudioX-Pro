#include "../Source/Core/dx12_image_preview.hpp"
int main(){
 mtb::sprites::ImagePreview preview;mtb::Dx12Viewport viewport;mtb::Dx12Device device;mtb::RgbaImage image;
 if(preview.frame(viewport,device,image,0,240,false))return 1;
 if(preview.frame(viewport,device,image,580,0,false))return 2;
 return 0;
}

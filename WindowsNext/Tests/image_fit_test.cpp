#include "../Source/Core/image_fit.hpp"
#include <cmath>
int main(){using namespace mtb::images;FitResult r;
 if(!fit_image(1920,1080,800,600,FitMode::contain,r))return 1;
 if(std::abs(r.destination.x-0)>0.001||std::abs(r.destination.y-75)>0.001||std::abs(r.destination.width-800)>0.001||std::abs(r.destination.height-450)>0.001)return 2;
 if(!fit_image(1920,1080,800,600,FitMode::cover,r))return 3;
 if(std::abs(r.source.u-0.125)>0.001||std::abs(r.source.width-0.75)>0.001||r.destination.width!=800||r.destination.height!=600)return 4;
 if(!fit_image(400,400,800,600,FitMode::stretch,r)||r.destination.width!=800||r.source.width!=1)return 5;
 if(fit_image(0,1,1,1,FitMode::contain,r)||fit_image(1,1,1,1,static_cast<FitMode>(99),r))return 6;
 return 0;}

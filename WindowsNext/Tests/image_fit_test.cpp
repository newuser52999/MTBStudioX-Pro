#include "../Source/Core/image_fit.hpp"
#include <cmath>
#include <limits>
int main(){using namespace mtb::images;FitResult r;
 if(!fit_image(1920,1080,800,600,FitMode::contain,r))return 1;
 if(std::abs(r.destination.x-0)>0.001||std::abs(r.destination.y-75)>0.001||std::abs(r.destination.width-800)>0.001||std::abs(r.destination.height-450)>0.001)return 2;
 if(!fit_image(1920,1080,800,600,FitMode::cover,r))return 3;
 if(std::abs(r.source.u-0.125)>0.001||std::abs(r.source.width-0.75)>0.001||r.destination.width!=800||r.destination.height!=600)return 4;
 if(!fit_image(400,400,800,600,FitMode::stretch,r)||r.destination.width!=800||r.source.width!=1)return 5;
 if(fit_image(0,1,1,1,FitMode::contain,r)||fit_image(1,1,1,1,static_cast<FitMode>(99),r))return 6;
 // Contain must never exceed the viewport because of rounding.
 if(!fit_image(7,3,29,20,FitMode::contain,r)||r.destination.x<0||r.destination.width!=29)return 7;
 // Scale factors can overflow or underflow while the fitted rectangle is valid.
 if(!fit_image(1e-300,1e-300,1e300,1e300,FitMode::contain,r)||r.destination.width!=1e300||r.destination.height!=1e300)return 8;
 if(!fit_image(1e300,1e300,1e-300,1e-300,FitMode::contain,r)||r.destination.width!=1e-300||r.destination.height!=1e-300)return 9;
 // Aspect ratios may individually overflow or underflow but their ratio is valid.
 if(!fit_image(1e308,1e-308,1e308,1e-308,FitMode::cover,r)||r.source.width!=1||r.source.height!=1)return 10;
 if(!fit_image(1e-308,1e308,1e-308,1e308,FitMode::cover,r)||r.source.width!=1||r.source.height!=1)return 11;
 // A reciprocal can remain representable even when the forward ratio overflows.
 if(!fit_image(1,1,1e308,0.1,FitMode::cover,r)||r.source.width!=1||r.source.height<=0||std::abs(r.source.height/1e-309-1)>1e-12)return 12;
 // The aspect comparison can underflow even when the contained height is representable.
 if(!fit_image(1e300,1e-100,1e300,1e300,FitMode::contain,r)||r.destination.width!=1e300||std::abs(r.destination.height/1e-100-1)>1e-12)return 13;
 // An unrepresentable rectangle must fail without changing the previous result.
 const FitResult previous=r;
 if(fit_image((std::numeric_limits<double>::max)(),std::numeric_limits<double>::denorm_min(),1,1,FitMode::contain,r)||r.destination.width!=previous.destination.width||r.source.height!=previous.source.height)return 14;
 return 0;}

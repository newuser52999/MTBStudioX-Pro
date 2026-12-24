// This target is built in both the full and smoke Release suites.
#ifdef NDEBUG
#error "settings_test requires assertions, including in Release builds"
#endif
#include "../Source/Core/persistence.hpp"
#include <sstream>
int main(){using namespace mtb::settings;Preferences p{Graphics::Vulkan,Physics::MTBX3,Compute::GPU,true},q;std::stringstream s;if(!save(s,p)||!load(s,q)||q.graphics!=p.graphics||q.physics!=p.physics||q.compute!=p.compute||!q.online)return 1;std::istringstream bad("MTB1 9 0 0 0");if(load(bad,q)||q.graphics!=p.graphics)return 2;return 0;}

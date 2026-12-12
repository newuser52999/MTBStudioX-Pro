#include "../Source/Core/fighting_roster_config.hpp"
#include <sstream>
int main(){using namespace mtb::fighting;RosterConfig a{},b{};a[1][5]={L"C:\\Assets\\Fighter 6.png",4,8,80,8};std::wstringstream s;if(!save_roster(s,a)||!load_roster(s,b)||b[1][5].path!=a[1][5].path||b[1][5].facings!=8)return 1;std::wistringstream bad(L"MTB_ROSTER_1");if(load_roster(bad,b)||b[1][5].path!=a[1][5].path)return 2;a[0][0].rows=0;if(valid_roster(a))return 3;return 0;}

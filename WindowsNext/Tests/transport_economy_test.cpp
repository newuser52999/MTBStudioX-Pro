#include "../Source/Core/transport_economy.hpp"
#include <cmath>\n#include <limits>
int main(){
 using namespace mtb::transport;
 CityEconomy economy;
 if(!economy.set_balance(1000)||!economy.set_tax_rate(.2)||!economy.set_rates(10,2,1))return 1;
 if(!economy.advance_day(100,50,40))return 2;
 const auto& ledger=economy.last_ledger();
 if(std::abs(ledger.tax_revenue-100)>1e-8||std::abs(ledger.commercial_revenue-80)>1e-8||
    std::abs(ledger.service_cost-100)>1e-8||std::abs(ledger.net-80)>1e-8||
    std::abs(economy.balance()-1080)>1e-8)return 3;
 if(economy.advance_day(10,11,2)||economy.set_tax_rate(1.1)||economy.set_rates(-1,1,1))return 4;
 if(!economy.apply_transaction(-80)||economy.balance()!=1000||economy.apply_transaction(-2000))return 5;
 if(!economy.set_balance(1)||!economy.set_rates(0,0,2)||economy.advance_day(100,0,0))return 6;
 if(economy.balance()!=1||!economy.set_rates(0,0,0)||!economy.advance_day(100,0,0)||economy.balance()!=1)return 7;
 CityEconomy overflow;
 if(!overflow.set_balance(std::numeric_limits<double>::max())||
    !overflow.set_tax_rate(1)||
    !overflow.set_rates(std::numeric_limits<double>::max(),0,0)||
    overflow.advance_day(1,1,0)||
    overflow.balance()!=std::numeric_limits<double>::max())return 8;
 return 0;
}

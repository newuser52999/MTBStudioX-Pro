#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mtb::transport {
struct DailyLedger {
 double tax_revenue=0,commercial_revenue=0,service_cost=0,net=0,balance=0;
 std::uint64_t population=0,taxpayers=0,employed=0;
};
class CityEconomy {
 double balance_=1000000;
 double tax_rate_=0.10;
 double tax_per_taxpayer_=1.0;
 double commercial_income_per_worker_=0.5;
 double service_cost_per_resident_=0.25;
 DailyLedger last_{};
 static bool valid_nonnegative(double value){return std::isfinite(value)&&value>=0;}
public:
 double balance()const{return balance_;}
 double tax_rate()const{return tax_rate_;}
 const DailyLedger& last_ledger()const{return last_;}
 bool set_balance(double value){if(!valid_nonnegative(value))return false;balance_=value;last_.balance=value;return true;}
 bool set_tax_rate(double value){if(!std::isfinite(value)||value<0||value>1)return false;tax_rate_=value;return true;}
 bool set_rates(double tax_per_taxpayer,double commercial_per_worker,double service_per_resident){
  if(!valid_nonnegative(tax_per_taxpayer)||!valid_nonnegative(commercial_per_worker)||!valid_nonnegative(service_per_resident))return false;
  tax_per_taxpayer_=tax_per_taxpayer;commercial_income_per_worker_=commercial_per_worker;service_cost_per_resident_=service_per_resident;return true;
 }
 bool advance_day(std::uint64_t population,std::uint64_t taxpayers,std::uint64_t employed){
  if(taxpayers>population||employed>population)return false;
  const double tax=static_cast<double>(taxpayers)*tax_per_taxpayer_*tax_rate_;
  const double commercial=static_cast<double>(employed)*commercial_income_per_worker_;
  const double services=static_cast<double>(population)*service_cost_per_resident_;
  const double net=tax+commercial-services;
  const double projected_balance=balance_+net;
  if(!std::isfinite(tax)||!std::isfinite(commercial)||!std::isfinite(services)||!std::isfinite(net)||!std::isfinite(projected_balance)||projected_balance<0)return false;
  DailyLedger next{tax,commercial,services,net,projected_balance,population,taxpayers,employed};
  balance_=next.balance;last_=next;return true;
 }
 bool apply_transaction(double amount){
  if(!std::isfinite(amount)||amount==0||!std::isfinite(balance_+amount)||balance_+amount<0)return false;
  balance_+=amount;last_.balance=balance_;return true;
 }
};
} // namespace mtb::transport

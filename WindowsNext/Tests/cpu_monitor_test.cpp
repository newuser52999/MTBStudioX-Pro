#include "../Source/Core/cpu_monitor.hpp"
int main(){
 mtb::CpuMonitor monitor;
 const double first=monitor.sample();
 if(first!=-1.0)return 1;
 const double second=monitor.sample();
 if(second<0.0||second>100.0)return 2;
 monitor.reset();
 if(monitor.sample()!=-1.0)return 3;
 const double after_reset=monitor.sample();
 if(after_reset<0.0||after_reset>100.0)return 4;
 return 0;
}

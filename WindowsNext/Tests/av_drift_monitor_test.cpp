#include "../Source/AppShell/av_drift_monitor.hpp"
#include <cassert>

static bool has(const std::wstring& text,const wchar_t* part){return text.find(part)!=std::wstring::npos;}

int main(){
 mtb::app::AvDriftMonitor monitor;
 assert(!monitor.active()&&monitor.text().empty());

 // No video: nothing is measured.
 monitor.observe(false,30,1,0);
 assert(!monitor.active());

 // 30 fps frames: drift inside one frame is normal and stays within limits.
 monitor.observe(true,10,1,0);
 monitor.observe(true,10,1,0); // same frame again does not count twice
 monitor.observe(true,33,2,0);
 monitor.observe(true,0,3,0);
 assert(monitor.samples()==3&&monitor.current_ms()==0);
 assert(monitor.min_ms()==0&&monitor.max_ms()==33&&monitor.outside_samples()==0);
 assert(has(monitor.text(),L"A/V drift: 0 ms")&&has(monitor.text(),L"range 0 to 33 ms over 3 frames"));
 assert(!has(monitor.text(),L"outside"));

 // Picture falling behind the sound past 45 ms, and ahead past 125 ms.
 monitor.observe(true,46,4,0);
 monitor.observe(true,-126,5,0);
 monitor.observe(true,-125,6,0); // exactly at the limit is still in sync
 monitor.observe(true,45,7,0);
 assert(monitor.outside_samples()==2&&monitor.min_ms()==-126&&monitor.max_ms()==46);
 assert(has(monitor.text(),L"2 outside sync limits"));

 // A seek starts a new measurement, even when the frame revision is reused.
 monitor.observe(true,5,7,1);
 assert(monitor.samples()==1&&monitor.outside_samples()==0&&monitor.min_ms()==5&&monitor.max_ms()==5);
 assert(has(monitor.text(),L"over 1 frame)"));

 // Video stopping clears the line; the next clip measures from scratch.
 monitor.observe(false,0,8,1);
 assert(!monitor.active()&&monitor.text().empty());
 monitor.observe(true,-3,9,1);
 assert(monitor.samples()==1&&monitor.current_ms()==-3);

 monitor.reset();
 assert(!monitor.active());
 return 0;
}

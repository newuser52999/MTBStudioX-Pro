#include "../Source/Core/input_providers.hpp"
using namespace mtb::input;
int main(){
 PlayerInputProviders p;ProviderStates s;s.hardware.connected=true;s.hardware.buttons=2;s.xinput.connected=true;s.xinput.buttons=1;
 if(p.read(0,s).buttons!=1)return 1;
 if(!p.select(0,InputProvider::HardwareBridge)||p.read(0,s).buttons!=2||p.read(1,s).buttons!=1)return 2;
 if(!p.select(0,InputProvider::SDL)||p.read(0,s).connected)return 3;
 s.xinput.connected=false;if(p.read(1,s).buttons!=2)return 4;
 if(p.select(4,InputProvider::Automatic)||p.read(4,s).connected)return 5;
 return 0;
}

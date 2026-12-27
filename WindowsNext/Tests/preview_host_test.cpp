#include "../Source/AppShell/preview_host.hpp"
#include "../Source/Core/gamepad_mapping.hpp"
#include <cassert>
#include <objbase.h>

int main(){
    assert(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)));
    auto owner=CreateWindowW(L"STATIC",L"Test",WS_POPUP,0,0,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    assert(owner);
    mtb::showcase::Host host;
    const auto settings=std::filesystem::temp_directory_path()/(L"mtb-preview-"+std::to_wstring(GetCurrentProcessId()))/L"settings.txt";
    assert(!host.open(nullptr,mtb::showcase::Scene::Race,settings));
    for(auto entry:mtb::showcase::scenes){
        assert(host.open(owner,entry.scene,settings));
        assert(host.update({}));
        host.close();
        assert(!host.update({}));
    }
    assert(host.open(owner,mtb::showcase::Scene::Race,settings));
    DestroyWindow(owner);
    assert(!host.update({}));
    CoUninitialize();
}

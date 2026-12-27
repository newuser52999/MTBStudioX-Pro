#pragma once
#include <array>
#include <filesystem>
#include <memory>
#include <windows.h>

namespace mtb::input { struct GamepadState; }

namespace mtb::showcase {
enum class Scene { Dojo, Race, Patrol, Ruins, Transit, Navigation, Jump };
struct Entry { Scene scene; const wchar_t* title; };
inline constexpr std::array<Entry,7> scenes{{
    {Scene::Dojo,L"Mountain dojo - AI sparring"},
    {Scene::Race,L"Alpine sprint - AI racing"},
    {Scene::Patrol,L"Survival - 3D NPC patrol"},
    {Scene::Ruins,L"Ruins - platformer"},
    {Scene::Transit,L"SIM MAKE - city transit"},
    {Scene::Navigation,L"NPC navigation - tactical map"},
    {Scene::Jump,L"Jump training - live agent"}
}};

class Host {
    struct Session;
    std::unique_ptr<Session> session_;
public:
    Host();
    ~Host();
    bool open(HWND owner,Scene scene,const std::filesystem::path& settings) noexcept;
    bool update(const input::GamepadState& pad) noexcept;
    void close() noexcept;
};
std::filesystem::path settings_path();
} // namespace mtb::showcase

#include "../../Source/Core/intelligence/windows_appcontainer_workspace.hpp"

#if defined(_WIN32)
#include <iostream>
#include <string>

using namespace mtb::ai::v2::experiment::windows;

int main() {
    const std::wstring profile = L"MTBStudioXPro.AI.Experiment.Test";
    HRESULT hr = S_OK;
    {
        AppContainerIdentity identity;
        hr = AppContainerIdentity::create_profile(
            profile, L"MTBStudioX Pro AI Experiment Test", identity);
        if (FAILED(hr) || !identity || identity.sid() == nullptr) return 1;

        WorkspaceSecurity security;
        hr = identity.make_workspace_security(security);
        if (FAILED(hr)) return 2;
        if (security.attributes.nLength != sizeof(SECURITY_ATTRIBUTES)) return 3;
        if (security.attributes.lpSecurityDescriptor == nullptr) return 4;
        if (security.acl.get() == nullptr || security.descriptor.get() == nullptr) return 5;

        auto* descriptor = static_cast<PSECURITY_DESCRIPTOR>(
            security.attributes.lpSecurityDescriptor);
        BOOL dacl_present = FALSE;
        BOOL dacl_defaulted = FALSE;
        PACL dacl = nullptr;
        if (!GetSecurityDescriptorDacl(descriptor, &dacl_present, &dacl, &dacl_defaulted))
            return 6;
        if (!dacl_present || dacl == nullptr || dacl->AceCount < 2) return 7;
    }
    // Remove the test profile so repeated test runs do not accumulate profiles.
    const HRESULT deleted = DeleteAppContainerProfile(profile.c_str());
    if (FAILED(deleted) && deleted != HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) return 8;

    std::cout << "AppContainer identity/workspace ACL tests passed.\n";
    return 0;
}
#else
int main() { return 0; }
#endif

#pragma once
// Windows AppContainer identity and per-workspace ACL helpers.
// Does not launch processes or claim a complete sandbox. The caller must use
// PROC_THREAD_ATTRIBUTE_SECURITY_CAPABILITIES when creating the child process.
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <Aclapi.h>
#include <Userenv.h>
#if defined(_MSC_VER)
#pragma comment(lib, "userenv.lib")
#pragma comment(lib, "advapi32.lib")
#endif
#include <sddl.h>

#include <string>
#include <utility>
#include <vector>

namespace mtb::ai::v2::experiment::windows {

class LocalMemory final {
public:
    LocalMemory() noexcept = default;
    explicit LocalMemory(HLOCAL value) noexcept : value_(value) {}
    ~LocalMemory() { reset(); }
    LocalMemory(const LocalMemory&) = delete;
    LocalMemory& operator=(const LocalMemory&) = delete;
    LocalMemory(LocalMemory&& other) noexcept : value_(other.release()) {}
    LocalMemory& operator=(LocalMemory&& other) noexcept {
        if (this != &other) reset(other.release());
        return *this;
    }
    HLOCAL get() const noexcept { return value_; }
    HLOCAL release() noexcept { HLOCAL v=value_; value_=nullptr; return v; }
    void reset(HLOCAL v=nullptr) noexcept { if(value_) LocalFree(value_); value_=v; }
private:
    HLOCAL value_=nullptr;
};

struct WorkspaceSecurity {
    LocalMemory descriptor;
    LocalMemory acl;
    SECURITY_ATTRIBUTES attributes{};
};

class AppContainerIdentity final {
public:
    AppContainerIdentity() = default;
    AppContainerIdentity(const AppContainerIdentity&) = delete;
    AppContainerIdentity& operator=(const AppContainerIdentity&) = delete;
    AppContainerIdentity(AppContainerIdentity&& other) noexcept : sid_(other.sid_) { other.sid_=nullptr; }
    AppContainerIdentity& operator=(AppContainerIdentity&& other) noexcept {
        if(this!=&other){reset();sid_=other.sid_;other.sid_=nullptr;}return *this;
    }
    ~AppContainerIdentity(){reset();}

    static HRESULT create_profile(const std::wstring& profile_name,
                                  const std::wstring& display_name,
                                  AppContainerIdentity& out) {
        if(profile_name.empty()||profile_name.size()>128||display_name.empty()||display_name.size()>256)
            return E_INVALIDARG;
        PSID sid=nullptr;
        HRESULT hr=CreateAppContainerProfile(profile_name.c_str(),display_name.c_str(),
            L"MTBStudioX Pro isolated AI experiment profile",nullptr,0,&sid);
        if(hr==HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS))
            hr=DeriveAppContainerSidFromAppContainerName(profile_name.c_str(),&sid);
        if(FAILED(hr))return hr;
        out.reset();
        out.sid_=sid;
        return S_OK;
    }

    PSID sid() const noexcept { return sid_; }
    explicit operator bool() const noexcept { return sid_!=nullptr; }

    // Construct a DACL for one newly-created job directory. Only the current
    // interactive user and this AppContainer receive access; no broad Users/Everyone ACE.
    HRESULT make_workspace_security(WorkspaceSecurity& workspace,
                                    DWORD appcontainer_access=FILE_GENERIC_READ|FILE_GENERIC_WRITE|FILE_GENERIC_EXECUTE|DELETE) const {
        if(!sid_)return E_HANDLE;
        HANDLE raw_token=nullptr;
        if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&raw_token))
            return HRESULT_FROM_WIN32(GetLastError());
        struct TokenGuard { HANDLE h; ~TokenGuard(){if(h)CloseHandle(h);} } token{raw_token};

        DWORD bytes=0;
        GetTokenInformation(token.h,TokenUser,nullptr,0,&bytes);
        if(GetLastError()!=ERROR_INSUFFICIENT_BUFFER||bytes==0)return HRESULT_FROM_WIN32(GetLastError());
        std::vector<BYTE> storage(bytes);
        if(!GetTokenInformation(token.h,TokenUser,storage.data(),bytes,&bytes))
            return HRESULT_FROM_WIN32(GetLastError());
        auto* user=reinterpret_cast<TOKEN_USER*>(storage.data());

        EXPLICIT_ACCESSW entries[2]{};
        entries[0].grfAccessPermissions=GENERIC_ALL;
        entries[0].grfAccessMode=SET_ACCESS;
        entries[0].grfInheritance=SUB_CONTAINERS_AND_OBJECTS_INHERIT;
        entries[0].Trustee.TrusteeForm=TRUSTEE_IS_SID;
        entries[0].Trustee.TrusteeType=TRUSTEE_IS_USER;
        entries[0].Trustee.ptstrName=static_cast<LPWSTR>(user->User.Sid);

        entries[1].grfAccessPermissions=appcontainer_access;
        entries[1].grfAccessMode=SET_ACCESS;
        entries[1].grfInheritance=SUB_CONTAINERS_AND_OBJECTS_INHERIT;
        entries[1].Trustee.TrusteeForm=TRUSTEE_IS_SID;
        entries[1].Trustee.TrusteeType=TRUSTEE_IS_GROUP;
        entries[1].Trustee.ptstrName=static_cast<LPWSTR>(sid_);

        PACL raw_acl=nullptr;
        const DWORD acl_status=SetEntriesInAclW(2,entries,nullptr,&raw_acl);
        if(acl_status!=ERROR_SUCCESS)return HRESULT_FROM_WIN32(acl_status);
        LocalMemory acl(reinterpret_cast<HLOCAL>(raw_acl));

        PSECURITY_DESCRIPTOR raw_sd=nullptr;
        if(!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:P",SDDL_REVISION_1,&raw_sd,nullptr))
            return HRESULT_FROM_WIN32(GetLastError());
        LocalMemory sd_memory(reinterpret_cast<HLOCAL>(raw_sd));
        if(!SetSecurityDescriptorDacl(raw_sd,TRUE,raw_acl,FALSE))
            return HRESULT_FROM_WIN32(GetLastError());

        // SECURITY_DESCRIPTOR contains a pointer to the ACL. Keep both allocations
        // alive in the returned object for the full directory-creation operation.
        workspace.acl=std::move(acl);
        workspace.descriptor=std::move(sd_memory);
        workspace.attributes.nLength=sizeof(SECURITY_ATTRIBUTES);
        workspace.attributes.lpSecurityDescriptor=workspace.descriptor.get();
        workspace.attributes.bInheritHandle=FALSE;
        return S_OK;
    }

private:
    void reset() noexcept { if(sid_)LocalFree(sid_);sid_=nullptr; }
    PSID sid_=nullptr;
};

} // namespace mtb::ai::v2::experiment::windows
#endif // _WIN32

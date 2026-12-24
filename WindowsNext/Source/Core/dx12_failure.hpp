#pragma once
#include "intelligence/gpu_fault.hpp"
#include <windows.h>

namespace mtb {
// Retain the caller's stage for ordinary errors. A memory failure during
// compilation, mapping or readback is not evidence against a shader.
inline bool dx12_failed(HRESULT status,ai::v2::gpu::Fault* fault){
    if(SUCCEEDED(status))return false;
    if(fault&&(status==E_OUTOFMEMORY||status==HRESULT_FROM_WIN32(ERROR_NOT_ENOUGH_MEMORY)||
               status==HRESULT_FROM_WIN32(ERROR_COMMITMENT_LIMIT)))
        *fault=ai::v2::gpu::Fault::Allocation;
    return true;
}
}

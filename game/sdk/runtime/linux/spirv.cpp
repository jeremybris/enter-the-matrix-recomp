// LOCAL (ETM): gpu/spirv.cpp for Linux: HLSL to SPIR-V with DXC, libdxcompiler.so beside the executable
#include <dxc/WinAdapter.h>
#include <dxc/dxcapi.h>

#include <dlfcn.h>

#include <cstring>
#include <iterator>
#include <string>

#include "app/app.h"
#include "core/log.h"
#include "gpu/spirv.h"

using Microsoft::WRL::ComPtr;

namespace gpu {

namespace {

DxcCreateInstanceProc Dxc() {
    static DxcCreateInstanceProc create = [] {
        void* m = dlopen((app::ExeDir() / "libdxcompiler.so").c_str(), RTLD_NOW | RTLD_LOCAL);
        if (!m) m = dlopen("libdxcompiler.so", RTLD_NOW | RTLD_LOCAL);
        if (!m) LOGE("vulkan: %s", dlerror());
        return m ? reinterpret_cast<DxcCreateInstanceProc>(dlsym(m, "DxcCreateInstance")) : nullptr;
    }();
    return create;
}

std::wstring Wide(const std::string& s) { return std::wstring(s.begin(), s.end()); }

}  // namespace

ComPtr<ID3DBlob> CompileSpirv(const std::string& src, const std::string& entry, const std::string& profile,
                              std::string& errors) {
    // a compiler is not to be shared between threads: one per build thread
    thread_local ComPtr<IDxcCompiler3> compiler;
    if (!compiler && (!Dxc() || FAILED(Dxc()(CLSID_DxcCompiler, IID_PPV_ARGS(&compiler))))) {
        errors = "libdxcompiler.so not found";
        return nullptr;
    }
    std::wstring target = Wide(profile);
    std::wstring main = Wide(entry);
    std::wstring textures = std::to_wstring(kSpirvTextureBinding);
    std::wstring samplers = std::to_wstring(kSpirvSamplerBinding);
    // the same options as gpu/spirv.cpp, which says why
    const wchar_t* args[] = {L"-spirv", L"-T", target.c_str(), L"-E", main.c_str(), L"-HV", L"2018",
                             L"-fspv-target-env=vulkan1.1", L"-fspv-entrypoint-name=main", L"-fvk-use-dx-position-w",
                             L"-fvk-b-shift", L"0", L"0", L"-fvk-t-shift", textures.c_str(), L"0",
                             L"-fvk-s-shift", samplers.c_str(), L"0"};
    DxcBuffer buf{src.data(), src.size(), DXC_CP_UTF8};
    ComPtr<IDxcResult> result;
    HRESULT status = E_FAIL;
    HRESULT hr = compiler->Compile(&buf, args, UINT32(std::size(args)), nullptr, IID_PPV_ARGS(&result));
    if (SUCCEEDED(hr) && result) result->GetStatus(&status);
    if (FAILED(status)) {
        ComPtr<IDxcBlobUtf8> err;
        if (result) result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&err), nullptr);
        errors = err && err->GetStringLength() ? err->GetStringPointer() : "no compiler output";
        return nullptr;
    }
    ComPtr<IDxcBlob> spirv;
    result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&spirv), nullptr);
    if (!spirv || !spirv->GetBufferSize()) {
        errors = "no SPIR-V out";
        return nullptr;
    }
    ComPtr<ID3DBlob> code;
    code.Attach(new ID3DBlob(spirv->GetBufferSize()));
    std::memcpy(code->GetBufferPointer(), spirv->GetBufferPointer(), spirv->GetBufferSize());
    return code;
}

}  // namespace gpu

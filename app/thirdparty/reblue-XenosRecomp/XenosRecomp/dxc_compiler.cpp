#include "dxc_compiler.h"

#include <cstdlib>
#include <filesystem>
#include <string>
#include <thread>

#include <xxhash.h>

// ac1-nx (2026-12-22): RENUT_DXC_CACHE=<folder> keeps every compiled blob there, named by the XXH3-128 of the source and
// the arguments DXC gets (no include handler, so the source is all it reads). Assassin's Creed has 17,328 shaders and a
// full run takes half an hour: with the cache a run after a few new or changed shaders compiles those alone. Unset: every
// shader is compiled, as before. Failures are not kept. Delete the folder after changing the DXC binaries. It holds
// blobs made from game data: the build tree only.
namespace
{
std::filesystem::path dxcCachePath(const std::string& source, const wchar_t* const* args, uint32_t argCount)
{
    static const std::string dir = [] {
        const char* v = std::getenv("RENUT_DXC_CACHE");
        return std::string(v ? v : "");
    }();
    if (dir.empty())
        return {};
    std::wstring joined;
    for (uint32_t i = 0; i < argCount; ++i)
        joined.append(args[i]).push_back(L'\n');
    XXH3_state_t* state = XXH3_createState();
    XXH3_128bits_reset(state);
    XXH3_128bits_update(state, joined.data(), joined.size() * sizeof(wchar_t));
    XXH3_128bits_update(state, source.data(), source.size());
    const XXH128_hash_t h = XXH3_128bits_digest(state);
    XXH3_freeState(state);
    char name[48];
    std::snprintf(name, sizeof name, "%02x/%016llx%016llx", unsigned(h.high64 >> 56), (unsigned long long)h.high64,
                  (unsigned long long)h.low64);
    return std::filesystem::path(dir) / name;
}

IDxcBlob* dxcCacheRead(const std::filesystem::path& path)
{
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f)
        return nullptr;
    std::string data;
    char part[65536];
    for (size_t n; (n = fread(part, 1, sizeof part, f)) > 0;)
        data.append(part, n);
    fclose(f);
    if (data.empty())
        return nullptr;
    IDxcUtils* utils = nullptr;
    if (FAILED(DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&utils))))
        return nullptr;
    IDxcBlobEncoding* blob = nullptr;
    const HRESULT hr = utils->CreateBlob(data.data(), UINT32(data.size()), DXC_CP_ACP, &blob);
    utils->Release();
    return SUCCEEDED(hr) ? blob : nullptr;
}

void dxcCacheWrite(const std::filesystem::path& path, IDxcBlob* blob)
{
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    auto part = path;
    part += "." + std::to_string(std::hash<std::thread::id>{}(std::this_thread::get_id())) + ".part";
    FILE* f = _wfopen(part.c_str(), L"wb");
    if (!f)
        return;
    const bool ok = fwrite(blob->GetBufferPointer(), 1, blob->GetBufferSize(), f) == blob->GetBufferSize();
    if (fclose(f) == 0 && ok)
        std::filesystem::rename(part, path, ec);
    else
        ec = std::make_error_code(std::errc::io_error);
    if (ec)
        std::filesystem::remove(part, ec);
}
}  // namespace

DxcCompiler::DxcCompiler()
{
    HRESULT hr = DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&dxcCompiler));
    assert(SUCCEEDED(hr));
}

DxcCompiler::~DxcCompiler()
{
    dxcCompiler->Release();
}

IDxcBlob* DxcCompiler::compile(const std::string& shaderSource, bool compilePixelShader, bool compileLibrary, bool compileSpirv,
                               bool deko3d)
{
    DxcBuffer source{};
    source.Ptr = shaderSource.c_str();
    source.Size = shaderSource.size();

    const wchar_t* args[32]{};
    uint32_t argCount = 0;

    const wchar_t* target = nullptr;
    if (compileLibrary)
    {
        assert(!compileSpirv);
        target = L"-T lib_6_3";
    }
    else
    {
        if (compilePixelShader)
            target = L"-T ps_6_0";
        else
            target = L"-T vs_6_0";
    }

    args[argCount++] = target;
    args[argCount++] = L"-HV 2021";
    args[argCount++] = L"-all-resources-bound";

    if (compileSpirv)
    {
        args[argCount++] = L"-spirv";
        args[argCount++] = L"-fvk-use-dx-layout";

        // banjo-nx: deko3d 0.5.0 with its upper-left origin maps D3D's clip space (y up) to the top row as it is.
        if (!compilePixelShader && !deko3d)
            args[argCount++] = L"-fvk-invert-y";
        if (deko3d)
            args[argCount++] = L"-DBANJO_DEKO3D";
    }
    else
    {
        args[argCount++] = L"-Wno-ignored-attributes";
        args[argCount++] = L"-Qstrip_reflect";
    }

    args[argCount++] = L"-Qstrip_debug";

    // Keep the HLSL preprocessor in step with how this tool was built so
    // shader_common.h selects the matching constant layout.
#ifdef REBLUE_RECOMP
    args[argCount++] = L"-DREBLUE_RECOMP";
#elif defined(RENUT_RECOMP)
    args[argCount++] = L"-DRENUT_RECOMP";
#elif defined(UNLEASHED_RECOMP)
    args[argCount++] = L"-DUNLEASHED_RECOMP";
#endif

    const std::filesystem::path cached = dxcCachePath(shaderSource, args, argCount);  // ac1-nx
    if (!cached.empty())
        if (IDxcBlob* blob = dxcCacheRead(cached))
            return blob;

    IDxcResult* result = nullptr;
    HRESULT hr = dxcCompiler->Compile(&source, args, argCount, nullptr, IID_PPV_ARGS(&result));

    IDxcBlob* object = nullptr;
    if (SUCCEEDED(hr))
    {
        assert(result != nullptr);

        HRESULT status;
        hr = result->GetStatus(&status);
        assert(SUCCEEDED(hr));

        if (FAILED(status))
        {
            if (result->HasOutput(DXC_OUT_ERRORS))
            {
                IDxcBlobUtf8* errors = nullptr;
                hr = result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&errors), nullptr);
                assert(SUCCEEDED(hr) && errors != nullptr);

                fputs(errors->GetStringPointer(), stderr);

                errors->Release();
            }
        }
        else
        {
            hr = result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&object), nullptr);
            assert(SUCCEEDED(hr) && object != nullptr);
            if (!cached.empty() && object != nullptr)
                dxcCacheWrite(cached, object);
        }

        result->Release();
    }
    else
    {
        assert(result == nullptr);
    }

    return object;
}

// Copyright (C) 2026 Itsukiii
// SPDX-License-Identifier: GPL-3.0-only
#include "data_root.h"
#include <windows.storage.h>
#include <wrl.h>
#include <wrl/wrappers/corewrappers.h>

std::filesystem::path DataRoot::current(bool* packagedMode) {
    if(packagedMode)*packagedMode=true;
    UINT32 size = 0;
    LONG result = GetCurrentPackageFullName(&size, nullptr);
    if (!packaged(result, size)) {
        if(packagedMode)*packagedMode=false;
        wchar_t exe[32768];
        DWORD n = GetModuleFileNameW(nullptr, exe, ARRAYSIZE(exe));
        if (!n || n >= ARRAYSIZE(exe)) throw std::runtime_error("无法读取便携版程序目录");
        return std::filesystem::path(exe).parent_path();
    }

    using namespace ABI::Windows::Storage;
    using namespace Microsoft::WRL;
    using namespace Microsoft::WRL::Wrappers;
    auto check = [](HRESULT hr) {
        if (FAILED(hr)) throw std::runtime_error("无法访问商店版本地数据目录，请检查应用状态及权限。错误 " + std::to_string(hr));
    };
    ComPtr<IApplicationDataStatics> api;
    ComPtr<IApplicationData> data;
    ComPtr<IStorageFolder> folder;
    ComPtr<IStorageItem> item;
    HString path;
    check(RoGetActivationFactory(HStringReference(RuntimeClass_Windows_Storage_ApplicationData).Get(), IID_PPV_ARGS(&api)));
    check(api->get_Current(&data));
    check(data->get_LocalFolder(&folder));
    check(folder.As(&item));
    check(item->get_Path(path.GetAddressOf()));
    std::filesystem::path root(path.GetRawBuffer(nullptr));
    std::error_code error;
    if (!root.is_absolute() || !std::filesystem::is_directory(root, error))
        throw std::runtime_error("商店版数据目录不可用，未加载或替换文件。");
    return root;
}

// Copyright (C) 2026 Itsukiii
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <windows.h>
#include <appmodel.h>
#include <filesystem>
#include <stdexcept>

namespace DataRoot {
inline bool packaged(LONG result, UINT32 size) {
    if (result == APPMODEL_ERROR_NO_PACKAGE) return false;
    if (result == ERROR_INSUFFICIENT_BUFFER && size > 1) return true;
    throw std::runtime_error("无法确定应用包身份，已停止加载数据。错误 " + std::to_string(result));
}
std::filesystem::path current(bool* packagedMode=nullptr);
}

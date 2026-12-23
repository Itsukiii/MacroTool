// Copyright (C) 2026 Itsukiii
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <stdexcept>
#include <nlohmann/json.hpp>
using J=nlohmann::json;
#ifndef MT_VERSION
#define MT_VERSION L"0.9.3"
#endif
inline std::wstring wide(const std::string& s){
    int n=MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),nullptr,0);
    std::wstring r(n,0);
    MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),r.data(),n);
    return r;
}
inline std::string utf8(const std::wstring& s){
    int n=WideCharToMultiByte(CP_UTF8,0,s.data(),(int)s.size(),nullptr,0,nullptr,nullptr);
    std::string r(n,0);
    WideCharToMultiByte(CP_UTF8,0,s.data(),(int)s.size(),r.data(),n,nullptr,nullptr);
    return r;
}

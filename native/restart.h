// Copyright (C) 2026 Itsukiii
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "data_root.h"
#include "location.h"

// The successor verifies its own channel and load before acknowledging. No
// deletion authority, paths or execution state travel on the command line.
struct Restart {
    int tab=-1;
    RECT rect{};
    bool receive(const wchar_t* args){
        if(wcsncmp(args,L"--handoff ",10))return true;
        unsigned long long process=0,ready=0,accept=0;
        int packaged=0;
        if(swscanf_s(args+10,L"%llu %llu %llu %d %d %ld %ld %ld %ld",
            &process,&ready,&accept,&packaged,&tab,&rect.left,&rect.top,&rect.right,&rect.bottom)!=9||
            tab<0||tab>2||!GetProcessId((HANDLE)process))return false;
        Location loc;Store candidate;
        loc.base=DataRoot::current(&loc.packaged);
        if(packaged!=int(loc.packaged))return false;
        loc.open(candidate);
        if(!SetEvent((HANDLE)ready))return false;
        HANDLE events[]={(HANDLE)accept,(HANDLE)process};
        if(WaitForMultipleObjects(2,events,FALSE,15000)!=WAIT_OBJECT_0)return false;
        bool done=WaitForSingleObject((HANDLE)process,INFINITE)==WAIT_OBJECT_0;
        for(auto handle:{process,ready,accept})CloseHandle((HANDLE)handle);
        return done;
    }
    static bool launch(HWND main,bool packaged,int page) noexcept {
        try{
            wchar_t exe[32768];
            if(!GetModuleFileNameW(nullptr,exe,ARRAYSIZE(exe)))return false;
            RECT box{};
            GetWindowRect(main,&box);
            SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
            struct Handles{
                HANDLE list[3]{};
                ~Handles(){for(auto h:list)if(h)CloseHandle(h);}
            } handles;
            auto& a=handles.list;
            a[0]=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,TRUE,GetCurrentProcessId());
            a[1]=CreateEventW(&sa,TRUE,FALSE,nullptr);
            a[2]=CreateEventW(&sa,TRUE,FALSE,nullptr);
            if(!a[0]||!a[1]||!a[2])return false;
            wchar_t args[320];
            swprintf_s(args,L"MacroTool.exe --handoff %llu %llu %llu %d %d %ld %ld %ld %ld",
                UINT_PTR(a[0]),UINT_PTR(a[1]),UINT_PTR(a[2]),int(packaged),page,box.left,box.top,box.right,box.bottom);
            SIZE_T bytes=0;
            InitializeProcThreadAttributeList(nullptr,1,0,&bytes);
            std::vector<BYTE> storage(bytes);
            STARTUPINFOEXW si{};si.StartupInfo.cb=sizeof(si);
            si.lpAttributeList=(LPPROC_THREAD_ATTRIBUTE_LIST)storage.data();
            if(!InitializeProcThreadAttributeList(si.lpAttributeList,1,0,&bytes))return false;
            PROCESS_INFORMATION pi{};
            bool created=UpdateProcThreadAttribute(si.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                a,sizeof(a),nullptr,nullptr)&&CreateProcessW(exe,args,nullptr,nullptr,TRUE,
                EXTENDED_STARTUPINFO_PRESENT,nullptr,nullptr,&si.StartupInfo,&pi);
            DeleteProcThreadAttributeList(si.lpAttributeList);
            if(!created)return false;
            CloseHandle(pi.hThread);
            HANDLE events[]={a[1],pi.hProcess};
            bool ready=WaitForMultipleObjects(2,events,FALSE,15000)==WAIT_OBJECT_0&&SetEvent(a[2]);
            if(ready)AllowSetForegroundWindow(pi.dwProcessId);
            CloseHandle(pi.hProcess);
            return ready;
        }catch(...){return false;}
    }
};

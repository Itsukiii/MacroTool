// Copyright (C) 2026 Itsukiii
// SPDX-License-Identifier: GPL-3.0-only
// Standalone, opt-in diagnostic. Never store samples or install input hooks.
#include <windows.h>
#include <mmsystem.h>
#include <psapi.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <thread>
#pragma comment(lib,"winmm.lib")
#pragma comment(lib,"user32.lib")

using Clock = std::chrono::steady_clock;
double ms(Clock::time_point a, Clock::time_point b) {
    return std::chrono::duration<double,std::milli>(b-a).count();
}
struct Stats {
    int polls{}, failures{}, changes{}, gaps{};
    double maxPoll{}, maxGap{};
};
struct Window { DWORD pid; HWND handle{}; };
BOOL CALLBACK findMain(HWND h, LPARAM data) {
    auto& w = *reinterpret_cast<Window*>(data);
    DWORD pid;
    GetWindowThreadProcessId(h,&pid);
    if(pid==w.pid && IsWindowVisible(h)) {
        wchar_t name[100]{};
        GetClassNameW(h,name,100);
        if(!wcscmp(name,L"MacroTool.Main")) { w.handle=h; return FALSE; }
    }
    return TRUE;
}
int wmain(int argc,wchar_t** argv) {
    if(argc!=2) {
        puts("Usage: pointer_probe.exe \"path to MacroTool.exe\"\n"
             "Exit all instances first. Keep moving a physical mouse continuously.");
        return 1;
    }
    const auto path=std::filesystem::absolute(argv[1]);
    if(!std::filesystem::is_regular_file(path)||_wcsicmp(path.filename().c_str(),L"MacroTool.exe")) {
        puts("Supply the path of a MacroTool.exe file.");
        return 1;
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    puts("Move the mouse continuously in circles now. Launch in 3s; continue until results.");
    fflush(stdout);
    Sleep(1000);
    std::atomic<int> phase=0;
    Stats result[3]{};
    DWORD error=0;
    bool fine=timeBeginPeriod(1)==TIMERR_NOERROR;
    std::thread sampler([&]{
        POINT previous{};
        bool live=false;
        auto poll=Clock::now(), change=poll;
        int last=0;
        for(;;) {
            Sleep(1);
            POINT p{};
            auto ok=GetCursorPos(&p);
            if(!ok)error=GetLastError();
            auto now=Clock::now();
            int i=phase.load();
            if(i>=3)break;
            Stats& s=result[i];
            ++s.polls;
            s.maxPoll=std::max(s.maxPoll,ms(poll,now));
            poll=now;
            if(!ok) { ++s.failures; live=false; continue; }
            if(!live || p.x!=previous.x || p.y!=previous.y) {
                if(live) {
                    double gap=ms(change,now);
                    // Include gaps that span launch/ready boundaries in launch.
                    auto& target=result[(i!=last)?1:i];
                    ++target.changes;
                    target.maxGap=std::max(target.maxGap,gap);
                    if(gap>=30)++target.gaps;
                }
                previous=p; change=now; last=i; live=true;
            }
        }
    });
    Sleep(2000);
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    phase=1;
    auto begin=Clock::now();
    BOOL created=CreateProcessW(path.c_str(),nullptr,nullptr,nullptr,FALSE,0,nullptr,
                                path.parent_path().c_str(),&si,&pi);
    DWORD launchError=created?0:GetLastError();
    Window app{pi.dwProcessId};
    bool ready=false;
    if(created) {
        CloseHandle(pi.hThread);
        while(ms(begin,Clock::now())<10000 && WaitForSingleObject(pi.hProcess,0)==WAIT_TIMEOUT) {
            EnumWindows(findMain,reinterpret_cast<LPARAM>(&app));
            if(app.handle && SendMessageTimeoutW(app.handle,WM_NULL,0,0,SMTO_ABORTIFHUNG,500,nullptr)) {
                ready=true; break;
            }
            Sleep(2);
        }
    }
    double elapsed=ms(begin,Clock::now());
    phase=2;
    if(ready)Sleep(3000);
    phase=3;
    sampler.join();
    if(fine)timeEndPeriod(1);
    if(!ready)printf("No new responsive main window. Exit other instances. CreateProcess error=%lu\n",launchError);
    else {
        printf("visible_responsive_ms=%.3f\n",elapsed);
        PROCESS_MEMORY_COUNTERS_EX mem{};
        if(GetProcessMemoryInfo(pi.hProcess,reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&mem),sizeof(mem)))
            printf("working_set_bytes=%zu private_commit_bytes=%zu\n",mem.WorkingSetSize,mem.PrivateUsage);
    }
    if(created)CloseHandle(pi.hProcess);
    printf("target_ms=1 timer_request_ok=%d cursor_error=%lu\n",fine,error);
    const char* labels[]={"before","launch","after"};
    for(int i=0;i<3;++i) {
        const Stats& s=result[i];
        printf("%s polls=%d failed=%d max_poll_ms=%.3f changes=%d ",labels[i],s.polls,s.failures,s.maxPoll,s.changes);
        if(s.changes && !s.failures)
            printf("max_gap_ms=%.3f gaps_ge_30ms=%d\n",s.maxGap,s.gaps);
        else puts("max_gap_ms=NA gaps_ge_30ms=NA");
    }
    return ready?0:2;
}

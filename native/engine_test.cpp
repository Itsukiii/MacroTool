#include "engine.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <thread>

int main() {
    engine_unit_tests();
    HWND h=CreateWindowW(L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,nullptr,nullptr);
    assert(h);
    Engine e;
    e.init(h);
    auto empty=J::parse(R"({"record":[],"play":[]})");
    assert(e.bind(empty).empty());
    auto duplicate=J::parse(R"({"record":[7,131],"play":[7,131]})");
    assert(!e.bind(duplicate).empty());
    auto occupied=empty;
    occupied["play"]={7,132};
    if (RegisterHotKey(h,100,7,132)) {
        assert(!e.bind(occupied).empty());
        UnregisterHotKey(h,100);
        assert(e.bind(occupied).empty());
        assert(e.bind(empty).empty());
        assert(RegisterHotKey(h,100,7,132));
        UnregisterHotKey(h,100);
    }
    auto waitOnly=J::parse(R"({"name":"wait","actions":[{"type":"wait","duration_us":60000000}],
        "run":{"mode":"count","count":1,"speed":1,"interval_ms":0,"jitter_ms":0,"duration_ms":1000,"countdown_ms":0}})");
    for (int countdown:{0,60000}) {
        waitOnly["run"]["countdown_ms"]=countdown;
        e.play(waitOnly,J::array());
        Sleep(30);
        assert(e.progress().running);
        auto start=std::chrono::steady_clock::now();
        e.stop();
        while (e.progress().running) Sleep(1);
        double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        assert(ms<500);
        printf("%s stop latency %.2f ms\n",countdown?"countdown":"60s wait",ms);
        e.play(waitOnly,J::array());
        auto closed=e.endPlay();
        assert(!closed.running && closed.error.empty() && !e.progress().running);
    }
    e.shutdown();
    DestroyWindow(h);
}

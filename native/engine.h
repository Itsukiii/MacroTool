#pragma once
#include "common.h"
#include <memory>

struct Progress {
    bool running = false;
    int row = -1;
    std::wstring text, error;
};

// Called on the UI thread. The two workers are lazy, per-task resources.
class Engine {
public:
    Engine();
    ~Engine();
    void init(HWND owner);
    std::wstring bind(const J& hotkeys);
    void mute(bool);
    bool hotkey(WPARAM id);
    void record(const J& capture);
    J drain();
    J endRecord(std::wstring& warning);
    std::wstring check(const J& item, const J& events);
    void play(const J& item, const J& events, bool fromHotkey=false);
    Progress progress();
    Progress endPlay();
    void stop();
    void shutdown();
private:
#ifdef ENGINE_TEST
    friend void engine_unit_tests();
#endif
    struct State;
    std::unique_ptr<State> state;
};
#ifdef ENGINE_TEST
void engine_unit_tests();
#endif

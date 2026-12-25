// Copyright (C) 2026 Itsukiii
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "store.h"
#include <functional>

struct Location {
    using Path=std::filesystem::path;
    struct Choice {
        Path path;
        bool existing=false, allowMove=false;
        size_t events=0, chains=0;
        Store::Snapshot expected;
    };
    Path base;
    bool packaged=false;
    std::function<bool()> handoff;
    bool confirmTrigger=false;
    void allowTrigger();
    bool custom=false,noticeRequired=false;
    void acknowledged();
    void open(Store& store);
    Choice probe(Path path, const Store* source) const;
    // False means activation succeeded but old files remain.
    bool activate(const Choice&, const Store* source, bool removeSource);
#ifdef LOCATION_TEST
    void (*checkpoint)(int)=nullptr;
#endif
private:
    std::optional<std::string> previous;
};

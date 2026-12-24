#pragma once
#include "common.h"
#include <functional>
#include <vector>
#include <string>

struct Span {
    int start,end;
    std::string kind;
    std::wstring value;
    long long elapsed=0;
    bool linked=false; // shares a modifier with the following row
};
std::vector<Span> summarize(const J& rows);
std::wstring describe(const J& rows, const Span& span);
J editAction(HWND owner, const J& rows, Span span);
J editStep(HWND owner, const J& step, const J& events);
void preview(int x,int y);
void clearPreview();
bool preferences(HWND owner, const std::wstring& directory, J& settings, std::function<std::wstring(const J&)> apply);
int askClose(HWND owner, bool& remember);
bool confirmKeyboardRecording(HWND owner);
int confirm(HWND owner,const std::wstring& text,UINT type);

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
    int wheel=-1; // first scroll sample, after an optional Ctrl press
    long long delta=0;
};
std::vector<Span> summarize(const J& rows);
std::wstring describe(const J& rows, const Span& span);
J editAction(HWND owner, const J& rows, Span span);
J editStep(HWND owner, const J& step, const J& events);
void preview(int x,int y);
void clearPreview();
using ChangeDirectoryFn=std::function<bool(HWND,bool,const J&)>;
int recoverDirectory(const std::wstring& message);
int confirmDirectory(HWND,const std::wstring&,const std::wstring&,bool,bool,bool,size_t,size_t);
bool preferences(HWND owner, const std::wstring& directory, J& settings,bool custom,bool packaged,ChangeDirectoryFn change, std::function<std::wstring(const J&)> apply);
int askClose(HWND owner, bool& remember);
bool confirmKeyboardRecording(HWND owner);
int confirm(HWND owner,const std::wstring& text,UINT type);

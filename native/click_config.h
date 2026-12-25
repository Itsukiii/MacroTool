// Copyright (C) 2026 Itsukiii
// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "common.h"
#include <algorithm>

struct ClickConfig {
    int button=0, interval=100,low=80,high=120,hold=0,limit=0,count=100,duration=10000,vk=0,mods=0;
    bool random=false,manual=false,pressedMode=false,block=false;
    bool operator==(const ClickConfig&) const=default;
    static constexpr int buttons[]={VK_LBUTTON,VK_RBUTTON,VK_MBUTTON,VK_XBUTTON1,VK_XBUTTON2};
    static constexpr const wchar_t* names[]={L"左键",L"右键",L"中键",L"侧键 1",L"侧键 2"};
    static int modifier(int key){
        switch(key){
        case VK_CONTROL:case VK_LCONTROL:case VK_RCONTROL:return MOD_CONTROL;
        case VK_SHIFT:case VK_LSHIFT:case VK_RSHIFT:return MOD_SHIFT;
        case VK_MENU:case VK_LMENU:case VK_RMENU:return MOD_ALT;
        case VK_LWIN:case VK_RWIN:return MOD_WIN;
        default:return 0;
        }
    }
    bool mouse()const{return std::find(std::begin(buttons),std::end(buttons),vk)!=std::end(buttons);}
    bool conflicts(const J& keys)const{
        if(!vk||mouse())return false;
        for(auto k:{"record","play"})if(keys.at(k)==J::array({mods,vk}))return true;
        return false;
    }
    std::wstring error()const{
        if(button<0||button>4||limit<0||limit>2)return L"选项无效";
        for(int n:{interval,low,high})if(n<1||n>86400000)return L"间隔应为 1–86400000 ms";
        if(low>high)return L"最小间隔不能超过最大值";
        if(hold<0||hold>=86400000||(manual&&hold>=(random?low:interval)))return L"按下时长必须小于最短间隔";
        if(count<1)return L"次数必须为正整数";
        if(duration<1)return L"时长必须大于零";
        if(mods<0||mods>15||vk<0||vk>254||(!vk&&mods)||modifier(vk)||vk==VK_ESCAPE||vk==VK_PACKET)return L"快捷键无效";
        return {};
    }
    int holdFor(int period)const{return manual?hold:std::min(20,period/2);}
    std::wstring keyName()const{
        if(!vk)return L"未设置";
        std::wstring s;
        if(mods&MOD_CONTROL)s+=L"Ctrl + ";
        if(mods&MOD_ALT)s+=L"Alt + ";
        if(mods&MOD_SHIFT)s+=L"Shift + ";
        if(mods&MOD_WIN)s+=L"Win + ";
        for(int i=0;i<5;i++)if(vk==buttons[i])return s+names[i];
        UINT scan=MapVirtualKeyW(vk,MAPVK_VK_TO_VSC_EX);
        wchar_t text[96]{};
        if(scan&&GetKeyNameTextW(((scan&255)<<16)|(scan>255?1<<24:0),text,96))return s+text;
        return s+L"VK "+std::to_wstring(vk);
    }
    J json()const{
        return {{"format_version",1},{"button",button},{"interval_ms",interval},{"random",random},
          {"low_ms",low},{"high_ms",high},{"manual",manual},{"hold_ms",hold},{"limit",limit},
          {"count",count},{"duration_ms",duration},{"vk",vk},{"mods",mods},{"pressed_mode",pressedMode},{"block",block}};
    }
    static ClickConfig parse(const J& j){
        auto value=[&](const char* key){
            auto& n=j.at(key);
            if(!n.is_number_integer()||n<0||n>INT_MAX)throw std::runtime_error("数值无效");
            return n.get<int>();
        };
        if(value("format_version")!=1)throw std::runtime_error("版本无效");
        ClickConfig c{value("button"),value("interval_ms"),value("low_ms"),value("high_ms"),value("hold_ms"),
            value("limit"),value("count"),value("duration_ms"),value("vk"),value("mods"),
            j.at("random"),j.at("manual"),j.at("pressed_mode"),j.at("block")};
        if(!c.error().empty())throw std::runtime_error(utf8(c.error()));
        return c;
    }
};

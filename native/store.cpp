// Copyright (C) 2026 Itsukiii
// SPDX-License-Identifier: GPL-3.0-only
#include "store.h"
#include <objbase.h>
#include <algorithm>
#include <cwctype>
#include <fstream>
#include <set>
#include <stdexcept>

namespace fs = std::filesystem;

J defaultRun() {
    return {{"interval_ms",0},{"jitter_ms",0},{"speed",1.0},{"mode","count"},
            {"count",1},{"duration_ms",60000},{"unit","分"},{"countdown_ms",0}};
}

namespace {
using namespace std;
using Path = fs::path;
using Bytes = optional<string>;
using Id = int64_t;
constexpr Id MaxID = INT64_MAX-1;

struct Group {
    const char *items, *rows, *counter, *order;
    const wchar_t *folder;
};
constexpr Group groups[] = {
    {"events","actions","next_event_id","events_order",L"macros"},
    {"chains","steps","next_chain_id","chains_order",L"chains"}
};

void require(bool ok, const string& message) {
    if (!ok) throw runtime_error(message);
}

string name(const Path& p) { return utf8(p.wstring()); }

string uuid() {
    GUID guid{};
    wchar_t value[39]{};
    require(SUCCEEDED(CoCreateGuid(&guid)) && StringFromGUID2(guid,value,39), "无法生成库标识");
    return utf8(wstring(value+1,36));
}

Bytes readFile(const Path& path) {
    auto attr = GetFileAttributesW(path.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES) {
        DWORD code = GetLastError();
        if (code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND) return {};
        throw runtime_error(name(path)+" 无法访问，错误 "+to_string(code));
    }
    require(!(attr & (FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)),name(path)+" 不是普通文件");
    ifstream in(path, ios::binary | ios::ate);
    streamoff length=in.tellg();
    require(length>=0,name(path)+" 无法读取");
    string contents(size_t(length), '\0');
    in.seekg(0);
    require(bool(in.read(contents.data(),length)),name(path)+" 读取失败");
    return contents;
}

void check(const Path& path, const Bytes& before) {
    require(readFile(path)==before, name(path)+" 已在外部变更或被占用，请重启后重新加载");
}

void writeFile(const Path& path, const Bytes& before, const Bytes& after) {
    const auto error = [&] {
        return runtime_error(name(path)+" 写入失败，请检查目录权限及文件占用");
    };
    if (!after) {
        check(path,before);
        if (!DeleteFileW(path.c_str())) throw error();
        return;
    }
    Path tmp=path.parent_path()/(wide(uuid())+L".tmp");
    auto h=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (h==INVALID_HANDLE_VALUE) throw error();
    DWORD n=0;
    bool ok=after->size()<=MAXDWORD && WriteFile(h,after->data(),DWORD(after->size()),&n,nullptr)
            && n==after->size() && FlushFileBuffers(h);
    CloseHandle(h);
    try {
        if (!ok) throw error();
        check(path,before);
        if (!MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH |
                         (before ? MOVEFILE_REPLACE_EXISTING : 0))) throw error();
    } catch (...) {
        DeleteFileW(tmp.c_str());
        throw;
    }
}

void backup(Path path,const Bytes& raw) {
    path.replace_extension(L".v1.bak");
    auto old=readFile(path);
    if (!old) writeFile(path,{},raw);
    else require(old==raw,name(path)+" 已存在不同备份，请移走后重试");
}

string encode(const J& data) { return data.dump(2)+"\n"; }

bool number(const J& x,Id low,Id high) {
    return x.is_number_integer() && (!x.is_number_unsigned() || x.get<uint64_t>()<=uint64_t(INT64_MAX))
           && x.get<Id>()>=low && x.get<Id>()<=high;
}

Id field(const J& d,const char* k,Id low=1,Id high=INT32_MAX) {
    if (!d.contains(k) || !number(d.at(k),low,high)) throw runtime_error(string(k)+" 缺失或不是有效整数");
    return d.at(k).get<Id>();
}

bool nonblank(const J& v) {
    if (!v.is_string()) return false;
    auto s=wide(v.get<string>());
    return any_of(s.begin(),s.end(),[](wchar_t c){return !iswspace(c) && c!=0x3000 && c!=0xa0;});
}

void validateRun(const J& r) {
    constexpr Id limit=10'000'000'000'000;
    for (auto k:{"interval_ms","jitter_ms","countdown_ms"}) field(r,k,0,limit);
    field(r,"count");
    field(r,"duration_ms",1,limit);
    auto& m=r.at("mode");
    auto& u=r.at("unit");
    auto& speed=r.at("speed");
    require(m=="count" || m=="time" || m=="manual","mode 无效");
    require(u=="毫秒" || u=="秒" || u=="分" || u=="时","unit 无效");
    require(speed.is_number() && speed>0 && speed<=1e100,"speed 无效");
}

void validateAction(const J& a) {
    auto& t=a.at("type");
    if (t=="wait") {
        field(a,"duration_us",1,1'000'000'000'000'000);
    } else if (t=="key_down" || t=="key_up") {
        field(a,"vk",1,254);
        field(a,"scan",0,65535);
        require(a.at("extended").is_boolean(),"extended 无效");
    } else {
        field(a,"x",INT32_MIN);
        field(a,"y",INT32_MIN);
        if (t=="wheel") {
            require(field(a,"delta",-32768,32767)!=0,"delta 不得为零");
            require(a.at("horizontal").is_boolean(),"horizontal 无效");
        } else if (t=="down" || t=="up") {
            auto& b=a.at("button");
            require(b=="left" || b=="right" || b=="middle" || b=="x1" || b=="x2","button 无效");
        } else require(t=="move","type 无效");
    }
}

Id validateItem(const Group& g,const J& item,Id& nextEvent) {
    auto uid=field(item,"id",1,MaxID);
    require(nonblank(item.at("name")),"名称不能为空");
    if (item.contains("run")) validateRun(item.at("run"));
    auto& rows=item.at(g.rows);
    require(rows.is_array(),string(g.rows)+" 必须是数组");
    size_t i=0;
    for (auto& row:rows) {
        ++i;
        try {
            if (string_view(g.rows)=="actions") validateAction(row);
            else if (row.at("type")=="event")
                nextEvent=max(nextEvent,field(row,"event_id",1,MaxID)+1);
            else {
                require(row.at("type")=="pause","type 无效");
                field(row,"duration_ms",1,1'000'000'000'000);
            }
        } catch (const exception& e) {
            throw runtime_error(string(g.rows)+" 第 "+to_string(i)+" 行 "+e.what());
        }
    }
    return uid;
}

// The editor uses V1 arrays in memory. V2 stores only their ordering and
// counters in library.json. Keep unrecognized metadata fields on round trip.
J metadata(J& data,bool scanned=false) {
    field(data,"format_version",1,1);
    require(nonblank(data.at("library_id")),"library_id 无效");
    J meta=J::object();
    for (auto& [key,value]:data.items())
        if (key!="events" && key!="chains") meta[key]=value;
    meta["format_version"]=2;
    Id nextEvent=field(data,"next_event_id",1,INT64_MAX);
    for (auto& g:groups) {
        Id next=field(data,g.counter,1,INT64_MAX);
        require(data.at(g.items).is_array(),string(g.items)+" 必须是数组");
        auto& order=meta[g.order]=J::array();
        set<Id> seen;
        for (auto& entry:data.at(g.items)) {
            Id uid=scanned ? entry.at("id").get<Id>() : validateItem(g,entry,nextEvent);
            require(seen.insert(uid).second,string(g.items)+" ID 重复 "+to_string(uid));
            order.push_back(uid);
            next=max(next,uid+1);
        }
        data[g.counter]=meta[g.counter]=next;
    }
    if (nextEvent>data.at("next_event_id").get<Id>())
        data["next_event_id"]=meta["next_event_id"]=nextEvent;
    return meta;
}

J defaultPrefs() {
    return {{"format_version",2},{"hotkeys",{{"play",J::array()},{"record",J::array()}}},
        {"capture",{{"buttons",true},{"wheel",true},{"keyboard",true},{"move",false}}},
        {"defaults",{{"events",defaultRun()},{"chains",defaultRun()}}},
        {"ui",{{"full",false},{"pin",false},{"floating",true},{"auto_record",false},
               {"auto_play",false},{"close",nullptr},{"page","events"},
               {"library_id",""},{"events",nullptr},{"chains",nullptr}}}};
}

bool validKey(const J& x) {
    if (!x.is_array() || x.size()!=2 || !number(x[0],0,15) || !number(x[1],1,254)) return false;
    int v=x[1].get<int>();
    return v!=16 && v!=17 && v!=18 && v!=91 && v!=92 && !(v>=160 && v<=165);
}

void validatePrefs(J& d) {
    field(d,"format_version",2,2);
    auto& keys=d.at("hotkeys");
    for (auto k:{"play","record"}) {
        auto& v=keys.at(k);
        require(v.is_array() && (v.empty() || validKey(v)),string("hotkeys.")+k+" 无效");
    }
    require(keys["play"].empty() || keys["play"]!=keys["record"],"两个快捷键不能重复");
    for (auto k:{"buttons","wheel","keyboard","move"})
        require(d.at("capture").at(k).is_boolean(),string("capture.")+k+" 无效");
    auto& ui=d.at("ui");
    require(ui.is_object(),"ui 无效");
    J defaults=defaultPrefs();
    for (auto& [key,value]:defaults["ui"].items()) {
        if (!ui.contains(key)) ui[key]=value;
        if (value.is_boolean()) require(ui[key].is_boolean(),"ui."+key+" 无效");
    }
    require(ui["library_id"].is_string(),"ui.library_id 无效");
    require(ui["close"].is_null() || ui["close"]=="tray" || ui["close"]=="exit","ui.close 无效");
    require(ui["page"]=="events" || ui["page"]=="chains","ui.page 无效");
    for (auto& g:groups) {
        if (!ui[g.items].is_null()) field(ui,g.items,1,INT64_MAX);
        validateRun(d.at("defaults").at(g.items));
    }
    for (auto k:{"geometry","widths"}) {
        if (!ui.contains(k)) continue;
        auto& vals=ui[k];
        size_t n=string_view(k)=="geometry"?4:3;
        require(vals.is_array() && vals.size()==n,string("ui.")+k+" 无效");
        for (size_t i=0;i<n;++i)
            require(number(vals[i],(n==4 && i<2)?-99999:1,99999),string("ui.")+k+" 超出范围");
    }
}


vector<Path> objects(const Path& directory) {
    vector<Path> paths;
    if(!fs::exists(directory)) return paths;
    for (auto& e:fs::directory_iterator(directory)) {
        if (e.is_symlink() || !e.is_regular_file()) continue;
        auto filename=e.path().filename().wstring();
        transform(filename.begin(),filename.end(),filename.begin(),[](wchar_t c){return wchar_t(towlower(c));});
        if (!filename.ends_with(L".json") || filename.starts_with(L".") || filename.starts_with(L"~")
            || filename.ends_with(L".tmp.json") || filename.ends_with(L".bak.json")
            || filename.ends_with(L".backup.json") || filename.ends_with(L"~.json")) continue;
        paths.push_back(e.path());
    }
    sort(paths.begin(),paths.end());
    return paths;
}

Path target(const Path& folder, Id uid) {
    return folder/(to_wstring(uid)+L".json");
}

void splitV1(const Path& root, const J& legacy) {
    for (auto& g:groups) {
        Path folder=root/g.folder;
        map<Id,const J*> pending;
        for (auto& entry:legacy.at(g.items)) pending.emplace(entry.at("id").get<Id>(),&entry);
        for (auto& p:objects(folder)) {
            J item=J::parse(readFile(p).value(),nullptr,false);
            if (item.contains("id") && number(item["id"],1,MaxID)) {
                Id id=item.at("id").get<Id>();
                if (pending.contains(id))
                    require(_wcsicmp(target(folder,id).c_str(),p.c_str())==0,name(p)+" 与待升级的 ID 冲突");
            }
        }
        for (auto [uid,entry]:pending) {
            Path path=target(folder,uid);
            if (!readFile(path)) writeFile(path,{},encode(*entry));
            auto bytes=readFile(path);
            require(bytes && J::parse(*bytes,nullptr,false)==*entry,name(path)+" 升级冲突，请检查文件后重试");
        }
    }
}

} // namespace

void Store::readClick(){
    click={};clickWarning.clear();
    autoFile={root()/"config/autoclicker.json",{}};
    try{
        autoFile.raw=readFile(autoFile.path);
        if(autoFile.raw)click=ClickConfig::parse(J::parse(*autoFile.raw));
    }catch(const std::exception&){
        clickWarning=L"连点配置无法读取，已停用其快捷键。请移走或修复 config\\autoclicker.json 后重新启动。";
    }
}
void Store::saveClick(const ClickConfig& data){
    require(clickWarning.empty(),utf8(clickWarning));
    require(data.error().empty(),utf8(data.error()));
    check(meta.path,meta.raw);
    J doc=autoFile.raw?J::parse(*autoFile.raw):J::object();
    doc.update(data.json());
    Bytes after=encode(doc);
    writeFile(autoFile.path,autoFile.raw,after);
    autoFile.raw=std::move(after);click=data;
}

void Store::load(fs::path root) {
    files.clear();
    warnings.clear();
    meta={root/L"config"/L"library.json",{}};
    prefs={root/L"settings.json",{}};
    try {
        for (auto& g:groups) fs::create_directories(meta.path.parent_path()/g.folder);
        lib=readLibrary();
    } catch(const std::exception& e) {
        throw std::runtime_error(name(meta.path)+"\n"+e.what());
    }
    try {
        settings=readSettings();
        readClick();
    } catch(const std::exception& e) {
        throw std::runtime_error(name(prefs.path)+"\n"+e.what());
    }
}

J Store::readSettings(bool probe) {
    prefs.raw=readFile(prefs.path);
    J d=prefs.raw ? J::parse(*prefs.raw) : defaultPrefs();
    bool legacy=field(d,"format_version",1,2)==1;
    if (legacy) {
        auto& k=d.at("hotkeys");
        for (auto key:{"record","finish","play","stop"}) require(k.contains(key),"旧快捷键字段不完整");
        if (!validKey(k["record"])) k["record"]=k.at("finish");
        if (!validKey(k["play"])) k["play"]=k.at("stop");
        k.erase("stop");
        k.erase("finish");
        if (validKey(k["play"]) && k["play"]==k["record"]) {
            warnings+=L"旧快捷键冲突，已清空，请重新设置\n";
            k["play"]=k["record"]=J::array();
        }
        d["format_version"]=2;
    }
    validatePrefs(d);
    if(probe)return d;
    if (legacy) backup(prefs.path,prefs.raw);
    if (!prefs.raw || legacy) {
        auto raw=encode(d);
        writeFile(prefs.path,prefs.raw,raw);
        prefs.raw=std::move(raw);
    }
    return d;
}

J Store::readLibrary(bool probe) {
    auto root=meta.path.parent_path();
    meta.raw=readFile(meta.path);
    J info;
    if (!meta.raw) {
        info={{"format_version",2},{"library_id",uuid()},{"next_event_id",101},{"next_chain_id",1},
              {"events_order",J::array()},{"chains_order",J::array()}};
    } else {
        info=J::parse(*meta.raw);
        if (field(info,"format_version",1,2)==1) {
            auto converted=metadata(info);
            if(probe){
                for(auto& g:groups)for(auto& file:objects(root/g.folder)){
                    auto item=J::parse(*readFile(file));
                    auto& list=info.at(g.items);
                    require(std::find(list.begin(),list.end(),item)!=list.end(),"旧库存在冲突的独立文件");
                }
                return info;
            }
            backup(meta.path,meta.raw);
            splitV1(root,info);
            auto raw=encode(converted);
            writeFile(meta.path,meta.raw,raw); // commit marker comes last
            meta.raw=std::move(raw);
            info=std::move(converted);
        }
    }

    require(nonblank(info.at("library_id")),"library_id 无效");
    J data=info;
    data["format_version"]=1;
    Id high=field(info,"next_event_id",1,INT64_MAX);
    for (auto& g:groups) {
        require(!info.contains(g.items),"元数据含重复正文");
        const auto& order=info.at(g.order);
        require(order.is_array(),std::string(g.order)+" 不是数组");
        Id next=field(info,g.counter,1,INT64_MAX);
        std::map<Id,J> items;
        std::map<Id,std::vector<Path>> paths;
        for (auto& p:objects(root/g.folder)) {
            try {
                auto raw=readFile(p);
                auto item=J::parse(raw.value());
                auto id=field(item,"id",1,MaxID);
                paths[id].push_back(p);
                next=std::max(next,id+1);
                validateItem(g,item,high);
                items.emplace(id,std::move(item));
                files[{g.items,id}]={p,std::move(raw)};
            } catch(const std::exception& e) {
                warnings+=p.wstring()+L"\n"+wide(e.what())+L"\n";
            }
        }
        for (auto& [id,duplicates]:paths) if (duplicates.size()>1) {
            items.erase(id);
            files.erase({g.items,id});
            warnings+=L"重复 ID "+std::to_wstring(id)+L"，已停用以下文件\n";
            for (auto& p:duplicates) warnings+=p.wstring()+L"\n";
        }

        data.erase(g.order);
        data[g.counter]=next;
        auto& rows=data[g.items]=J::array();
        std::set<Id> seen;
        for (auto& k:order) {
            require(number(k,1,MaxID) && seen.insert(k.get<Id>()).second,std::string(g.order)+" 无效或重复");
            if (auto it=items.find(k.get<Id>());it!=items.end()) {
                rows.push_back(std::move(it->second));
                items.erase(it);
            } else if(probe)throw std::runtime_error(warnings.empty()?"索引引用的文件缺失":utf8(warnings));
        }
        for (auto& entry:items) rows.push_back(std::move(entry.second));
    }
    data["next_event_id"]=std::max(data["next_event_id"].get<Id>(),high);
    auto actual=metadata(data,true);
    if(probe)return data;
    if (!meta.raw || (warnings.empty() && actual!=info)) {
        auto raw=encode(actual);
        writeFile(meta.path,meta.raw,raw);
        meta.raw=std::move(raw);
    }
    return data;
}

void Store::saveSettings(J data) {
    check(meta.path,meta.raw);
    validatePrefs(data);
    auto raw=encode(data);
    if (!prefs.raw || *prefs.raw!=raw) {
        writeFile(prefs.path,prefs.raw,raw);
        prefs.raw=std::move(raw);
    } else check(prefs.path,prefs.raw);
    settings=std::move(data);
}

void Store::saveLibrary(J data) {
    using Key=std::pair<std::string,Id>;
    struct Edit { Key key; Path path; Bytes before, after; };
    auto info=metadata(data);
    check(meta.path,meta.raw);
    std::vector<Edit> changes;
    for (auto& g:groups) {
        std::map<Id,const J*> old;
        for (auto& item:lib.at(g.items)) old[item.at("id").get<Id>()]=&item;
        for (auto& item:data.at(g.items)) {
            auto uid=item.at("id").get<Id>();
            Key key{g.items,uid};
            auto prev=old.extract(uid);
            if (prev.empty()) {
                auto path=target(meta.path.parent_path()/g.folder,uid);
                changes.push_back({key,path,{},encode(item)});
            } else if (*prev.mapped()!=item) {
                auto& doc=files.at(key);
                changes.push_back({key,doc.path,doc.raw,encode(item)});
            }
        }
        for (auto& p:old) {
            Key key{g.items,p.first};
            auto& doc=files.at(key);
            changes.push_back({key,doc.path,doc.raw,{}});
        }
    }
    if (J::parse(*meta.raw)!=info) changes.push_back({{},meta.path,meta.raw,encode(info)});
    for (auto& e:changes) check(e.path,e.before);

    size_t applied=0;
    try {
        for (auto& e:changes) {
            writeFile(e.path,e.before,e.after);
            ++applied;
        }
    } catch (...) {
        while (applied) {
            auto& e=changes[--applied];
            writeFile(e.path,e.after,e.before);
        }
        throw;
    }
    for (auto& e:changes) {
        if (e.key.first.empty()) meta.raw=std::move(e.after);
        else if (!e.after) files.erase(e.key);
        else files[e.key]={std::move(e.path),std::move(e.after)};
    }
    lib=std::move(data);
}

void Store::inspect(fs::path dir) {
    *this=Store{};
    meta.path=dir/L"config"/L"library.json";
    prefs.path=dir/L"settings.json";
    require(fs::exists(meta.path),"缺少库索引，不能启用该目录");
    lib=readLibrary(true);
    require(meta.raw && warnings.empty(),"库文件损坏或 ID 重复，请先检查数据");
    settings=readSettings(true);
    readClick();
}

Store::Snapshot Store::snapshot() const {
    Snapshot result;
    auto add=[&](const File& f){
        check(f.path,f.raw);
        if(f.raw) result.emplace(f.path.lexically_relative(root()),*f.raw);
    };
    add(meta);add(prefs);add(autoFile);
    for(auto& [key,file]:files)add(file);
    for(auto p:{prefs.path,meta.path}){
        p.replace_extension(L".v1.bak");
        if(auto bytes=readFile(p))result.emplace(p.lexically_relative(root()),std::move(*bytes));
    }
    return result;
}

#include "location.inc"

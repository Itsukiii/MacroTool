// Run against private copies of the historical fixtures, never production data.
#include "location.h"
#include "data_root.h"
#include <fstream>
#include <iostream>
#include <source_location>
#include <stdexcept>

namespace fs=std::filesystem;

namespace {
void verify(bool ok,int line) {
    if (!ok) throw std::runtime_error("store_test failed at line "+std::to_string(line));
}
#define VERIFY(expr) verify((expr),__LINE__)

std::string bytes(const fs::path& path) {
    std::ifstream file(path,std::ios::binary);
    VERIFY(file.is_open());
    return {std::istreambuf_iterator<char>(file),{}};
}
void write(const fs::path& path,const std::string& content) {
    fs::create_directories(path.parent_path());
    std::ofstream file(path,std::ios::binary);
    VERIFY(bool(file<<content));
}
template<class Fn> void rejects(Fn fn,std::source_location loc=std::source_location::current()) {
    try { fn(); }
    catch (const std::exception&) { return; }
    throw std::runtime_error("expected validation failure on line "+std::to_string(loc.line()));
}

void test(const fs::path& root,const fs::path& src) {
    auto legacy=src/"tests"/"v1";
    auto v1=J::parse(bytes(legacy/"library.json"));
    auto prefs=J::parse(bytes(legacy/"settings.json"));
    auto meta=root/"config"/"library.json", settings=root/"settings.json";
    auto macros=root/"config"/"macros";
    auto a=macros/"101.json", b=macros/"102.json", c=macros/"103.json";
    auto chain=root/"config"/"chains"/"1.json";

    Store db;
    db.load(root);
    VERIFY(db.lib["events"].empty() && db.lib["chains"].empty());
    VERIFY(db.settings["ui"]["close"].is_null() && db.settings["ui"]["floating"]==true);
    VERIFY(db.settings["ui"]["auto_record"]==false && db.settings["ui"]["auto_play"]==false);
    VERIFY(db.settings["hotkeys"]["record"].empty() && db.settings["hotkeys"]["play"].empty());

    // Reordered IDs, duplicate names, new opaque metadata and unknown per-object fields.
    auto original=v1;
    std::swap(v1["events"][0],v1["events"][2]);
    v1["events"][0]["name"]=v1["events"][2]["name"];
    v1["events"][0]["run"]["speed"]=1.75;
    v1["events"][0]["extension"]="扩展";
    v1["events"][0]["actions"][0]["readable"]="Enter";
    v1["next_event_id"]=666;
    v1["extra"]=42;
    v1["chains"][0]["steps"].push_back({{"type","event"},{"event_id",555}});
    prefs["hotkeys"]["record"]={2,114};
    prefs["hotkeys"]["finish"]={3,112};
    prefs["hotkeys"]["stop"]={1,116};
    prefs["ui"]["extension"]="扩展";
    std::string v1raw="\xef\xbb\xbf"+v1.dump(3)+"\r\n";
    write(meta,v1raw);
    write(settings,prefs.dump(2));
    write(b,"{}");
    rejects([&]{db.load(root);});
    VERIFY(bytes(meta)==v1raw && bytes(b)=="{}");
    VERIFY(bytes(root/"config"/"library.v1.bak")==v1raw);
    auto stamp=fs::last_write_time(a);
    fs::remove(b);
    db.load(root);
    VERIFY(fs::last_write_time(a)==stamp);
    VERIFY(db.lib==v1 && db.warnings.empty());
    VERIFY(db.settings["hotkeys"]["record"]==J::array({2,114}));
    VERIFY(db.settings["hotkeys"]["play"]==J::array({1,116}));
    VERIFY(!db.settings["hotkeys"].contains("finish"));
    VERIFY(bytes(root/"settings.v1.bak")==prefs.dump(2));
    VERIFY(db.settings["ui"]["extension"]=="扩展");
    VERIFY(!J::parse(bytes(meta)).contains("events"));
    auto saved=db.settings;
    saved["hotkeys"]["record"]=J::array();
    saved["ui"]["close"]="tray";
    saved["ui"]["auto_record"]=true;
    saved["ui"]["auto_play"]=true;
    db.saveSettings(saved);
    db.load(root);
    VERIFY(db.settings==saved);

    // Editing a single file cannot change unrelated files or resolved references.
    auto changed=db.lib;
    changed["events"][2]["name"]="点一下";
    auto metaStamp=fs::last_write_time(meta), chainStamp=fs::last_write_time(chain);
    auto bStamp=fs::last_write_time(b);
    db.saveLibrary(changed);
    VERIFY(fs::last_write_time(meta)==metaStamp && fs::last_write_time(chain)==chainStamp);
    VERIFY(fs::last_write_time(b)==bStamp && J::parse(bytes(a))["name"]=="点一下");
    db.load(root);
    VERIFY(db.lib==changed);
    VERIFY(db.lib["chains"][0]["steps"][0]["event_id"]==101 && db.lib["chains"][0]["steps"][2]["event_id"]==101);
    auto stale=changed;
    stale["events"][2]["name"]="不应写入";
    auto oldA=bytes(a);
    write(a,"external");
    rejects([&]{db.saveLibrary(stale);});
    VERIFY(bytes(a)=="external" && db.lib==changed);
    write(a,oldA);
    write(settings,"{");
    rejects([&]{db.saveSettings(saved);});
    rejects([&]{db.load(root);});
    VERIFY(bytes(settings)=="{");
    write(settings,saved.dump());

    auto other=J::parse(bytes(b));
    other["id"]=902;
    write(b,other.dump());
    db.load(root);
    VERIFY(db.lib["events"].back()["id"]==902 && db.lib["next_event_id"]==903);
    VERIFY(db.lib["chains"][0]["steps"][4]["event_id"]==102);
    changed=db.lib;
    changed["events"].back()["name"]="文件名不变";
    db.saveLibrary(changed);
    VERIFY(!fs::exists(macros/"902.json") && J::parse(bytes(b))["name"]=="文件名不变");
    changed=db.lib;
    changed["events"].erase(changed["events"].begin());
    db.saveLibrary(changed);
    db.load(root);
    VERIFY(!fs::exists(c) && db.lib==changed && bytes(root/"config"/"library.v1.bak")==v1raw);

    fs::remove(meta);
    fs::remove(b);
    write(macros/"copy.bak.json",bytes(a));
    other["id"]=40;
    write(macros/L"拷贝 40.JSON",other.dump());
    db.load(root);
    VERIFY(db.lib["events"].size()==2 && db.lib["events"][0]["id"]==40);
    VERIFY(db.lib["next_event_id"]==556);
    write(macros/"duplicate.json",bytes(a));
    write(macros/"bad.json","{");
    db.load(root);
    VERIFY(db.lib["events"].size()==1 && db.lib["events"][0]["id"]==40);
    VERIFY(db.warnings.find(L"duplicate.json")!=std::wstring::npos);
    VERIFY(db.warnings.find(L"bad.json")!=std::wstring::npos && bytes(a)==oldA);
    changed=db.lib;
    changed["events"].push_back(original["events"][0]);
    rejects([&]{db.saveLibrary(changed);});
    VERIFY(bytes(a)==oldA);

    for (auto bad:{"","{",R"({"format_version":99})"}) {
        write(meta,bad);
        rejects([&]{db.load(root);});
        VERIFY(bytes(meta)==bad);
    }
    // Real V2 fixtures must work without rewriting any document on startup.
    auto copy=root/L"示例 副本";
    fs::copy(src/"examples",copy,fs::copy_options::recursive);
    auto raw=bytes(copy/"settings.json");
    auto metaRaw=bytes(copy/"config"/"library.json");
    db.load(copy);
    VERIFY(db.lib==original);
    VERIFY(bytes(copy/"settings.json")==raw && bytes(copy/"config"/"library.json")==metaRaw);
    VERIFY(db.settings["ui"]["close"].is_null() && db.settings["ui"]["auto_record"]==false);
    auto malformed=db.lib;
    malformed["events"][0]["actions"][1]["duration_us"]=0;
    rejects([&]{db.saveLibrary(malformed);});
    malformed=db.lib;
    malformed["events"][0]["id"]=1.5;
    rejects([&]{db.saveLibrary(malformed);});
    auto p=db.settings;
    p["ui"]["close"]="bad";
    rejects([&]{db.saveSettings(p);});
    VERIFY(bytes(copy/"settings.json")==raw);

    // Force the final metadata replacement to fail after a new document
    // has already been persisted. A retry must not hit an orphaned file.
    auto put=db.lib;
    auto one=put["events"][0];
    one["id"]=104;
    put["events"].push_back(one);
    auto index=copy/"config"/"library.json";
    VERIFY(SetFileAttributesW(index.c_str(),FILE_ATTRIBUTE_READONLY));
    rejects([&]{db.saveLibrary(put);});
    VERIFY(SetFileAttributesW(index.c_str(),FILE_ATTRIBUTE_NORMAL));
    VERIFY(!fs::exists(copy/"config"/"macros"/"104.json"));
    VERIFY(db.lib==original && bytes(index)==metaRaw);
    db.saveLibrary(put);
    VERIFY(db.lib["next_event_id"]==105);
    auto large=db.lib;
    auto& rows=large["events"][3]["actions"];
    rows=J::array();
    for (int t=1;t<=10000;++t) rows.push_back({{"type","wait"},{"duration_us",t}});
    db.saveLibrary(large);
    db.load(copy);
    VERIFY(db.lib==large);
    prefs["hotkeys"]["record"]={1,116};
    write(copy/"settings.json",prefs.dump());
    db.load(copy);
    VERIFY(!db.warnings.empty() && db.settings["hotkeys"]["record"].empty());
    VERIFY(db.settings["hotkeys"]["play"].empty());
}
}


void locations(const fs::path& root,const fs::path& repo){
    auto a=root/"App"/"LocalState", b=root/L"目录 B",c=root/"C";
    fs::create_directories(a);fs::create_directory(b);fs::create_directory(c);
    auto meta=fs::path("config/library.json");
    auto input=repo/"tests"/"v1";
    write(a/meta,bytes(input/"library.json"));
    write(a/"settings.json",bytes(input/"settings.json"));
    Store src;
    Location loc;loc.base=a;loc.packaged=true;
    auto old=loc.probe(a,nullptr);
    VERIFY(old.existing&&!fs::exists(a/"config/macros")&&!fs::exists(a/"settings.v1.bak"));
    loc.open(src);
    auto prefs=src.settings;prefs["keyboard_notice_v1"]=true;prefs["custom"]="sample";src.saveSettings(prefs);
    auto autoFile=fs::path("config/autoclicker.json");
    VERIFY(!fs::exists(a/autoFile)&&src.click==ClickConfig{});
    ClickConfig clicks;clicks.button=4;clicks.vk=VK_XBUTTON1;clicks.block=true;
    clicks.interval=72;clicks.pressedMode=true;
    src.saveClick(clicks);
    auto first=src.snapshot();
    VERIFY(first.contains(autoFile)&&!src.settings.contains("autoclicker"));
    auto broken=root/"broken";Store test;test.load(broken);
    write(broken/autoFile,"invalid");test.load(broken);
    VERIFY(test.click.vk==0&&!test.clickWarning.empty()&&test.lib.contains("events"));
    rejects([&]{test.saveClick(clicks);});VERIFY(bytes(broken/autoFile)=="invalid");
    auto lone=root/"only";write(lone/autoFile,clicks.json().dump());
    rejects([&]{loc.probe(lone,&src);});
    Location interrupted;interrupted.base=root/"interrupted";
    Store original;original.load(interrupted.base);original.saveClick(clicks);
    interrupted.open(original);interrupted.handoff=[](){return false;};
    auto safe=root/"no-restart";fs::create_directory(safe);
    VERIFY(!interrupted.activate(interrupted.probe(safe,&original),&original,true));
    VERIFY(bytes(safe/autoFile)==bytes(interrupted.base/autoFile)&&fs::exists(interrupted.base/meta));
    VERIFY(first.contains("settings.v1.bak")&&first.contains("config/library.v1.bak"));
    VERIFY(loc.probe(a/".",&src).path.empty());
    rejects([&]{loc.probe(a/"config/macros",&src);});
    rejects([&]{loc.probe(a.root_path(),&src);});
    fs::create_directory(a/"private");
    rejects([&]{loc.probe(a/"private",&src);});
    auto target=loc.probe(b,&src);
    VERIFY(target.allowMove&&!target.existing&&target.events==src.lib["events"].size());
    auto partial=root/"partial";
    write(partial/"settings.json","{}");
    rejects([&]{loc.probe(partial,&src);});
    write(partial/meta,"{");
    rejects([&]{loc.probe(partial,&src);});
    VERIFY(bytes(partial/meta)=="{"&&!fs::exists(partial/"config/macros"));
    static int fault;
    loc.checkpoint=[](int i){if(i==fault)throw std::runtime_error("injected failure");};
    for(fault=1;fault<=4;++fault){
        rejects([&]{loc.activate(target,&src,true);});
        VERIFY(fs::is_empty(b)&&src.snapshot()==first&&!fs::exists(a/"data-location.json"));
    }
    static fs::path destination;
    destination=b;
    loc.checkpoint=[](int i){if(i==2)write(destination/"other","external");};
    rejects([&]{loc.activate(target,&src,true);});
    VERIFY(bytes(b/"other")=="external");
    rejects([&]{loc.probe(b,&src);});
    fs::remove(b/"other");
    destination=a;
    loc.checkpoint=[](int i){if(i==4)write(destination/"data-location.json","external");};
    rejects([&]{loc.activate(target,&src,true);});
    VERIFY(fs::is_empty(b)&&src.snapshot()==first&&bytes(a/"data-location.json")=="external");
    fs::remove(a/"data-location.json");
    loc.checkpoint=nullptr;
    VERIFY(loc.activate(target,&src,false));
    Store dest;loc.open(dest);
    VERIFY(dest.snapshot()==first&&dest.settings==prefs&&dest.lib==src.lib);
    VERIFY(dest.click==clicks&&!loc.confirmTrigger);
    ClickConfig newer=clicks;newer.interval=115;dest.saveClick(newer);
    auto lib=dest.lib;
    lib["events"][0]["name"]="modified";
    dest.saveLibrary(lib);
    VERIFY(src.snapshot()==first);
    auto back=loc.probe(a,&dest);
    VERIFY(back.existing&&loc.activate(back,&dest,false));
    loc.open(src);
    VERIFY(!loc.custom&&src.lib!=lib&&loc.noticeRequired);
    VERIFY(src.click==clicks&&loc.confirmTrigger);
    loc.allowTrigger();loc.acknowledged();loc.open(src);VERIFY(!loc.noticeRequired&&!loc.confirmTrigger);
    Location reinstall;reinstall.base=root/"reinstalled";fs::create_directory(reinstall.base);
    Store empty;reinstall.open(empty);
    VERIFY(reinstall.activate(reinstall.probe(b,&empty),&empty,false));
    reinstall.open(dest);
    VERIFY(dest.click==newer&&reinstall.confirmTrigger&&dest.lib==lib&&reinstall.noticeRequired&&dest.settings.contains("keyboard_notice_v1"));
    fs::rename(b,root/"offline");
    rejects([&]{reinstall.open(dest);});
    VERIFY(!fs::exists(b));
    Store foreign;foreign.load(b);
    rejects([&]{reinstall.open(dest);});
    auto pointer=reinstall.base/"data-location.json";
    write(pointer,"bad");
    rejects([&]{reinstall.open(dest);});
    VERIFY(reinstall.activate(reinstall.probe(reinstall.base,nullptr),nullptr,false));
    reinstall.open(empty);
    write(a/"config/notes.txt","keep");
    write(a/"MacroTool.exe","keep");
    VERIFY(loc.activate(loc.probe(c,&src),&src,true));
    VERIFY(!fs::exists(a/meta)&&!fs::exists(a/autoFile)&&fs::exists(c/autoFile)&&bytes(a/"config/notes.txt")=="keep"&&bytes(a/"MacroTool.exe")=="keep");
    loc.open(dest);
    VERIFY(loc.activate(loc.probe(a,&dest),&dest,true));
    loc.open(src);
    VERIFY(fs::is_empty(c)&&!loc.custom&&!fs::exists(a/"data-location.json"));
    loc.checkpoint=[](int i){if(i==5)write(destination/"settings.json","external");};
    destination=a;
    VERIFY(!loc.activate(loc.probe(c,&src),&src,true));
    loc.open(dest);VERIFY(dest.lib==src.lib&&bytes(a/"settings.json")=="external");
    Location locked;locked.base=root/"locked";
    auto held=root/"held";fs::create_directory(held);
    Store lockedStore;lockedStore.load(locked.base);locked.open(lockedStore);
    HANDLE lock=CreateFileW((locked.base/"settings.json").c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    VERIFY(lock!=INVALID_HANDLE_VALUE);
    VERIFY(!locked.activate(locked.probe(held,&lockedStore),&lockedStore,true));
    CloseHandle(lock);locked.open(lockedStore);
    VERIFY(lockedStore.root()==held&&fs::exists(locked.base/"settings.json"));
    auto cross=fs::current_path()/"build"/("location-test-"+std::to_string(GetCurrentProcessId()));
    if(fs::is_directory(cross.parent_path())&&fs::create_directory(cross)){
        loc.checkpoint=nullptr;
        VERIFY(loc.activate(loc.probe(cross,&dest),&dest,true));
        VERIFY(fs::is_empty(c));loc.open(src);VERIFY(src.click==clicks);
        std::cout<<"move "<<c.root_name().string()<<" -> "<<cross.root_name().string()<<"\n";
        VERIFY(loc.activate(loc.probe(c,&src),&src,true));VERIFY(fs::remove(cross));
    }
}

int main() {
    auto src=fs::absolute(fs::path(__FILE__)).parent_path().parent_path();
    if (!fs::exists(src/"tests"/"v1")) src=fs::current_path();
    auto root=fs::temp_directory_path()/(L"MacroTool store 测试 "+std::to_wstring(GetCurrentProcessId()));
    if (!fs::create_directory(root)) return 2;
    try {
        VERIFY(!DataRoot::packaged(APPMODEL_ERROR_NO_PACKAGE,0));
        VERIFY(DataRoot::packaged(ERROR_INSUFFICIENT_BUFFER,42));
        rejects([]{DataRoot::packaged(ERROR_ACCESS_DENIED,0);});
        rejects([]{DataRoot::packaged(ERROR_INSUFFICIENT_BUFFER,0);});
        Store local,portable;
        local.load(root/"LocalState");portable.load(root/"Portable");
        VERIFY(local.root()==root/"LocalState" && portable.root()==root/"Portable");
        auto confirmed=local.settings;confirmed["keyboard_notice_v1"]=true;
        local.saveSettings(confirmed);local.load(local.root());
        VERIFY(local.settings.at("keyboard_notice_v1")==true && !portable.settings.contains("keyboard_notice_v1"));
        test(root,src);
        locations(root/"location",src);
        fs::remove_all(root);
        std::cout<<"Store: V1/V2, discovery, IDs, extensions, backup, external change protection passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr<<e.what()<<"\n";
        fs::remove_all(root);
        return 1;
    }
}

// Copyright (C) 2026 Itsukiii
// SPDX-License-Identifier: GPL-3.0-only
// Shares store.cpp's checked I/O and V1/V2 validators.
#include "location.h"
#include <deque>

namespace {
constexpr auto locator=L"data-location.json";
struct Handle {
    HANDLE h=INVALID_HANDLE_VALUE;
    ~Handle(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
    Handle()=default;
    Handle(const Handle&)=delete;
};
bool beneath(Path p,const Path& root) {
    while(!p.empty()){
        std::error_code ec;
        if(!_wcsicmp(p.c_str(),root.c_str())||fs::equivalent(p,root,ec))return true;
        if(p==p.parent_path())break;
        p=p.parent_path();
    }
    return false;
}
void plain(const Path& p){
    auto a=GetFileAttributesW(p.c_str());
    if(a==INVALID_FILE_ATTRIBUTES){
        auto e=GetLastError();
        require(e==ERROR_FILE_NOT_FOUND||e==ERROR_PATH_NOT_FOUND,name(p)+" 无法访问");
    }else require(!(a&FILE_ATTRIBUTE_REPARSE_POINT),name(p)+" 不支持链接或重解析点");
}
void validateTree(const Path& p){
    require(p.is_absolute() && fs::is_directory(p),name(p)+" 目录不可用");
    for(auto q=p;;q=q.parent_path()){
        plain(q);
        if(q==q.parent_path())break;
    }
    plain(p/"config");
    for(auto& g:groups){
        auto folder=p/"config"/g.folder;
        plain(folder);
        if(fs::exists(folder))
            for(auto& e:fs::directory_iterator(folder))
                if(!_wcsicmp(e.path().extension().c_str(),L".json"))plain(e.path());
    }
}
Path normalizeRoot(Path p){
    require(p.is_absolute() && p.native().find(L'\0')==wstring::npos &&
            !p.native().starts_with(L"\\\\?\\")&&!p.native().starts_with(L"\\\\.\\"),
            "请选择常规绝对路径");
    p=p.lexically_normal();
    if(!p.has_filename())p=p.parent_path();
    validateTree(p);
    require(p!=p.root_path() && p.parent_path()!=p.root_name(),"不能直接使用磁盘根目录");
    for(auto key:{L"SystemRoot",L"ProgramFiles",L"ProgramFiles(x86)"}){
        wchar_t buf[32768];
        DWORD n=GetEnvironmentVariableW(key,buf,ARRAYSIZE(buf));
        if(n&&n<ARRAYSIZE(buf)&&fs::is_directory(buf))
            require(!beneath(p,buf),"不能选择系统或程序安装目录");
    }
    return p;
}
bool emptyData(const Path& p,bool defaults,const Path& stage={}){
    if(!defaults){
        for(auto& e:fs::directory_iterator(p))
            if(e.path()!=stage)return false;
    }
    for(auto file:{"settings.json","settings.v1.bak","config/library.json","config/library.v1.bak","config/autoclicker.json"})
        if(readFile(p/file))return false;
    for(auto& g:groups)
        if(!objects(p/"config"/g.folder).empty())return false;
    return true;
}
void writable(const Path& p){
    Handle file;
    file.h=CreateFileW((p/wide(uuid())).c_str(),GENERIC_WRITE|DELETE,0,nullptr,CREATE_NEW,
                       FILE_FLAG_DELETE_ON_CLOSE|FILE_ATTRIBUTE_TEMPORARY,nullptr);
    require(file.h!=INVALID_HANDLE_VALUE,name(p)+" 无法写入");
}
void writableLibrary(const Path& p){
    writable(p);writable(p/"config");
    for(auto& g:groups)writable(p/"config"/g.folder);
    for(auto file:{"settings.json","config/library.json"})
        require(!(GetFileAttributesW((p/file).c_str())&FILE_ATTRIBUTE_READONLY),name(p/file)+" 只读");
}

// Keep parent directories from being renamed or replaced while checking/deleting children.
struct Pins {
    deque<Handle> handles;
    void pin(Path path){
        auto first=path;
        while(!path.empty() && path!=path.root_path()){
            auto& h=handles.emplace_back().h;
            h=CreateFileW(path.c_str(),0,FILE_SHARE_READ|FILE_SHARE_WRITE,
                          nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_BACKUP_SEMANTICS,nullptr);
            if(h==INVALID_HANDLE_VALUE&&path!=first&&GetLastError()==ERROR_ACCESS_DENIED)break;
            require(h!=INVALID_HANDLE_VALUE,name(path)+" 目录已被占用");
            plain(path);
            path=path.parent_path();
        }
    }
};
bool eraseMatching(const Path& p,const string& bytes){
    Handle f;
    f.h=CreateFileW(p.c_str(),GENERIC_READ|DELETE,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                    FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    BY_HANDLE_FILE_INFORMATION info{};
    if(!GetFileInformationByHandle(f.h,&info)||info.nNumberOfLinks!=1||
       info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT||info.nFileSizeHigh||info.nFileSizeLow!=bytes.size())return false;
    char buffer[16384];
    for(size_t i=0;i<bytes.size();){
        DWORD got=0;
        if(!ReadFile(f.h,buffer,DWORD(min(sizeof buffer,bytes.size()-i)),&got,nullptr)||
           !got||memcmp(buffer,bytes.data()+i,got))return false;
        i+=got;
    }
    FILE_DISPOSITION_INFO remove{TRUE};
    return SetFileInformationByHandle(f.h,FileDispositionInfo,&remove,sizeof remove)!=0;
}
struct Transfer {
    vector<Path> dirs;
    map<Path,const string*> created;
    void directory(const Path& p){
        plain(p);
        if(fs::create_directory(p))dirs.push_back(p);
    }
    void prepare(const Path& p){
        directory(p/"config");
        for(auto& g:groups)directory(p/"config"/g.folder);
    }
    ~Transfer(){
        try{
            for(auto& [path,data]:created){
                Pins guard;guard.pin(path.parent_path());
                eraseMatching(path,*data);
            }
            for(auto i=dirs.rbegin();i!=dirs.rend();++i){
                Pins guard;guard.pin(i->parent_path());plain(*i);
                RemoveDirectoryW(i->c_str());
            }
        }catch(...){/* Never retry uncertain cleanup. */}
    }
};
bool otherChannel(const Path& p){
    for(auto q=p;q!=q.root_path();q=q.parent_path())
        if(!_wcsicmp(q.filename().c_str(),L"LocalState"))return true;
    return fs::exists(p/"MacroTool.exe");
}
}

Location::Choice Location::probe(Path p,const Store* src) const {
    p=normalizeRoot(p);
    if(src&&fs::equivalent(src->root(),p))return {};
    bool defaults=fs::equivalent(p,base);
    if(defaults)p=base;
    if(packaged&&!defaults)require(!beneath(p,base.parent_path()),"请选择应用包私有目录之外的文件夹");
    if(src){
        require(!beneath(p,src->root()/"config"),"不能选择当前 config 内的目录");
        if(fs::exists(p/"config"))require(!beneath(src->root(),p/"config"),"源位于目标数据区内");
    }
    Choice result{p};
    Store found;
    if(!emptyData(p,defaults)){
        require(fs::exists(p/"config/library.json"),"目录非空或缺少库索引。请选择已有库或新建空文件夹。");
        found.inspect(p);
        result.expected=found.snapshot();
        result.existing=true;
        src=&found;
    }else if(src){
        result.allowMove=fs::equivalent(src->root(),base)||!otherChannel(src->root());
    }else require(defaults,"恢复时请选择含有完整数据的目录");
    if(src){
        result.events=src->lib.at("events").size();
        result.chains=src->lib.at("chains").size();
    }
    return result;
}

void Location::open(Store& store){
    previous.reset();
    previous=readFile(base/locator);
    custom=noticeRequired=confirmTrigger=false;
    if(!previous){validateTree(base);store.load(base);return;}
    J ref=J::parse(*previous);
    require(ref.at("version")==1,"定位文件版本无效");
    auto path=ref.at("path").is_null()?base:normalizeRoot(wide(ref.at("path").get<string>()));
    validateTree(path);
    custom=!fs::equivalent(path,base);
    require(!packaged||!custom||!beneath(path,base.parent_path()),"不能使用包内自选目录");
    Store inspect;
    inspect.inspect(path);
    require(inspect.lib.at("library_id")==ref.at("library_id"),name(path)+" 已被其他库替换");
    writable(path);
    store.load(path);
    require(store.lib.at("library_id")==ref.at("library_id")&&store.warnings.empty(),"库在启动时发生变化");
    writableLibrary(path);
    confirmTrigger=ref.value("confirm_trigger",false);
    noticeRequired=ref.value("notice_required",false);
}

void Location::acknowledged(){
    if(!noticeRequired)return;
    J ref=J::parse(previous.value());
    ref.erase("notice_required");
    Bytes next=(custom||confirmTrigger)?Bytes(encode(ref)):Bytes{};
    writeFile(base/locator,previous,next);
    previous=next;
    noticeRequired=false;
}

void Location::allowTrigger(){
    if(!confirmTrigger)return;
    J ref=J::parse(previous.value());
    ref.erase("confirm_trigger");
    Bytes next=(custom||noticeRequired)?Bytes(encode(ref)):Bytes{};
    writeFile(base/locator,previous,next);
    previous=next;confirmTrigger=false;
}

bool Location::activate(const Choice& choice,const Store* src,bool moveSource){
    const auto& dest=choice.path;
    auto verify=[&]{
        auto latest=probe(dest,src);
        require(latest.path==dest&&latest.existing==choice.existing&&latest.expected==choice.expected&&
                (!moveSource||latest.allowMove),"目标已变化，请重新选择");
        check(base/locator,previous);
    };
    require(!dest.empty()&&(!moveSource||src),"目录无效");
    Pins guard;
    guard.pin(base);guard.pin(dest);
    verify();
    writable(base);writable(dest);
    const bool defaults=fs::equivalent(dest,base);
    const bool copying=src&&!choice.existing;
    Store::Snapshot bytes;
    Transfer installed,staged;
    Store active;
    if(copying){
        validateTree(src->root());
        Store fresh;
        fresh.inspect(src->root());
        bytes=src->snapshot();
        require(src->warnings.empty()&&fresh.snapshot()==bytes,"原库有异常或外部变更，请先检查文件");
        Path stage=dest/wide(uuid());
        require(fs::create_directory(stage),"无法创建迁移临时目录");
        staged.dirs.push_back(stage);
        staged.prepare(stage);
        for(auto& [file,data]:bytes){
            writeFile(stage/file,{},data);
            staged.created.emplace(stage/file,&data);
#ifdef LOCATION_TEST
            if(checkpoint)checkpoint(1);
#endif
        }
        Store checked;
        checked.inspect(stage);
        require(checked.snapshot()==bytes&&checked.lib==src->lib,"临时副本校验失败");
#ifdef LOCATION_TEST
        if(checkpoint)checkpoint(2);
#endif
        validateTree(dest);
        require(emptyData(dest,defaults,stage),"目标已变化，未覆盖文件");
        installed.prepare(dest);
        Pins folders;
        for(auto& g:groups){
            folders.pin(dest/"config"/g.folder);
            folders.pin(stage/"config"/g.folder);
        }
        for(auto& [file,data]:bytes){
            require(MoveFileExW((stage/file).c_str(),(dest/file).c_str(),MOVEFILE_WRITE_THROUGH)!=0,
                    name(dest/file)+" 提交失败，未覆盖文件");
            installed.created.emplace(dest/file,&data);
            staged.created.erase(stage/file);
        }
        Store finalCheck;
        finalCheck.inspect(dest);
        require(finalCheck.snapshot()==bytes,"副本校验失败");
    }
#ifdef LOCATION_TEST
    if(checkpoint)checkpoint(3);
#endif
    validateTree(dest);
    if(!copying)verify();
    active.load(dest);
    writableLibrary(dest);
    if(choice.existing)require(active.warnings.empty()&&active.lib.at("library_id")==J::parse(choice.expected.at("config/library.json")).at("library_id"),"目标库已经变化");
    if(copying)require(active.snapshot()==bytes&&active.lib==src->lib&&active.warnings.empty(),"新库加载结果不一致");
    J ref={{"version",1},{"path",name(dest)},{"library_id",active.lib.at("library_id")}};
    if(defaults)ref["path"]=nullptr;
    if(choice.existing||(copying&&noticeRequired))ref["notice_required"]=true;
    if((choice.existing||confirmTrigger)&&active.click.vk)ref["confirm_trigger"]=true;
    Bytes next;
    if(!defaults||ref.contains("notice_required")||ref.contains("confirm_trigger"))next=encode(ref);
#ifdef LOCATION_TEST
    if(checkpoint)checkpoint(4);
#endif
    if(copying){
        Store sourceNow,destNow;
        validateTree(src->root());validateTree(dest);
        sourceNow.inspect(src->root());destNow.inspect(dest);
        require(sourceNow.snapshot()==bytes&&destNow.snapshot()==bytes,"迁移期间库文件发生变化，已停止切换");
    }
    if(next||previous)writeFile(base/locator,previous,next);
    installed.created.clear();installed.dirs.clear();
    if(handoff&&!handoff())return !moveSource;
    if(!moveSource)return true;

    // Point of no return. Nothing below can roll back activation or schedule a later deletion.
    try{
#ifdef LOCATION_TEST
        if(checkpoint)checkpoint(5);
#endif
        auto old=src->root();
        guard.pin(old);
        {
            Pins folders;
            for(auto& g:groups){
                folders.pin(old/"config"/g.folder);
                folders.pin(dest/"config"/g.folder);
            }
            // Deny concurrent writes, replacement and unlinking of verified destination files.
            deque<Handle> protectedFiles;
            for(auto& [file,data]:bytes){
                auto& h=protectedFiles.emplace_back().h;
                h=CreateFileW((dest/file).c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                              FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
                if(h==INVALID_HANDLE_VALUE)return false;
            }
            Store again;
            again.inspect(old);
            Store finalTarget;finalTarget.inspect(dest);
            if(finalTarget.snapshot()!=bytes||again.snapshot()!=bytes||active.snapshot()!=bytes||readFile(base/locator)!=next)return false;
            for(auto& [file,data]:bytes)
                if(!eraseMatching(old/file,data))return false;
        }
        for(auto& g:groups)RemoveDirectoryW((old/"config"/g.folder).c_str());
        RemoveDirectoryW((old/"config").c_str());
        return true;
    }catch(...){return false;}
}

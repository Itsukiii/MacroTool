// Instrument only a disposable Release copy.
const fs=require('fs'),exec=require('child_process').execFileSync;
const extra=process.argv[2]==='extra';
const old=process.argv[2]==='before', dir='build/'+(old?'before':extra?'extra':'after')+'5';
fs.mkdirSync(dir+'/native',{recursive:true});
const put=(f,s)=>fs.writeFileSync(dir+'/'+f,s);
const read=f=>fs.readFileSync(f,'utf8');
const get=f=>(old?exec('git',['show','3f541d6:'+f],{encoding:'utf8'}):read(f)).replaceAll('\r\n','\n');
for(const name of ['LICENSE','NOTICE.txt'])put(name,read(name));
fs.mkdirSync(dir+'/assets',{recursive:true});
for(const name of ['MacroTool.ico','itsuki-dark.png',...(old?['MacroTool.png']:[])])
 put('assets/'+name,old?exec('git',['show','3f541d6:assets/'+name]):fs.readFileSync('assets/'+name));
put('CMakeLists.txt',get('CMakeLists.txt').split('include(CTest)')[0].replace('native third_party','native ../../third_party'));
for(const f of fs.readdirSync('native')){
 if(f.endsWith('_test.cpp')||old&&['geometry.h','data_root.cpp','data_root.h'].includes(f))continue;
 let s=get('native/'+f);
 if(f==='app.rc.in')s=s.replaceAll('@CMAKE_SOURCE_DIR@/third_party/','@CMAKE_SOURCE_DIR@/../../third_party/');
 if(f==='main.cpp')s=s.replace('struct App:Canvas','void benchAim(std::ofstream&);static double ms5(){return chrono::duration<double,milli>(Clock::now().time_since_epoch()).count();}static double zero5;static vector<pair<double,float>> frames5;\nstruct App:Canvas').replace('if(!painted){','if(zero5)frames5.emplace_back(ms5()-zero5,'+(old?'group?f:1-f':'slidePosition')+');if(!painted){')
 .replace('if(!issues.empty()||!store.warnings.empty())warn(issues+store.warnings);',read('tools/tabs.inc').replace('// reset fixture',old?'':'times.clear();eventMap.clear();parked=nullptr;'));
 if(f==='dialogs.cpp'){
 s=(old?'#define OLD_AIM\n':'')+'#include <tlhelp32.h>\n#include <chrono>\n#include <fstream>\n#include <psapi.h>\n'+s;
 s=s.replace('struct Overlay {','static double now5(){return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();}static double begin5,shade5,ring5,cost5,draw5;\nstruct Overlay {');
 if(old)s=s.replace('UINT dpi=GetDpiForWindow(shade)','auto clock5=now5();UINT dpi=GetDpiForWindow(shade)').replace('if(!SetWindowRgn(shade','cost5=now5()-clock5;if(!SetWindowRgn(shade').replace('HRGN outline=', 'clock5=now5(); HRGN outline=').replace('if(!SetWindowRgn(ring','cost5+=now5()-clock5;if(!SetWindowRgn(ring').replace('auto dc=BeginPaint(wnd','auto paint5=now5();auto dc=BeginPaint(wnd').replace('EndPaint(wnd,&ps); return 0;', 'EndPaint(wnd,&ps);draw5+=now5()-paint5;if(wnd==self->shade&&!shade5)shade5=now5()-begin5;if(wnd==self->ring&&!ring5)ring5=now5()-begin5; return 0;');
 if(!old)s=s.replace('if(!UpdateLayeredWindowIndirect','auto submit5=now5();if(!UpdateLayeredWindowIndirect').replace('monitor=screen;previous=area;', 'draw5+=now5()-submit5;if(!monitor)shade5=ring5=now5()-begin5;monitor=screen;previous=area;');
 s+=read('tools/aim.inc').replace('INPUT_LAYER',old?'o.shield':'o.wnd');
 }
 if(extra&&f==='dialogs.cpp')s=s.replace('L"STATIC",L"",WS_POPUP|WS_VISIBLE','L"BUTTON",L"",WS_POPUP|WS_VISIBLE').split('    auto test=GetEnvironmentVariableW(L"ONLY_AIM"')[0]+read('tools/extra-aim.inc');
 if(extra&&f==='main.cpp')s=s.replace(/            for\(int i=0;i<20;[\s\S]*?        return 0;/,'        }\n'+read('tools/extra-tabs.inc'));
 put('native/'+f,s);
}
put('fixture.json',JSON.stringify({events:[JSON.parse(read('examples/config/macros/101.json'))],chains:[JSON.parse(read('examples/config/chains/1.json'))],next_event_id:102,next_chain_id:2}));

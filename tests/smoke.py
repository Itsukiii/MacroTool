"""Release test: post messages only to the newly created test process, no desktop injection."""
import ctypes as C
from ctypes import wintypes as W
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time
import zipfile

u = C.windll.user32
u.SetProcessDpiAwarenessContext(C.c_void_p(-4))
root = Path(__file__).resolve().parents[1]


def windows(pid):
    found = {}
    @C.WINFUNCTYPE(W.BOOL,W.HWND,W.LPARAM)
    def visit(hwnd, data):
        p=W.DWORD()
        u.GetWindowThreadProcessId(hwnd,C.byref(p))
        if p.value == pid and u.IsWindowVisible(hwnd):
            buf=C.create_unicode_buffer(512)
            u.GetWindowTextW(hwnd,buf,512)
            r=W.RECT()
            u.GetClientRect(hwnd,C.byref(r))
            found[hwnd]=(buf.value,r.right,r.bottom)
        return True
    u.EnumWindows(visit,0)
    return found


def wait_for(fn,seconds=10):
    end=time.monotonic()+seconds
    while time.monotonic()<end:
        value=fn()
        if value:
            return value
        time.sleep(.05)
    raise AssertionError("timeout")


def launch(folder,first):
    env={k:v for k,v in os.environ.items() if not k.startswith(("PYTHON","QT_","VIRTUAL_ENV"))}
    env["PATH"]=os.environ["SystemRoot"]+"\\System32"
    p=subprocess.Popen([folder/"MacroTool.exe"],cwd=folder.parent,env=env)
    try:
        def main():
            assert p.poll() is None,p.returncode
            return next((h for h,(title,w,hgt) in windows(p.pid).items() if title=="MacroTool" and w>=700),None)
        hwnd=wait_for(main)
        time.sleep(.8)
        title,w,height=windows(p.pid)[hwnd]
        print("started",title,w,height)
        def click(rx,y):
            pos = int(w*rx) | (round(y*u.GetDpiForWindow(hwnd)/96)<<16)
            for msg,buttons in ((512,0),(513,1),(514,0)):
                assert u.PostMessageW(hwnd,msg,buttons,pos)
        if first is True:
            assert not json.loads((folder/"config/library.json").read_text("utf8"))["events_order"]
            assert not any(json.loads((folder/"settings.json").read_text("utf8"))["hotkeys"].values())
            click(.64,115)
            wait_for(lambda:len(windows(p.pid))>1,3)
            print("record bar",windows(p.pid))
            click(.64,115)
            wait_for(lambda:len(windows(p.pid))==1,3)
            print("record stopped")
            click(.64,115)
            wait_for(lambda:len(windows(p.pid))>1,3)
            click(.64,115)
            wait_for(lambda:len(windows(p.pid))==1,3)
            print("second recording stopped")
        elif first is False:
            prefs=json.loads((folder/"settings.json").read_text("utf8"))
            assert prefs["ui"]["library_id"]=="pulse-demo-01"
            assert prefs["ui"]["events"] is None
            assert not u.RegisterHotKey(None,401,7,132)
        else:
            # Third launch uses a wait-only library. No input is ever sent.
            click(.4,715)
            wait_for(lambda:len(windows(p.pid))>1,3)
            click(.4,715)
            wait_for(lambda:len(windows(p.pid))==1,3)
            print("restored chain started and cancelled")
        assert u.PostMessageW(hwnd,16,0,0)
        assert p.wait(8)==0
        assert not windows(p.pid)
        assert not (folder.parent/"settings.json").exists()
        print("clean exit")
    except Exception:
        print("remaining",windows(p.pid))
        raise
    finally:
        if p.poll() is None:
            p.terminate()
            p.wait()


with tempfile.TemporaryDirectory(prefix="MacroTool 临时 验收 ") as tmp:
    folder=Path(tmp)/"MacroTool"
    with zipfile.ZipFile(root/"dist/MacroTool-win-x64.zip") as z:
        assert not any(n.endswith(("library.json","settings.json")) for n in z.namelist())
        assert not any(n.endswith((".bak",".py",".pyc")) or "/tests/" in n for n in z.namelist())
        for ext in ("ico","png"):
            asset="assets/MacroTool."+ext
            assert z.read("MacroTool/_internal/"+asset)==(root/asset).read_bytes()
        z.extractall(tmp)
    launch(folder,True)
    shutil.copyfile(root/"tests/v1/library.json",folder/"config/library.json")
    prefs=folder/"settings.json"
    d=json.loads((root/"tests/v1/settings.json").read_bytes())
    d["ui"]["library_id"]="old"
    d["hotkeys"]["stop"]=[7,132]
    d["ui"]["events"]=101
    prefs.write_text(json.dumps(d),"utf8")
    launch(folder,False)
    assert u.RegisterHotKey(None,401,7,132)
    u.UnregisterHotKey(None,401)
    print("released hotkey")
    assert (folder/"config/library.v1.bak").read_bytes()==(root/"tests/v1/library.json").read_bytes()
    assert (folder/"settings.v1.bak").exists()
    assert json.loads(prefs.read_bytes())["hotkeys"]==dict(play=[7,132],record=[])
    path=folder/"config/macros/101.json"
    e=json.loads(path.read_bytes())
    e["actions"]=[dict(type="wait",duration_us=60000000)]
    path.write_text(json.dumps(e),"utf8")
    # Keep every test target input-free even if the test takes longer than expected.
    for uid in (102,103):
        other=path.with_name(str(uid)+".json")
        item=json.loads(other.read_bytes())
        item["actions"]=[dict(type="wait",duration_us=1000)]
        other.write_text(json.dumps(item),"utf8")
    d=json.loads(prefs.read_text("utf8"))
    d["ui"].update(page="chains",chains=1)
    prefs.write_text(json.dumps(d),"utf8")
    launch(folder,None)


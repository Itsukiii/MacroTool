"""Win32 desktop API. Hook callbacks live on a dedicated thread."""
import ctypes as C
from ctypes import wintypes as W
import os
import threading

u = C.WinDLL("user32", use_last_error=True)
k = C.WinDLL("kernel32", use_last_error=True)
timer = C.WinDLL("winmm")
ptr, size, signed = C.c_void_p, C.c_size_t, C.c_ssize_t


def api(name, ret, *args):
    fn = getattr(u, name)
    fn.argtypes, fn.restype = args, ret
    return fn


api("WindowFromPoint", ptr, W.POINT)
api("GetWindowThreadProcessId", W.DWORD, ptr, ptr)
api("GetForegroundWindow", ptr)
api("SetWindowsHookExW", ptr, C.c_int, ptr, ptr, W.DWORD)
api("CallNextHookEx", signed, ptr, C.c_int, size, signed)
api("UnhookWindowsHookEx", W.BOOL, ptr)
api("GetAsyncKeyState", C.c_short, C.c_int)
api("RegisterHotKey", W.BOOL, ptr, C.c_int, W.UINT, W.UINT)
api("UnregisterHotKey", W.BOOL, ptr, C.c_int)
k.GetModuleHandleW.restype = ptr


def dpi():
    u.SetProcessDpiAwarenessContext(ptr(-4))


def run_timed(player):
    # Limit the timer resolution request to the lifetime of this task.
    fine = timer.timeBeginPeriod(1) == 0
    try:
        player.run()
    finally:
        if fine:
            timer.timeEndPeriod(1)


def screens():
    boxes = []

    @C.WINFUNCTYPE(W.BOOL, ptr, ptr, C.POINTER(W.RECT), signed)
    def collect(monitor, dc, rect, data):
        r = rect.contents
        boxes.append((r.left, r.top, r.right, r.bottom))
        return True
    if not u.EnumDisplayMonitors(None, None, collect, 0):
        raise C.WinError(C.get_last_error())
    return boxes


def cursor():
    p = W.POINT()
    if not u.GetCursorPos(C.byref(p)):
        raise C.WinError(C.get_last_error())
    return p.x, p.y


def own(hwnd):
    pid = W.DWORD()
    if hwnd:
        u.GetWindowThreadProcessId(hwnd, C.byref(pid))
    return pid.value == os.getpid()


def key_name(a):
    vk = a["vk"]
    special = {160:"左 Shift",161:"右 Shift",162:"左 Ctrl",163:"右 Ctrl",164:"左 Alt",165:"右 Alt",
               91:"左 Win",92:"右 Win",19:"Pause",44:"Print Screen"}
    if vk in special:
        return special[vk]
    scan = a["scan"] or u.MapVirtualKeyW(vk, 0)
    buf = C.create_unicode_buffer(128)
    u.GetKeyNameTextW(((scan & 255)<<16) | (int(a["extended"])<<24), buf, 128)
    return buf.value or f"VK {vk}"


class Mouse(C.Structure):
    _fields_ = [("x", W.LONG), ("y", W.LONG), ("data", W.DWORD), ("flags", W.DWORD),
                ("time", W.DWORD), ("extra", size)]


class Key(C.Structure):
    _fields_ = [("vk", W.WORD), ("scan", W.WORD), ("flags", W.DWORD), ("time", W.DWORD), ("extra", size)]


class Payload(C.Union):
    _fields_ = [("mouse", Mouse), ("key", Key)]


class Input(C.Structure):
    _fields_ = [("kind", W.DWORD), ("data", Payload)]


TAG = 0x504D4143
BUTTONS = {"left": (1, 2), "right": (2, 8), "middle": (4, 32), "x1": (5, 128), "x2": (6, 128)}


def inject(data):
    inp = Input(1, Payload(key=data)) if isinstance(data, Key) else Input(0, Payload(mouse=data))
    if u.SendInput(1, C.byref(inp), C.sizeof(inp)) != 1:
        raise OSError(f"SendInput 失败 ({C.get_last_error()})，请检查桌面及目标窗口权限")


class Sink:
    def pressed(self, a):
        vk = a["vk"] if "vk" in a else BUTTONS[a["button"]][0]
        return u.GetAsyncKeyState(vk) < 0

    def send(self, a, cleanup=False):
        t = a["type"]
        if t.startswith("key"):
            scan = a["scan"] if a["vk"] not in (19, 44) else 0
            flags = int(a["extended"]) | (2 if t == "key_up" else 0) | (8 if scan else 0)
            inject(Key(0 if scan else a["vk"], scan, flags, 0, TAG))
            return
        if not cleanup:
            x, y = a["x"], a["y"]
            if not u.SetCursorPos(x, y) or cursor() != (x, y):
                raise OSError("无法抵达指定坐标，请检查屏幕布局或光标限制")
            if t == "move":
                return
            if own(u.WindowFromPoint(W.POINT(x, y))):
                raise OSError("目标被 MacroTool 遮挡，请移动窗口或用倒计时最小化")
        if t == "wheel":
            flag, data = (4096 if a["horizontal"] else 2048), a["delta"]
        else:
            b = a["button"]
            flag = BUTTONS[b][1] << int(t == "up")
            data = {"x1":1,"x2":2}.get(b, 0)
        inject(Mouse(0, 0, data, flag, 0, TAG))

    def release(self, a):
        self.send(dict(a, type="up" if a["type"] == "down" else "key_up"), True)


class KeyboardHook(C.Structure):
    _fields_ = [("vk", W.DWORD), ("scan", W.DWORD), ("flags", W.DWORD),
                ("time", W.DWORD), ("extra", size)]


MODIFIERS = {160:4,161:4,162:2,163:2,164:1,165:1,91:8,92:8,16:4,17:2,18:1}
HOOK = C.WINFUNCTYPE(signed, C.c_int, size, signed)


class Hooks(threading.Thread):
    def __init__(self, command, previous=None):
        super().__init__(daemon=True)
        self.command = command
        self.ready = threading.Event()
        self.error = None
        self.recording = self.cancel = None
        self.bindings = {}
        self.muted = False
        self.keys, self.block, self.ignored = set(), set(), set()

        if previous:
            self.bindings = previous.bindings
            self.keys.update(previous.keys)
            self.block.update(previous.block)
        self.start()
        if not self.ready.wait(5):
            raise RuntimeError("输入线程启动超时")
        if self.error:
            raise self.error

    def keyboard(self, msg, data):
        rec = self.recording
        if not (self.bindings or self.block or self.keys or rec):
            return False
        a = KeyboardHook.from_address(data)
        if a.flags & 16 or a.extra == TAG:
            return False
        vk, up = a.vk, bool(a.flags & 128)
        repeat = vk in self.keys
        if up:
            self.keys.discard(vk)
        elif vk in MODIFIERS or any(vk == v for m,v in self.bindings):
            self.keys.add(vk)
        if vk in self.block:
            if up:
                self.block.discard(vk)
            return True
        mods = 0
        for key in self.keys:
            mods |= MODIFIERS.get(key, 0)
        cmd = self.bindings.get((mods, vk))
        if cmd and not self.muted and not up and not repeat:
            self.block.add(vk)
            if rec:
                rec.put({"type":"control"})
                if cmd == "record" and not rec.closed:
                    rec.closed = True
                    self.command("finish")
            elif self.cancel:
                if cmd == "play":
                    self.cancel.set()
            else:
                self.command(cmd)
            return True
        if rec and rec.capture["keyboard"] and 0 < vk < 255:
            rec.put(dict(type="key_up" if up else "key_down", vk=vk, scan=a.scan,
                         extended=bool(a.flags & 1)))
        return False

    def mouse(self, msg, data):
        a = Mouse.from_address(data)
        if a.flags & 1 or a.extra == TAG:
            return False
        rec = self.recording
        if not rec:
            return False
        if msg == 512 and not rec.capture["move"]:
            return False
        x, y = a.x, a.y
        internal = own(u.WindowFromPoint(W.POINT(x,y)))
        if msg == 512:
            if not internal or rec.held:
                rec.put(dict(type="move", x=x, y=y))
        elif msg in (522, 526):
            delta = C.c_short(a.data >> 16).value
            if not internal and rec.capture["wheel"] and delta:
                rec.put(dict(type="wheel", x=x, y=y, horizontal=msg==526, delta=delta))
        elif rec.capture["buttons"]:
            button = {513:"left",514:"left",516:"right",517:"right",519:"middle",520:"middle",
                      523:"x1" if a.data>>16 == 1 else "x2",524:"x1" if a.data>>16 == 1 else "x2"}.get(msg)
            if button:
                down = msg in (513,516,519,523)
                if down and internal:
                    self.ignored.add(button)
                if button in self.ignored:
                    if not down:
                        self.ignored.discard(button)
                    return False
                if not internal or button in rec.held:
                    (rec.held.add if down else rec.held.discard)(button)
                    rec.put(dict(type="down" if down else "up", button=button, x=x, y=y))
        return False

    def callback(self, fn):
        @HOOK
        def dispatch(code, msg, data):
            if code == 0:
                try:
                    if fn(msg, data):
                        return 1
                except Exception:
                    if self.cancel:
                        self.cancel.set()
                    if self.recording:
                        self.recording.fail("输入监听出现异常，请核对末尾动作")
            return u.CallNextHookEx(None, code, msg, data)
        return dispatch

    def run(self):
        hooks = []
        try:
            self.tid = k.GetCurrentThreadId()
            callbacks = [self.callback(self.keyboard), self.callback(self.mouse)]
            for code, cb in enumerate(callbacks, 13):
                handle = u.SetWindowsHookExW(code, cb, k.GetModuleHandleW(None), 0)
                if not handle:
                    raise C.WinError(C.get_last_error())
                hooks.append(handle)
            msg = W.MSG()
            u.PeekMessageW(C.byref(msg),None,0,0,0)
            self.ready.set()
            while u.GetMessageW(C.byref(msg), None, 0, 0) > 0:
                u.DispatchMessageW(C.byref(msg))
        except Exception as e:
            self.error = e
        finally:
            for h in hooks:
                u.UnhookWindowsHookEx(h)
            self.ready.set()

    def close(self):
        if self.is_alive():
            u.PostThreadMessageW(self.tid, 18, 0, 0)
            self.join()


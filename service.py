"""Session boundary between Qt, the hook thread and the playback worker."""
from copy import deepcopy
import queue
import threading
import time

from PySide6.QtCore import QObject, Signal
import core
import win
from storage import Document, Library, validate


class Recording:
    def __init__(self, capture, notify, initial=()):
        self.capture = capture.copy()
        self.notify = notify
        self.q = queue.SimpleQueue()
        self.held = set()
        self.pending = []
        self.ignore = set(initial)
        self.previous = None
        self.error = ""
        self.closed = False
        self.lock = threading.Lock()
        self.sequence = 0

    def fail(self, message):
        if not self.error:
            self.error = message
            self.notify("finish")

    def put(self, a):
        with self.lock:
            if self.closed or self.error:
                return
            if self.q.qsize() >= 100000:
                self.fail("输入过载，已停止接收，请检查最后的按键是否配对")
                return
            self.sequence += 1
            self.q.put((time.perf_counter_ns(), self.sequence, a))

    def drain(self, final=False):
        if final:
            with self.lock:
                self.closed = True
        out = []

        def emit(ns, seq, a):
            if self.previous is not None:
                delta = ns//1000-self.previous//1000
                if delta:
                    out.append(dict(type="wait", duration_us=delta))
            out.append(a)
            self.previous = ns

        for _ in range(self.q.qsize()):
            packet = self.q.get()
            a = packet[2]
            t, vk = a["type"], a.get("vk")
            if vk in self.ignore:
                if t == "key_up":
                    self.ignore.remove(vk)
                continue
            if t == "control":
                for p in self.pending:
                    if p[2]["type"] == "key_down":
                        self.ignore.add(p[2]["vk"])
                    else:
                        emit(*p)
                self.pending.clear()
                continue
            if (vk in win.MODIFIERS and t == "key_down") or (self.pending and t == "move"):
                self.pending.append(packet)
                continue
            for p in self.pending:
                emit(*p)
            self.pending.clear()
            emit(*packet)
        if final:
            for p in self.pending:
                emit(*p)
            self.pending.clear()
        return out


def combo_name(pair):
    mods, vk = pair
    return "+".join([s for i,s in enumerate(("Alt","Ctrl","Shift","Win")) if mods & (1<<i)]
                    + [win.key_name(dict(vk=vk, scan=0, extended=False))])


class Service(QObject):
    hotkey = Signal(str)

    def __init__(self, root):
        super().__init__()
        self.paths = [str(root/"config"/"library.json"), str(root/"settings.json")]
        self.library, self.prefs = Library(self.paths[0]), Document(self.paths[1], True)
        errors = []
        for name, doc in (("lib", self.library), ("settings", self.prefs)):
            try:
                setattr(self, name, doc.load())
            except Exception as e:
                errors.append(str(e))
        if errors:
            raise ValueError("\n".join(errors))
        self.worker = self.player = self.rec = None
        self.warning = self.conflicts = ""
        self.hooks = win.Hooks(self.hotkey.emit)
        self.registered = {}
        self.restore()

    def save_library(self, new_dict):
        self.library.save(new_dict)
        self.lib = new_dict

    def save_settings(self):
        self.prefs.save(self.settings)

    def unregister(self):
        for i in self.registered:
            win.u.UnregisterHotKey(None, i)
        self.registered.clear()

    def register(self, keys):
        self.unregister()
        active, errors = {}, []
        for i, (name, pair) in enumerate(keys.items(), 1050):
            if pair:
                mods, vk = pair
                if win.u.RegisterHotKey(None, i, mods | 0x4000, vk):
                    active[tuple(pair)] = name
                    self.registered[i] = name
                else:
                    errors.append(combo_name(pair)+" 已被占用或受系统限制")
        self.hooks.bindings = active
        self.conflicts = "\n".join(errors)

    def restore(self):
        self.register(self.settings["hotkeys"])

    def bind(self, keys, floating=None):
        used = set()
        for pair in keys.values():
            if pair and tuple(pair) in used:
                raise ValueError(combo_name(pair)+" 重复，请选择其他组合")
            if pair:
                used.add(tuple(pair))
        new = dict(self.settings, hotkeys=keys)
        if floating is not None:
            new["ui"] = dict(self.settings["ui"],floating=floating)
        validate(new, True)
        try:
            self.register(keys)
            if self.conflicts:
                raise ValueError(self.conflicts)
            self.prefs.save(new)
            self.settings["hotkeys"] = keys
            self.settings["ui"].update(new["ui"])
        except Exception:
            self.restore()
            raise

    def mute(self, value):
        self.hooks.muted = value
        if value:
            self.unregister()
        elif not self.worker:
            self.restore()

    def record(self):
        if self.rec or self.worker:
            raise ValueError("已有任务进行中")
        if not any(self.settings["capture"].values()):
            raise ValueError("请先选择至少一项捕获设置")
        self.warning = ""
        # Windows can silently remove a timed-out low-level hook. Start each
        # session with a freshly installed pair and an independent queue.
        old = self.hooks
        old.close()
        self.hooks = win.Hooks(self.hotkey.emit, old)
        self.rec = Recording(self.settings["capture"], self.hotkey.emit, self.hooks.keys.copy())
        self.hooks.recording = self.rec

    def drain(self):
        if not self.hooks.is_alive():
            self.rec.fail("输入监听线程已退出，请重新开始录制")
        return self.rec.drain()

    def end_record(self):
        self.hooks.recording = None
        rec, self.rec = self.rec, None
        self.warning = rec.error
        return rec.drain(True)

    def events(self):
        return {e["id"]:e for e in self.lib["events"]}

    def check(self, item):
        return core.check(item, self.events(), win.screens())

    def play(self, item):
        if self.rec or self.worker:
            raise ValueError("已有任务进行中")
        snapshot = deepcopy(item)
        events = self.events()
        refs = {s["event_id"] for s in snapshot.get("steps", []) if s["type"] == "event"}
        events = {i:deepcopy(events[i]) for i in refs if i in events}
        core.check(snapshot, events, win.screens())
        self.player = core.Player(snapshot, events, win.Sink())
        self.hooks.cancel = self.player.cancel
        # Avoid system interception of a macro's own shortcuts. Physical keys
        # continue to be handled by the low level hook during playback.
        self.unregister()
        self.worker = threading.Thread(target=win.run_timed, args=(self.player,))
        try:
            self.worker.start()
        except Exception:
            self.worker = self.hooks.cancel = None
            self.restore()
            raise

    def stop(self):
        if self.worker:
            self.player.cancel.set()

    def progress(self):
        p = self.player
        if self.worker and self.worker.is_alive():
            return True, p.progress(), p.row, ""
        if self.worker:
            self.worker.join()
            self.worker = self.hooks.cancel = None
            self.restore()
        return False, p.status, p.row, p.error

    def shutdown(self):
        self.stop()
        if self.worker:
            self.worker.join()
            self.worker = None
        if self.rec:
            self.end_record()
        self.unregister()
        self.hooks.close()


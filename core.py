"""Deterministic event and chain playback, independent of Qt and Win32."""
import random
import threading
import time
from storage import run_defaults, validate_run, validate_action


def identity(a):
    if a["type"] in ("down", "up"):
        return a["button"]
    if a["type"] in ("key_down", "key_up"):
        return (a["vk"], a["scan"], a["extended"])


def visible(a, screens):
    return any(l <= a["x"] < r and t <= a["y"] < b for l, t, r, b in screens)


def check(item, events, screens):
    run = item["run"]
    validate_run(run, "运行设置")
    missing, duration = [], 0
    chain = "steps" in item
    steps = item["steps"] if chain else [{"type": "event"}]
    if not any(s["type"] == "event" for s in steps):
        raise ValueError("请至少添加一个事件")
    for i, step in enumerate(steps, 1):
        if step["type"] == "pause":
            if step["duration_ms"] <= 0:
                raise ValueError(f"第 {i} 步暂停必须大于 0")
            duration += step["duration_ms"]
            continue
        event = events.get(step["event_id"]) if chain else item
        if event is None:
            missing.append(f"第 {i} 步 · 找不到事件 ID {step['event_id']}")
            continue
        prefix = (f"第 {i} 步 " if chain else "") + f"事件「{event['name']}」"
        if not event["actions"]:
            raise ValueError(prefix+"为空，请添加动作")
        held = {}
        for n, a in enumerate(event["actions"], 1):
            where = f"{prefix}第 {n} 行"
            validate_action(a, where)
            t, key = a["type"], identity(a)
            if t == "wait":
                duration += a["duration_us"]
            elif t in ("move", "down", "up", "wheel") and not visible(a, screens):
                raise ValueError(where+"坐标不在当前屏幕内，请重新取点")
            if t in ("key_down", "down"):
                if t == "down" and key in held:
                    raise ValueError(where+"重复按下，请先添加抬起")
                held.setdefault(key, where)
            elif t in ("key_up", "up"):
                if key not in held:
                    raise ValueError(where+"缺少对应按下，请在此前补充或删除此行")
                del held[key]
        if held:
            raise ValueError(next(iter(held.values()))+"未配对，请在后面添加对应抬起")
    if missing:
        return f"执行链「{item['name']}」\n"+"\n".join(missing)+"\n继续后前面的有效步骤可能产生真实操作，到达失效步骤时将报错停止。是否继续？"
    if not duration and not run["interval_ms"] and run["mode"] != "count":
        raise ValueError("连续执行请添加等待或设置轮间隔")
    return ""


class Interrupted(Exception):
    pass


class Player:
    def __init__(self, item, events, sink, clock=time.perf_counter, cancel=None, draw=random.randint):
        self.item, self.events, self.sink = item, events, sink
        self.clock, self.cancel, self.draw = clock, cancel or threading.Event(), draw
        self.status, self.error, self.row = "准备执行", "", -1
        self.start, self.limit, self.round = None, float("inf"), 0
        self.held = {}
        self.until = None
        self.context = item["name"]

    def progress(self):
        now = self.clock()
        elapsed = 0 if self.start is None else now-self.start
        left = self.until
        countdown = "" if left is None else f" {max(0,left-now):.1f}s"
        return f"{self.item['name']} · 第 {self.round} 轮 · {self.status}{countdown} · {elapsed:.1f}s"

    def guard(self):
        if self.cancel.is_set():
            raise Interrupted("已停止")
        if self.clock() >= self.limit:
            raise Interrupted("已到时限")

    def wait(self, seconds, show=False):
        self.target += seconds
        self.until = self.target if show else None
        while True:
            self.guard()
            left = min(self.target, self.limit)-self.clock()
            if left <= 0:
                self.guard()
                break
            self.cancel.wait(min(3600, left))
        self.until = None

    def event(self, event, label):
        for j, a in enumerate(event["actions"]):
            self.guard()
            if "actions" in self.item:
                self.row = j
            self.context = f"{label}「{event['name']}」第 {j+1} 行"
            self.status = f"{label} {event['name']}" if label else f"动作 {j+1}"
            if a["type"] == "wait":
                self.wait(a["duration_us"]/1e6/self.item["run"]["speed"])
                continue
            key = identity(a)
            if key is not None and key not in self.held and self.sink.pressed(a):
                raise RuntimeError("该键已被用户按住，请先松开")
            self.guard()
            self.sink.send(a)
            if a["type"] in ("down", "key_down"):
                self.held[key] = a
            elif key is not None:
                self.held.pop(key, None)

    def run(self):
        r = self.item["run"]
        try:
            self.target = self.clock()
            self.status = "启动倒计时"
            self.wait(r["countdown_ms"]/1000, True)
            self.target = self.start = self.clock()
            if r["mode"] == "time":
                self.limit = self.start + r["duration_ms"]/1000
            while True:
                before = self.clock()
                self.round += 1
                if "actions" in self.item:
                    self.event(self.item, "")
                else:
                    for i, step in enumerate(self.item["steps"]):
                        self.guard()
                        self.row = i
                        label = f"第 {i+1} 步"
                        if step["type"] == "pause":
                            self.status = label+" 暂停"
                            self.target = max(self.target, self.clock())
                            self.wait(step["duration_ms"]/1000, True)
                        else:
                            uid = step["event_id"]
                            self.context = f"执行链「{self.item['name']}」{label}失败"
                            if uid not in self.events:
                                raise ValueError(f"找不到事件 ID {uid}")
                            self.event(self.events[uid], label)
                self.guard()
                if r["mode"] == "count" and self.round >= r["count"]:
                    self.status = "已完成"
                    break
                self.status = "轮间等待"
                self.target = self.clock()
                j = r["jitter_ms"]
                gap = max(0, r["interval_ms"]+(self.draw(-j, j) if j else 0))/1000
                if r["mode"] != "count" or r["count"] > 100:
                    gap = max(gap, before+0.002-self.target)
                self.wait(gap, True)
        except Interrupted as e:
            self.status = str(e)
        except Exception as e:
            self.error = f"{self.context}，{e}"
            self.status = "执行失败"
        finally:
            self.until = None
            for a in reversed(self.held.values()):
                try:
                    self.sink.release(a)
                except Exception as e:
                    self.error += f"\n释放失败，请手动松开按键。{e}"
            self.held.clear()


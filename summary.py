"""Lossless display ranges into an event's raw action list."""
from typing import NamedTuple
from core import identity


class Span(NamedTuple):
    start: int
    end: int
    kind: str = ""
    us: int = 0
    gap: int = 0
    second: int = 0


LONG_US = 500_000
JITTER = 2


def summarize(rows, double_ms=500, tolerance=(2,2)):
    spans, held = [], set()
    i, n = 0, len(rows)
    while i < n:
        a = rows[i]
        t, key = a["type"], identity(a)
        if not held and t in ("down","key_down"):
            j, us, moves, drag = i+1, 0, False, False
            while j < n:
                b = rows[j]
                if b["type"] == "wait":
                    us += b["duration_us"]
                elif t == "down" and b["type"] == "move":
                    moves = True
                    drag |= max(abs(a[k]-b[k]) for k in ("x","y")) > JITTER
                else:
                    break
                j += 1
            if j<n and b["type"] in ("up","key_up") and identity(b)==key:
                if t=="key_down":
                    kind="tap"
                elif drag or any(a[k]!=b[k] for k in ("x","y")):
                    kind="drag" if moves else "endpoints"
                else:
                    kind="hold" if us>=LONG_US else "click"
                current = Span(i,j+1,kind,us)
                if kind=="click" and spans:
                    prev=len(spans)-1
                    gap=0
                    while prev>=0 and rows[spans[prev].start]["type"]=="wait":
                        gap+=rows[spans[prev].start]["duration_us"]
                        prev-=1
                    if prev>=0 and spans[prev].kind=="click":
                        first=spans[prev]
                        origin=rows[first.start]
                        if (origin["button"]==a["button"] and first.us+gap<=double_ms*1000
                                and all(abs(origin[k]-a[k])<=d for k,d in zip(("x","y"),tolerance))):
                            current=Span(first.start,j+1,"double",first.us,gap,us)
                            del spans[prev:]
                spans.append(current)
                i=j+1
                continue
        if not held and t=="move":
            j, end, us, total=i+1,i+1,0,0
            while j<n and rows[j]["type"] in ("wait","move"):
                us+=rows[j].get("duration_us",0)
                if rows[j]["type"]=="move":
                    end,total=j+1,us
                j+=1
            spans.append(Span(i,end,"move" if end>i+1 else "",total))
            i=end
            continue
        if t in ("key_down","down"):
            held.add(key)
        elif t in ("key_up","up"):
            held.discard(key)
        spans.append(Span(i,i+1))
        i+=1
    return spans

"""Portable JSON documents. Keep the original bytes for optimistic concurrency checks."""
import json
import math
import os
import tempfile
import uuid
from pathlib import Path


def run_defaults():
    return dict(interval_ms=0, jitter_ms=0, speed=1.0, mode="count", count=1,
                duration_ms=60000, unit="分", countdown_ms=0)


def library():
    return dict(format_version=1, library_id=str(uuid.uuid4()), next_event_id=101,
                next_chain_id=1, events=[], chains=[])


def preferences():
    return dict(format_version=2, hotkeys=dict(play=[], record=[]),
                capture=dict(buttons=True, wheel=True, keyboard=True, move=False),
                defaults={k: run_defaults() for k in ("events", "chains")}, ui=dict(full=False, floating=True))


def require(condition, path):
    if not condition:
        raise ValueError(f"{path} 缺失或值无效")


def number(d, key, path, low=1, high=2147483647):
    x = d.get(key)
    require(type(x) is int and low <= x <= high, f"{path}.{key}")
    return x


def validate_run(d, p):
    require(isinstance(d, dict), p)
    for k in ("interval_ms", "jitter_ms", "countdown_ms", "count", "duration_ms"):
        number(d, k, p, int(k in ("count", "duration_ms")), 2147483647 if k == "count" else 10**13)
    require(d.get("mode") in ("count", "time", "manual"), p+".mode")
    require(d.get("unit") in ("毫秒", "秒", "分", "时"), p+".unit")
    speed = d.get("speed")
    require(type(speed) in (int, float) and 0 < speed <= 1e100 and math.isfinite(speed), p+".speed")


def validate_action(a, p):
    require(isinstance(a, dict), p)
    t = a.get("type")
    if t == "wait":
        number(a, "duration_us", p, 1, 10**15)
    elif t in ("key_down", "key_up"):
        number(a, "vk", p, 1, 254)
        number(a, "scan", p, 0, 65535)
        require(type(a.get("extended")) is bool, p+".extended")
    else:
        require(t in ("move", "down", "up", "wheel"), p+".type")
        for k in ("x", "y"):
            number(a, k, p, -2147483648)
        if t == "wheel":
            require(number(a, "delta", p, -32768, 32767) != 0, p+".delta")
            require(type(a.get("horizontal")) is bool, p+".horizontal")
        elif t != "move":
            require(a.get("button") in ("left", "right", "middle", "x1", "x2"), p+".button")


def valid_key(pair):
    return (isinstance(pair,list) and len(pair)==2 and all(type(i) is int for i in pair)
            and 0<=pair[0]<=15 and 1<=pair[1]<=254
            and pair[1] not in (16,17,18,91,92,160,161,162,163,164,165))


def validate(d, settings=False):
    require(isinstance(d, dict), "JSON 根对象")
    number(d, "format_version", "", 2 if settings else 1, 2 if settings else 1)
    if settings:
        for key in ("ui", "capture", "hotkeys", "defaults"):
            require(isinstance(d.get(key), dict), key)
        ui = d["ui"]
        for option in ("pin","full","floating"):
            if option in ui:
                require(type(ui[option]) is bool, "ui."+option)
        if "page" in ui:
            require(ui["page"] in ("events", "chains"), "ui.page")
        if "library_id" in ui:
            require(isinstance(ui["library_id"], str), "ui.library_id")
        for key in ("events", "chains"):
            if ui.get(key) is not None:
                number(ui, key, "ui", 1, 2**63-1)
        for key, n in (("geometry",4), ("widths",3)):
            if key in ui:
                values = ui[key]
                require(isinstance(values,list) and len(values)==n and
                        all(type(x) is int and abs(x)<100000 for x in values)
                        and min(values[2:] if n==4 else values)>0, "ui."+key)
        require(d["hotkeys"].keys() == preferences()["hotkeys"].keys(), "hotkeys")
        require(d["capture"].keys() == preferences()["capture"].keys(), "capture")
        for k in preferences()["capture"]:
            require(type(d["capture"].get(k)) is bool, "capture."+k)
        for k in ("events", "chains"):
            validate_run(d["defaults"].get(k), "defaults."+k)
        seen = []
        for k in preferences()["hotkeys"]:
            pair = d["hotkeys"].get(k)
            if pair == []:
                continue
            require(valid_key(pair) and pair not in seen, "hotkeys."+k)
            seen.append(pair)
        return
    require(isinstance(d.get("library_id"), str) and d["library_id"].strip(), "library_id")
    for group, rows, counter in (("events", "actions", "next_event_id"), ("chains", "steps", "next_chain_id")):
        require(isinstance(d.get(group), list), group)
        number(d, counter, "", 1, 2**63-1)
        seen = set()
        for i, item in enumerate(d[group]):
            p = f"{group}[{i}]"
            require(isinstance(item, dict), p)
            uid = number(item, "id", p, 1, 2**63-2)
            require(uid not in seen, p+".id 重复")
            seen.add(uid)
            d[counter] = max(d[counter], uid+1)
            require(isinstance(item.get("name"), str) and item["name"].strip(), p+".name")
            if "run" in item:
                validate_run(item["run"], p+".run")
            require(isinstance(item.get(rows), list), p+"."+rows)
            for j, a in enumerate(item[rows]):
                q = f"{p}.{rows}[{j}]"
                if rows == "actions":
                    validate_action(a, q)
                elif isinstance(a, dict) and a.get("type") == "event":
                    ref = number(a, "event_id", q, 1, 2**63-2)
                    d["next_event_id"] = max(d["next_event_id"], ref+1)
                else:
                    require(isinstance(a, dict) and a.get("type") == "pause", q+".type")
                    number(a, "duration_ms", q, 1, 10**12)


class Document:
    def __init__(self, path, settings=False):
        self.path = Path(path)
        self.settings = settings
        self.raw = None
        self.notice = ""

    def read(self):
        try:
            return self.path.read_bytes()
        except FileNotFoundError:
            return None

    def backup(self):
        path = self.path.with_suffix(".v1.bak")
        if path.exists():
            require(path.read_bytes() == self.raw, f"{path} 已有不同备份，请移走后重试")
        else:
            Document(path).write(self.raw)

    def load(self):
        try:
            raw = self.read()
            if raw is None:
                data = preferences() if self.settings else library()
                self.save(data)
            else:
                data = json.loads(raw.decode("utf-8-sig"))
                if self.settings and data.get("format_version")==1:
                    keys = data["hotkeys"]
                    require(set(keys)=={"play","record","stop","finish"}, "hotkeys")
                    number(data,"format_version","",1,1)
                    data["format_version"]=2
                    data["hotkeys"]={k:keys[k] if valid_key(keys[k]) else keys[end] for k,end in
                                     (("play","stop"),("record","finish"))}
                    data["ui"].setdefault("full",False)
                    data["ui"].setdefault("floating",True)
                    if data["hotkeys"]["play"] and data["hotkeys"]["play"]==data["hotkeys"]["record"]:
                        data["hotkeys"]=dict(play=[],record=[])
                        self.notice="原录制和执行快捷键冲突，已清空，请重新设置"
                    validate(data, True)
                    self.raw = raw
                    self.backup()
                    self.save(data)
                else:
                    validate(data, self.settings)
                    self.raw = raw
            return data
        except Exception as e:
            raise ValueError(f"{self.path}\n{e}\n请检查文件格式、版本或目录权限。") from e

    def save(self, data):
        validate(data, self.settings)
        self.write(encode(data))

    def check(self):
        if self.read() != self.raw:
            raise ValueError(f"{self.path} 磁盘文件已变更，请重启后重新加载。")

    def write(self, raw):
        temp = None
        try:
            self.path.parent.mkdir(parents=True, exist_ok=True)
            with tempfile.NamedTemporaryFile(dir=self.path.parent, delete=False) as f:
                temp = Path(f.name)
                f.write(raw)
                f.flush()
                os.fsync(f.fileno())
            self.check()
            if self.raw is None:
                os.rename(temp,self.path)  # Windows refuses occupied destinations
            else:
                os.replace(temp,self.path)
            self.raw = raw
        except Exception as e:
            raise ValueError(f"无法保存 {self.path}\n{e}\n若无写权限，请将整个便携目录移至可写位置。") from e
        finally:
            if temp:
                temp.unlink(missing_ok=True)


def encode(data):
    return (json.dumps(data, ensure_ascii=False, indent=2, allow_nan=False)+"\n").encode()


GROUPS = {"events":"macros", "chains":"chains"}


def metadata(data):
    return dict(format_version=2, library_id=data["library_id"],
                next_event_id=data["next_event_id"], next_chain_id=data["next_chain_id"],
                **{g+"_order":[item["id"] for item in data[g]] for g in GROUPS})


class Library:
    """Keep the editor's existing in-memory shape, persist only changed objects."""
    def __init__(self, path):
        self.meta = Document(path)
        self.root = self.meta.path.parent
        self.files = {}
        self.warnings = []

    def target(self, group, uid):
        return self.root/GROUPS[group]/f"{uid}.json"

    def migrate(self, data):
        validate(data)
        self.meta.backup()
        for g in GROUPS:
            expected={e["id"] for e in data[g]}
            for path in (self.root/GROUPS[g]).glob("*.json"):
                try:
                    uid=json.loads(path.read_bytes())["id"]
                except (ValueError,KeyError,TypeError):
                    continue
                if type(uid) is int and uid in expected and path!=self.target(g,uid):
                    raise ValueError(f"升级时发现相同 ID {uid}，请检查 {path}")
            for item in data[g]:
                doc=Document(self.target(g,item["id"]))
                if doc.path.exists():
                    try:
                        require(json.loads(doc.read()) == item, "内容冲突")
                    except Exception as exc:
                        raise ValueError(f"升级冲突，请检查 {doc.path}，原文件未覆盖") from exc
                else:
                    doc.write(encode(item))
                require(json.loads(doc.read()) == item, str(doc.path))
        self.meta.write(encode(metadata(data)))

    def scan(self, group):
        items, paths = {}, {}
        folder = self.root/GROUPS[group]
        folder.mkdir(parents=True,exist_ok=True)
        for p in sorted(folder.glob("*.json")):
            if (not p.is_file() or p.is_symlink() or p.name.startswith((".", "~"))
                    or p.stem.lower().endswith((".tmp",".bak",".backup","~"))):
                continue
            try:
                doc=Document(p)
                doc.raw=doc.read()
                item=json.loads(doc.raw.decode("utf-8-sig"))
                if isinstance(item,dict) and type(item.get("id")) is int:
                    paths.setdefault(item["id"],[]).append(p)
                validate(dict(library(), **{group:[item]}))
                uid=item["id"]
                items[uid]=item
                self.files[group,uid]=doc
            except Exception as exc:
                self.warnings.append(f"{p} · {exc}")
        for uid, duplicates in paths.items():
            if len(duplicates)>1:
                items.pop(uid,None)
                self.files.pop((group,uid),None)
                self.warnings.append(f"ID {uid} 重复，已停用这些文件\n"+"\n".join(map(str,duplicates)))
        return items, max((i for i in paths if 0<i<2**63-1),default=0)

    def load(self):
        self.warnings.clear()
        self.files.clear()
        doc=self.meta
        try:
            doc.raw=doc.read()
            if doc.raw is None:
                meta=metadata(library())
            else:
                meta=json.loads(doc.raw.decode("utf-8-sig"))
                if meta.get("format_version")==1:
                    self.migrate(meta)
                    meta=metadata(meta)
            number(meta,"format_version","",2,2)
            require(set(meta)==set(metadata(library())),"元数据字段")
            data={k:meta[k] for k in ("library_id","next_event_id","next_chain_id")}
            data.update(format_version=1,events=[],chains=[])
            validate(data)
            for group in GROUPS:
                order=meta[group+"_order"]
                require(isinstance(order,list) and all(type(i) is int and i>0 for i in order)
                        and len(set(order))==len(order),group+"_order")
                items, high=self.scan(group)
                counter="next_"+group[:-1]+"_id"
                data[counter]=max(data[counter],high+1)
                data[group]=[items.pop(uid) for uid in order if uid in items]
                data[group].extend(items[i] for i in sorted(items))
            validate(data)
            if doc.raw is None or (metadata(data)!=meta and not self.warnings):
                doc.write(encode(metadata(data)))
            self.data=data
            return data
        except Exception as exc:
            raise ValueError(f"{doc.path}\n{exc}") from exc

    def save(self, data):
        validate(data)
        self.meta.check()
        changes=[]
        for g in GROUPS:
            before={e["id"]:e for e in self.data[g]}
            after={e["id"]:e for e in data[g]}
            for uid in before.keys() | after.keys():
                if before.get(uid) is after.get(uid) or before.get(uid)==after.get(uid):
                    continue
                doc=self.files.get((g,uid)) or Document(self.target(g,uid))
                doc.check()
                changes.append(((g,uid),doc,after.get(uid)))
        # Check all paths before changing any file. Roll back if metadata fails.
        done=[]
        try:
            for key,doc,item in changes:
                old=doc.raw
                if item is None:
                    doc.check()
                    doc.path.unlink()
                    doc.raw=None
                else:
                    doc.write(encode(item))
                done.append((doc,old))
            if metadata(data)!=metadata(self.data) or self.meta.raw is None:
                self.meta.write(encode(metadata(data)))
        except Exception:
            for doc,old in reversed(done):
                doc.check()
                if old is None:
                    doc.path.unlink()
                    doc.raw=None
                else:
                    doc.write(old)
            raise
        for key,doc,item in changes:
            if item is None:
                self.files.pop(key)
            else:
                self.files[key]=doc
        self.data=data

from copy import deepcopy
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from core import check, Player
from tests.make_examples import example
from storage import Library, Document, encode, preferences
from summary import summarize
from tests.test_core import Clock, Receiver

V1=Path(__file__).parent/"v1"


class Storage(unittest.TestCase):
    def setUp(self):
        tmp=tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root=Path(tmp.name)
        self.path=self.root/"config/library.json"
        self.path.parent.mkdir()
        self.macros=self.path.parent/"macros"
        self.old=json.loads((V1/"library.json").read_bytes())
        self.path.write_bytes(encode(self.old))
        self.store=Library(self.path)

    def test_upgrade(self):
        d=self.old
        d["events"].reverse()
        d["events"].pop(1)
        d["events"][0].update(name=d["events"][1]["name"],custom="自定义")
        d["events"][0]["run"]["speed"]=3
        d["next_event_id"]=555
        raw=json.dumps(d).encode()
        self.path.write_bytes(raw)
        self.assertEqual(self.store.load(),d)
        self.assertEqual(self.path.with_suffix(".v1.bak").read_bytes(),raw)
        meta=json.loads(self.path.read_bytes())
        self.assertEqual(meta["events_order"],[103,101])
        self.assertNotIn("events",meta)
        self.assertEqual(self.store.load(),d)
        self.store.save(dict(d,events=d["events"][:1]))
        self.assertEqual(Library(self.path).load()["events"],d["events"][:1])
        self.assertEqual(self.path.with_suffix(".v1.bak").read_bytes(),raw)

    def test_retry(self):
        self.macros.mkdir()
        conflict=self.macros/"102.json"
        conflict.write_bytes(b"{}")
        raw=self.path.read_bytes()
        with self.assertRaisesRegex(ValueError,"102.json"):
            self.store.load()
        self.assertEqual(self.path.read_bytes(),raw)
        self.assertEqual(conflict.read_bytes(),b"{}")
        existing=self.macros/"101.json"
        before=existing.stat().st_mtime_ns
        conflict.unlink()
        self.assertEqual(self.store.load(),self.old)
        self.assertEqual(existing.stat().st_mtime_ns,before)

    def test_atomic_retry(self):
        raw=self.path.read_bytes()
        with patch("storage.os.replace",side_effect=PermissionError):
            with self.assertRaises(ValueError):
                self.store.load()
        self.assertEqual(raw,self.path.read_bytes())
        self.assertEqual(self.store.load(),self.old)

    def test_discover(self):
        self.store.load()
        (self.macros/"102.json").unlink()
        for uid in (901,40):
            (self.macros/f"custom{uid}.json").write_bytes(encode(dict(self.old["events"][0],id=uid)))
        d=self.store.load()
        self.assertEqual([e["id"] for e in d["events"]],[101,103,40,901])
        self.assertEqual(d["next_event_id"],902)
        self.path.unlink()
        self.assertEqual([e["id"] for e in self.store.load()["events"]],[40,101,103,901])

    def test_conflicts(self):
        self.store.load()
        (self.macros/"other.json").write_bytes(encode(self.old["events"][0]))
        (self.macros/"bad.json").write_bytes(b"{")
        (self.macros/"copy.bak.json").write_bytes(encode(self.old["events"][1]))
        d=self.store.load()
        self.assertEqual([e["id"] for e in d["events"]],[102,103])
        self.assertEqual(len(self.store.warnings),2)
        self.assertIn("101.json",str(self.store.warnings))
        new=deepcopy(d)
        new["events"].append(self.old["events"][0])
        with self.assertRaises(ValueError):
            self.store.save(new)
        self.assertEqual((self.macros/"bad.json").read_bytes(),b"{")

    def test_one_change(self):
        data=self.store.load()
        before={p:p.stat().st_mtime_ns for p in self.path.parent.rglob("*.json")}
        d=deepcopy(data)
        d["events"][0]["name"]="改名"
        self.store.save(d)
        for p,stamp in before.items():
            if p.name!="101.json":
                self.assertEqual(p.stat().st_mtime_ns,stamp)
        (self.macros/"101.json").write_bytes(b"external")
        with self.assertRaises(ValueError):
            self.store.save(data)
        self.assertEqual((self.macros/"101.json").read_bytes(),b"external")

    def test_change_id(self):
        self.store.load()
        b=self.macros/"102.json"
        b.write_bytes(encode(dict(self.old["events"][1],id=902)))
        d=self.store.load()
        chain=d["chains"][0]
        events={e["id"]:e for e in d["events"]}
        self.assertIn("102",check(chain,events,[(0,0,1000,1000)]))
        clock=Clock()
        sink=Receiver(clock)
        p=Player(chain,events,sink,clock,clock)
        p.run()
        self.assertEqual((p.row,len(sink.sent)),(4,4))
        new=deepcopy(d)
        new["events"][-1]["name"]="按正文写回"
        self.store.save(new)
        self.assertEqual(json.loads(b.read_bytes())["name"],"按正文写回")
        b.write_bytes(encode(dict(self.old["events"][2],id=102)))
        events={e["id"]:e for e in self.store.load()["events"]}
        self.assertFalse(check(chain,events,[(0,0,1000,1000)]))
        self.assertEqual(events[102]["name"],"确认")

    def test_keys(self):
        path=self.root/"settings.json"
        d=json.loads((V1/path.name).read_bytes())
        d["hotkeys"].update(record=[2,114],finish=[2,115],stop=[4,116])
        path.write_bytes(encode(d))
        doc=Document(path,True)
        new=doc.load()
        self.assertEqual(new["hotkeys"],dict(record=[2,114],play=[4,116]))
        self.assertEqual(path.with_suffix(".v1.bak").read_bytes(),encode(d))
        new["hotkeys"]=preferences()["hotkeys"]
        doc.save(new)
        self.assertFalse(any(doc.load()["hotkeys"].values()))

    def test_invalid_start_fallback(self):
        path=self.root/"settings.json"
        d=json.loads((V1/path.name).read_bytes())
        d["hotkeys"].update(record=[2,0],finish=[1,118])
        path.write_bytes(encode(d))
        self.assertEqual(Document(path,True).load()["hotkeys"]["record"],[1,118])

    def test_conflicting_keys(self):
        path=self.root/"settings.json"
        d=json.loads((V1/path.name).read_bytes())
        d["hotkeys"].update(record=[2,114],stop=[2,114])
        path.write_bytes(encode(d))
        doc=Document(path,True)
        self.assertFalse(any(doc.load()["hotkeys"].values()))
        self.assertIn("冲突",doc.notice)


class Summary(unittest.TestCase):
    def setUp(self):
        self.click=example()["events"][0]["actions"]

    def kinds(self,rows):
        original=deepcopy(rows)
        spans=summarize(rows)
        self.assertEqual(original,rows)
        self.assertEqual([i for s in spans for i in range(s.start,s.end)],list(range(len(rows))))
        return [s.kind for s in spans]

    def test_boundary(self):
        a=self.click
        b=deepcopy(a)
        b[0]["x"]=b[-1]["x"]=502
        gap=dict(type="wait",duration_us=400000)
        self.assertEqual(self.kinds(a+[gap]+b+[gap]),["double",""])
        gap["duration_us"]+=1
        self.assertEqual(self.kinds(a+[gap]+b),["click","","click"])
        b[0]["x"]=b[-1]["x"]=503
        self.assertEqual(self.kinds(a+b),["click","click"])
        a[1]["duration_us"]=500000
        self.assertEqual(self.kinds(a+a),["hold","hold"])

    def test_drag_and_move(self):
        down,wait,up=self.click
        move=dict(type="move",x=-10,y=-40)
        self.assertEqual(self.kinds([down,move,wait,up]),["drag"])
        self.assertEqual(self.kinds([down,wait,dict(up,x=499)]),["endpoints"])
        self.assertEqual(self.kinds([move,wait,move,wait]),["move",""])
        self.assertEqual(self.kinds([down,dict(move,x=502,y=420),up]),["click"])
        self.assertEqual(self.kinds([down,dict(move,x=503,y=420),up]),["drag"])

    def test_ambiguous(self):
        a,w,b=example()["events"][1]["actions"]
        self.assertEqual(self.kinds([a,w,b]),["tap"])
        for rows in [[a,a,b],[a,self.click[0],b,self.click[-1]],[a,w],
                     [a,dict(type="wheel",x=0,y=0,delta=120,horizontal=False),b]]:
            self.assertFalse(any(self.kinds(rows)))

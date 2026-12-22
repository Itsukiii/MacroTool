import json
import tempfile
import unittest
from pathlib import Path
from copy import deepcopy
from unittest.mock import patch

from core import Player, check, visible
from storage import Document, library, preferences, validate
from tests.make_examples import example


class Clock:
    now = 0
    stopped = False

    def is_set(self):
        return self.stopped

    def wait(self, seconds):
        self.now += seconds

    def __call__(self):
        return self.now


class Receiver:
    def __init__(self, clock):
        self.clock, self.sent, self.released = clock, [], []

    def pressed(self, a):
        return False

    def send(self, a):
        self.sent.append((round(self.clock()*1e6),a))

    def release(self, a):
        self.released.append(a)


class Schedule(unittest.TestCase):
    def setUp(self):
        self.data = example()
        self.events = {e["id"]:e for e in self.data["events"]}
        self.chain = self.data["chains"][0]
        self.clock = Clock()
        self.sink = Receiver(self.clock)
        self.screens = [(0,0,1200,800),(-300,-100,0,0)]

    def execute(self, item, draw=None):
        p = Player(item, self.events, self.sink, self.clock, self.clock, draw)
        p.run()
        return p

    def starts(self):
        return [(t/1000,a.get("vk",0)) for t,a in self.sink.sent if a["type"].endswith("down")]

    def test_chain(self):
        self.chain["run"].update(count=2,interval_ms=500)
        self.events[101]["run"].update(mode="manual",speed=10,interval_ms=3333)
        self.assertFalse(check(self.chain,self.events,self.screens))
        self.assertFalse(self.execute(self.chain).error)
        self.assertEqual(self.starts(),list(zip([0,1100,2200,2400,3200,4300,5400,5600],[0,0,49,13]*2)))
        self.assertAlmostEqual(self.clock(),5.9)

    def test_speed(self):
        self.chain["run"]["speed"]=2
        self.execute(self.chain)
        self.assertAlmostEqual(self.clock(),2.35)

    def test_single(self):
        e = self.events[101]
        e["actions"] += [dict(type="wait",duration_us=900000),dict(type="key_down",vk=68,scan=32,extended=False),
                         dict(type="wait",duration_us=100000),dict(type="key_up",vk=68,scan=32,extended=False)]
        e["run"].update(count=2,speed=2,interval_ms=3000)
        self.execute(e)
        self.assertEqual(self.starts()[2],(3550,0))
        self.assertAlmostEqual(self.clock(),4.1)

    def test_only_id(self):
        self.events[902]=dict(self.events.pop(102),id=902)
        self.assertIn("102",check(self.chain,self.events,self.screens))
        self.chain["run"]["count"]=3
        p=self.execute(self.chain)
        self.assertIn("第 5 步失败",p.error)
        self.assertEqual(p.row,4)
        self.assertEqual(len(self.starts()),2)
        self.events[102]=dict(self.events[103],name="完全不同",id=102)
        self.assertFalse(check(self.chain,self.events,self.screens))
        self.execute(self.chain)
        self.assertEqual(self.starts()[-2][1],13)

    def test_limits(self):
        e=self.events[101]
        e["run"].update(mode="time",duration_ms=50,countdown_ms=200)
        self.execute(e)
        self.assertAlmostEqual(self.clock(),.25)
        self.assertEqual(len(self.sink.released),1)
        self.assertEqual(len(self.sink.sent),1)
        e["run"].update(duration_ms=150,countdown_ms=0,interval_ms=60000)
        self.execute(e)
        self.assertAlmostEqual(self.clock(),.4)
        self.assertEqual(len(self.sink.sent),3)

    def test_failure(self):
        e=self.events[102]
        self.sink.send=unittest.mock.Mock(side_effect=[None,OSError("拒绝")])
        self.assertIn("拒绝",self.execute(e).error)
        self.assertEqual(len(self.sink.released),1)
        self.sink.pressed=lambda a:True
        self.assertIn("已被用户按住",self.execute(e).error)
        self.assertEqual(len(self.sink.released),1)

    def test_jitter_and_precision(self):
        e=self.events[101]
        e["actions"]=[dict(type="wait",duration_us=1)]
        e["run"].update(count=3,jitter_ms=50,interval_ms=1)
        draw=unittest.mock.Mock(side_effect=[-50,50])
        self.execute(e,draw)
        self.assertEqual(draw.call_count,2)
        self.assertAlmostEqual(self.clock(),.051003)

    def test_validation(self):
        e=self.events[101]
        with self.assertRaisesRegex(ValueError,"第 1 行"):
            check(e,{},[])
        for x,y,ok in [(-300,-100,True),(-1,-1,True),(0,-1,False),(-1,2,False),(1200,1,False)]:
            self.assertEqual(visible(dict(x=x,y=y),self.screens),ok)
        e["actions"].pop()
        with self.assertRaisesRegex(ValueError,"第 1 行"):
            check(e,{},self.screens)
        self.chain["steps"]=[dict(type="pause",duration_ms=1)]
        with self.assertRaises(ValueError):
            check(self.chain,{},self.screens)


class Files(unittest.TestCase):
    def setUp(self):
        tmp=tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.path=Path(tmp.name)/"文 件"/"library.json"
        self.doc=Document(self.path)
        self.assertFalse(self.doc.load()["events"])

    def test_protect(self):
        d=example()
        for bad in [b"",b"{",b'{"format_version":2}',json.dumps(dict(d,events=d["events"]*2)).encode()]:
            self.path.write_bytes(bad)
            with self.assertRaises(ValueError):
                self.doc.load()
            with self.assertRaises(ValueError):
                self.doc.save(d)
            self.assertEqual(self.path.read_bytes(),bad)

    def test_atomic(self):
        original=self.path.read_bytes()
        with patch("storage.os.replace",side_effect=PermissionError):
            with self.assertRaises(ValueError):
                self.doc.save(example())
        self.assertEqual(self.path.read_bytes(),original)
        self.assertEqual(len(list(self.path.parent.iterdir())),1)

    def test_numbering(self):
        d=example()
        d["chains"][0]["steps"][4]["event_id"]=902
        self.doc.save(d)
        self.assertEqual(Document(self.path).load()["next_event_id"],903)
        self.assertIn("填写表单",self.path.read_text("utf8"))
        d["events"][0]["run"]["speed"]=0
        with self.assertRaisesRegex(ValueError,"speed"):
            self.doc.save(d)


"""Use the production monotonic clock and a non-injecting receiver."""
import threading
import time
import unittest
from core import Player
from tests.make_examples import example
from tests.test_core import Receiver
from win import run_timed


class Timing(unittest.TestCase):
    def setUp(self):
        data=example()
        self.events={e["id"]:e for e in data["events"]}
        self.chain=data["chains"][0]

    def test_wall(self):
        self.chain["run"].update(count=2, interval_ms=500)
        sink=Receiver(time.perf_counter)
        p=Player(self.chain,self.events,sink)
        t=time.perf_counter()
        run_timed(p)
        elapsed=time.perf_counter()-t
        print(f"chain wall {elapsed*1000:.2f} ms")
        self.assertFalse(p.error)
        self.assertEqual(len(sink.sent),16)
        self.assertAlmostEqual(elapsed,5.9,delta=.4)

    def test_cancel(self):
        a,b=self.events[101],self.events[102]
        for action in b["actions"][::2]:
            action.update(vk=162,scan=29)
        for e in (a,b):
            e["actions"][1]["duration_us"]=60000000
        for name, item, expected in [("drag",a,1),("ctrl",b,1),("chain",self.chain,0),
                                      ("gap",a,0),("countdown",b,0)]:
            if name=="chain":
                item["steps"].insert(0,dict(type="pause",duration_ms=60000))
            if name=="gap":
                a["actions"][1]["duration_us"]=1000
                a["run"].update(count=2,interval_ms=60000)
            if name=="countdown":
                item["run"].update(countdown_ms=60000)
            sink=Receiver(time.perf_counter)
            p=Player(item,self.events,sink)
            worker=threading.Thread(target=run_timed,args=(p,),daemon=True)
            worker.start()
            time.sleep(.06)
            self.assertTrue(worker.is_alive())
            t=time.perf_counter()
            p.cancel.set()
            worker.join(.5)
            print(name,round((time.perf_counter()-t)*1000,2),"ms")
            self.assertFalse(worker.is_alive())
            self.assertFalse(p.error)
            self.assertEqual(len(sink.released),expected)
            self.assertEqual(len(sink.sent),2 if name=="gap" else expected)


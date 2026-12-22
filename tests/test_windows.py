import ctypes as C
import json
from pathlib import Path
import tempfile
import time
import unittest
from unittest.mock import patch

import win
win.dpi()
from PySide6.QtWidgets import QApplication
from PySide6.QtTest import QTest
from service import Recording, Service
from ui import Window, ActionDialog, StepDialog, ACTIONS
from storage import preferences, run_defaults
from tests.make_examples import example


class Desktop(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = QApplication.instance() or QApplication([])
        cls.app.setQuitOnLastWindowClosed(False)

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.s = Service(self.root)
        self.addCleanup(self.s.shutdown)
        self.h = self.s.hooks

    def window(self):
        w = Window(self.s)
        w.show()
        self.addCleanup(w.hide)
        self.app.processEvents()
        return w

    def test_record_again(self):
        w=self.window()
        with patch("win.own",return_value=False):
            for i in range(4):
                if i==1:
                    self.s.hooks.close()  # simulate loss of the input listener
                w.rec.click()
                self.assertTrue(self.s.hooks.is_alive())
                self.assertEqual(w.mode,"record")
                h=self.s.hooks
                for msg in (513,514):
                    a=win.Mouse(100+i,20,0,0,0,0)
                    h.mouse(msg,C.addressof(a))
                for flags in (0,128):
                    a=win.KeyboardHook(65+i,30,flags,0,0)
                    h.keyboard(256,C.addressof(a))
                w.tick()
                w.rec.click()
                self.assertEqual([a.get("vk",a.get("x")) for a in w.model.rows if a["type"]!="wait"],
                                 [100+i]*2+[65+i]*2)
                self.assertTrue(w.save())
        w.close()

    def test_hotkeys(self):
        before = self.s.settings["hotkeys"].copy()
        self.assertFalse(any(before.values()))
        with self.assertRaises(ValueError):
            self.s.bind(dict(before,play=[2,132],record=[2,132]))
        self.assertTrue(win.u.RegisterHotKey(None,600,7,134))
        try:
            with self.assertRaises(ValueError):
                self.s.bind(dict(before,play=[7,134]))
        finally:
            win.u.UnregisterHotKey(None,600)
        self.assertEqual(self.s.settings["hotkeys"],before)
        keys=dict(play=[7,130],record=[7,132])
        self.s.bind(keys)
        self.s.shutdown()
        s = Service(self.root)
        self.addCleanup(s.shutdown)
        self.assertFalse(s.conflicts)
        self.assertEqual(s.settings["hotkeys"],keys)
        s.bind(before)
        self.assertFalse(s.hooks.bindings)

    def test_mouse(self):
        def mouse(msg,x,data=0):
            a=win.Mouse(x,20,data<<16,0,0,0)
            self.s.hooks.mouse(msg,C.addressof(a))
        with patch("win.own",return_value=False):
            for move in (False,True):
                self.s.settings["capture"]["move"]=move
                self.s.record()
                mouse(513,1)
                mouse(512,7)
                mouse(514,10)
                for msg in (516,517,519,520,523,524):
                    mouse(msg,1,2)
                mouse(522,10,-120)
                mouse(526,10,120)
                rows=[a for a in self.s.end_record() if a["type"]!="wait"]
                self.assertEqual([a["x"] for a in rows[:2+move]],[1,7,10] if move else [1,10])
                self.assertEqual(rows[-2]["delta"],-120)
                self.assertTrue(rows[-1]["horizontal"])
                self.assertEqual(rows[-3]["button"],"x2")
            self.s.settings["capture"].update(buttons=False,wheel=False,move=True,keyboard=False)
            self.s.record()
            mouse(513,1)
            mouse(512,2)
            mouse(522,3,120)
            mouse(514,5)
            self.assertEqual(self.s.end_record(),[dict(type="move",x=2,y=20)])

    def test_hotkey_filter(self):
        def key(vk,flags=0):
            a=win.KeyboardHook(vk,1,flags,0,0)
            return self.s.hooks.keyboard(256,C.addressof(a))
        calls=[]
        self.s.hotkey.connect(calls.append)
        self.h.bindings={(2,130):"record"}
        self.s.record()
        for vk,flags in [(162,0),(65,0),(65,0),(65,128),(162,128),(162,0),(130,16),(130,0),(130,0),(130,128),(162,128)]:
            key(vk,flags)
        rows=self.s.end_record()
        self.assertEqual([a["vk"] for a in rows if "vk" in a],[162,65,65,65,162])
        self.assertEqual(calls,["finish"])
    def test_ui(self):
        w=self.window()
        self.assertFalse(w.play_btn.isEnabled())
        w.rec.click()
        self.assertEqual(w.mode,"record")
        w.rec.click()
        self.assertFalse(w.dirty)
        w.new()
        w.name.setText("测试")
        w.change(0,0,[dict(type="wait",duration_us=60000000)])
        self.assertTrue(w.save())
        w.play_btn.click()
        QTest.qWait(60)
        self.assertEqual(w.mode,"play")
        t=time.perf_counter()
        w.bar.stop.emit()
        self.s.worker.join(.09)
        self.assertFalse(self.s.worker.is_alive())
        print("stop ms",round((time.perf_counter()-t)*1000,2))
        w.tick()
        self.assertFalse(w.mode)
        w.copy()
        self.assertEqual(w.uid,102)
        w.sort(-1)
        self.assertEqual(w.entries[0]["id"],102)
        w.switch("chains")
        w.new()
        w.change(0,0,[dict(type="event",event_id=101),dict(type="pause",duration_ms=10)])
        w.move_row(1,0)
        w.save()
        w.copy()
        self.assertEqual(len(w.entries),2)
        self.assertEqual(w.entries[1]["steps"][1]["event_id"],101)
        w.close()

    def test_large(self):
        w=self.window()
        w.record()
        for i in range(10000):
            self.s.rec.put(dict(type="wait",duration_us=i+1))
        w.tick()
        w.stop()
        n=w.model.rowCount()
        self.assertGreaterEqual(n,10000)
        self.assertIsNone(self.s.rec)
        w.toggle.click()
        w.toggle.click()
        self.assertEqual(w.model.rowCount(),n)
        w.table.scrollToBottom()
        self.app.processEvents()
        w.change(2,1,[dict(type="wait",duration_us=333)])
        w.save()
        w.close()
        data=self.s.library.load()
        self.assertEqual(len(data["events"][0]["actions"]),n)
        self.assertEqual(data["events"][0]["actions"][2]["duration_us"],333)

    def test_editors(self):
        w=self.window()
        w.new()
        d=ActionDialog(w,dict(type="down",x=1,y=-2,button="left"))
        d.kind.setCurrentIndex(list(ACTIONS).index("double"))
        d.hold.setValue(72)
        d.gap.setValue(111)
        d.accept()
        self.assertEqual([a.get("duration_us") for a in d.items[1::2]],[72000,111000,72000])
        w.change(0,0,d.items)
        d=ActionDialog(w,d.items[1])
        d.duration.setValue(.125)
        d.accept()
        w.change(1,1,d.items)
        self.assertEqual(w.model.rows[1]["duration_us"],125)
        w.change(1,1,[])
        self.assertEqual(w.model.rows[1]["type"],"up")
        w.save()
        d=StepDialog(w,dict(type="pause"),w.entries)
        d.d.setValue(.5)
        d.accept()
        self.assertEqual(d.items,[dict(type="pause",duration_ms=500)])
        w.close()

    def test_delete_and_rebind(self):
        data=example()
        self.s.save_library(data)
        w=self.window()
        w.list.setCurrentRow(1)
        with patch.object(w,"ask",return_value=True) as confirm:
            w.remove()
        self.assertIn("第 5 步",confirm.call_args.args[0])
        w.new()
        w.name.setText("输入数字")
        w.change(0,0,[dict(type="wait",duration_us=1000000)])
        w.save()
        self.assertEqual(w.uid,104)
        w.switch("chains")
        w.list.setCurrentRow(0)
        self.assertIn("102",self.s.check(w.current()))
        w.copy()
        self.assertEqual(w.model.rows[4]["event_id"],102)
        w.change(4,1,[dict(type="event",event_id=104)])
        w.save()
        self.assertFalse(self.s.check(w.current()))
        self.assertEqual(w.entries[0]["steps"][4]["event_id"],102)
        w.close()

    def test_preferences(self):
        w=self.window()
        w.new()
        w.change(0,0,[dict(type="wait",duration_us=10)])
        w.speed.setCurrentText("1.25")
        w.parts[2].setValue(2)
        w.jitter.setValue(23)
        w.count.setValue(6)
        w.mode_box.setCurrentIndex(1)
        w.unit.setCurrentText("秒")
        w.duration.setValue(2.5)
        w.delay.setValue(1.75)
        r=w.run_config()
        w.save()
        w.close()
        self.s=Service(self.root)
        self.addCleanup(self.s.shutdown)
        w=self.window()
        self.assertEqual(w.run_config(),r)
        self.assertEqual(w.uid,101)
        self.assertEqual(w.p["defaults"]["events"],r)
        self.assertEqual(w.p["defaults"]["chains"],run_defaults())
        w.close()

    def test_replacement(self):
        self.s.save_library(example())
        self.s.settings["ui"].update(library_id="pulse-demo-01",events=101)
        self.s.settings["capture"]["move"]=True
        self.s.save_settings()
        self.s.shutdown()
        d=example()
        d["library_id"]="another"
        d["events"][0]["name"]="新库"
        path=Path(self.s.paths[0])
        self.s.save_library(d)
        self.s=Service(self.root)
        self.addCleanup(self.s.shutdown)
        w=self.window()
        self.assertIsNone(w.uid)
        self.assertEqual(w.entries[0]["name"],"新库")
        self.assertTrue(w.p["capture"]["move"])
        w.close()
        Path(self.s.paths[1]).unlink()
        s=Service(self.root)
        self.addCleanup(s.shutdown)
        self.assertFalse(s.settings["capture"]["move"])
        self.assertEqual(s.lib,d)


    def test_ranges_and_playback(self):
        from tests.test_core import Clock,Receiver
        from core import Player
        from copy import deepcopy
        self.s.save_library(example())
        w=self.window()
        w.list.setCurrentRow(0)
        original=deepcopy(w.model.rows)
        def output():
            clock=Clock()
            sink=Receiver(clock)
            Player(w.current(),{},sink,clock,clock).run()
            return clock(),sink.sent
        before=output()
        self.assertEqual(w.model.rowCount(),1)
        self.assertEqual(w.model.spans[0].us,100000)
        self.assertEqual([w.model.visual(i) for i in range(3)],[0,0,0])
        w.table.selectRow(0)
        w.toggle.click()
        self.assertEqual(w.model.rowCount(),3)
        w.table.selectRow(2)
        w.toggle.click()
        self.assertEqual(w.table.currentIndex().row(),0)
        w.toggle.click()
        self.assertEqual(w.table.currentIndex().row(),2)
        w.toggle.click()
        self.assertEqual(before,output())
        self.assertFalse(w.dirty)
        self.assertEqual(original,w.model.rows)
        wait=dict(type="wait",duration_us=500001)
        def add(d):
            d.kind.setCurrentIndex(list(ACTIONS).index("wait"))
            d.duration.setValue(500.001)
            d.accept()
            return True
        with patch.object(w,"dialog",side_effect=add):
            w.add.click()
        self.assertEqual(w.model.rows,original+[wait])
        w.move_row(0,1)
        self.assertEqual(w.model.rows,[wait]+original)
        w.clicked(w.model.index(1,3))
        self.assertEqual(w.model.rows,[wait])
        drag=[original[0],dict(type="move",x=-300,y=-200),*original[1:]]
        w.change(0,1,drag)
        w.edit(0)
        self.assertTrue(w.u["full"])
        self.assertEqual(w.model.rows,drag)
        self.assertEqual(w.table.currentIndex().row(),0)
        w.save()
        w.close()

    def test_click_defaults(self):
        w=self.window()
        d=ActionDialog(w,{})
        d.x.setValue(-100)
        d.y.setValue(3)
        d.accept()
        self.assertEqual(len(d.items),3)
        self.assertEqual(d.items[1]["duration_us"],50000)
        d=ActionDialog(w,dict(type="double",x=1,y=2))
        d.accept()
        self.assertEqual([a["duration_us"] for a in d.items if a["type"]=="wait"],[50000,100000,50000])
        w.change(0,0,example()["events"][0]["actions"])
        def accept(d):
            self.assertEqual(d.hold.value(),100)
            d.hold.setValue(100.123)
            d.accept()
            return True
        with patch.object(w,"dialog",side_effect=accept):
            w.edit(0)
        self.assertEqual(w.model.rows[1]["duration_us"],100123)
        w.save()
        w.close()

    def test_toggle_and_floating(self):
        from ui_controls import Preferences
        w=self.window()
        d=Preferences(w,self.s)
        self.assertTrue(d.floating.isChecked())
        d.floating.setChecked(False)
        d.keys["record"].value=[0,132]
        d.keys["play"].value=[0,133]
        d.accept()
        self.assertFalse(w.u["floating"])
        def key(vk,flags=0):
            a=win.KeyboardHook(vk,1,flags,0,0)
            return self.s.hooks.keyboard(256,C.addressof(a))
        key(132)
        key(132)
        self.assertEqual(w.mode,"record")
        self.assertFalse(w.bar.isVisible())
        key(132,128)
        key(133)
        key(133,128)
        self.assertEqual(w.mode,"record")
        key(132,16)
        self.assertFalse(self.s.drain())
        key(132)
        key(132,128)
        self.assertFalse(w.mode)
        w.change(0,0,[dict(type="wait",duration_us=60000000)])
        key(133)
        key(133)
        self.assertEqual(w.mode,"play")
        self.assertFalse(w.bar.isVisible())
        key(133,128)
        key(132)
        key(132,128)
        for i in range(10):
            a=win.Mouse(800-i*60,800-i*60,0,0,0,0)
            self.s.hooks.mouse(512,C.addressof(a))
        self.assertFalse(self.s.player.cancel.is_set())
        key(133)
        self.assertTrue(self.s.player.cancel.is_set())
        key(133,128)
        self.s.worker.join(.2)
        w.tick()
        self.assertFalse(w.mode)
        w.save()
        w.close()
        self.assertFalse(json.loads(Path(self.s.paths[1]).read_bytes())["ui"]["floating"])

    def test_append_redo_and_prompt(self):
        w=self.window()
        for how in ("new","append","redo","new"):
            with patch.object(w,"ask",return_value=1):
                w.record(how)
            self.assertEqual(w.mode,"record")
            self.s.rec.put(dict(type="wait",duration_us=300))
            w.stop()
            self.assertEqual(len(w.model.rows),2 if how=="append" else 1)
        self.assertEqual(len(w.entries),1)
        w.save()
        w.close()

    def test_second_button_with_dirty_draft(self):
        from PySide6.QtCore import QTimer,Qt
        w=self.window()
        def choose_save():
            dialog=self.app.activeModalWidget()
            next(b for b in dialog.buttons() if b.text()=="保存").click()
        for n in range(2):
            if n:
                QTimer.singleShot(30,choose_save)
            QTest.mouseClick(w.rec,Qt.LeftButton)
            self.assertEqual(w.mode,"record")
            for flags in (0,128):
                a=win.KeyboardHook(70+n,33,flags,0,0)
                self.s.hooks.keyboard(256,C.addressof(a))
            QTest.qWait(60)
            self.assertGreaterEqual(w.model.rowCount(),2)
            QTest.mouseClick(w.rec,Qt.LeftButton)
            self.assertEqual(w.model.rows[0]["vk"],70+n)
            self.assertEqual(w.model.rowCount(),1)
        self.assertEqual(w.entries[0]["actions"][0]["vk"],70)
        w.save()
        w.close()

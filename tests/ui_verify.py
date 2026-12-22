"""Capture only MacroTool widgets. Never read the user's desktop."""
import json
from storage import Library
from pathlib import Path
from unittest.mock import patch

import win
win.dpi()
from PySide6.QtTest import QTest
import ui

root = Path(__file__).resolve().parents[1]
out = root/"docs"/"images"
out.mkdir(exist_ok=True)


class Demo(ui.QObject):
    settings = json.loads((root/"examples/settings.json").read_text("utf8"))
    lib = Library(root/"examples/config/library.json").load()
    paths = [str(root/"config/library.json"),str(root/"settings.json")]
    hotkey = ui.Signal(str)
    conflicts = ""

    def save_settings(self):
        pass

    def mute(self, value):
        pass

    def shutdown(self):
        pass


def capture(name, cover=None):
    app.processEvents()
    pix = w.grab()
    if cover:
        # Compose two QWidget surfaces at their true relative offset.
        p = ui.QPainter(pix)
        p.drawPixmap(cover.pos()-w.pos(), cover.grab())
        p.end()
    assert pix.save(str(out/(name+".png")))


def respond():
    cover = next(c for c in app.topLevelWidgets() if isinstance(c,ui.Cover)
                 and c.isVisible() and c.screen()==w.screen())
    if button==ui.Qt.Key_Escape:
        QTest.keyClick(cover,button)
    else:
        if button==ui.Qt.LeftButton:
            capture("pick",cover)
        QTest.mouseClick(cover,button,pos=ui.QPoint(64,64))


def pick():
    ui.QTimer.singleShot(60,respond)
    d.pick()
    d.reject()


if __name__=="__main__":
    app = ui.QApplication([])
    app.setApplicationName("MacroTool")
    app.setWindowIcon(ui.QIcon(str(root/"assets/MacroTool.ico")))
    w = ui.Window(Demo())
    w.resize(1198,780)
    w.show()
    QTest.qWait(120)
    assert w.uid==101
    assert w.model.rowCount()==1 and w.play_btn.height()==44
    assert w.name.height()==w.save_btn.height(),(w.name.height(),w.save_btn.height())
    assert w.toggle.isVisible() and w.save_btn.isVisible()
    capture("events")
    w.toggle.click()
    assert w.model.rowCount()==3
    capture("full")
    w.toggle.click()
    prefs=ui.Preferences(w,w.s)
    prefs.show()
    QTest.qWait(80)
    assert len(prefs.keys)==2 and prefs.floating.isChecked()
    assert prefs.grab().save(str(out/"settings.png"))
    prefs.close()
    w.switch("chains")
    assert w.uid==1
    assert not w.toggle.isVisible() and w.model.rowCount()==6
    capture("chain")
    for page in ("chains","events"):
        w.switch(page)
        w.resize(w.minimumSizeHint().expandedTo(w.minimumSize()))
        QTest.qWait(100)
        print(page,w.size(),w.table.width(),w.toolbar.width())
        assert w.save_btn.isVisible() and w.play_btn.isVisible()
        assert w.toolbar.geometry().right()<=w.toolbar.parentWidget().width()
        capture("small-"+page)
    w.resize(1198,780)
    w.switch("events")
    w.busy("record")
    for key in (ui.Qt.Key_Space, ui.Qt.Key_Return):
        QTest.keyClick(w.rec,key)
        assert w.mode=="record"
    w.busy("")
    w.move(58,80)
    QTest.qWait(80)
    w.preview(w.model.rows[0])
    assert len(w.covers)==len(app.screens())
    QTest.qWait(550)
    w.preview(w.model.rows[0])
    QTest.qWait(550)
    capture("preview",next(c for c in w.covers if c.screen()==w.screen()))
    QTest.qWait(600)
    assert not w.covers
    scale = w.devicePixelRatioF()
    pt = (round(817*scale),round(424*scale))
    with patch.object(win,"cursor",return_value=pt):
        for button in [ui.Qt.RightButton,ui.Qt.Key_Escape,ui.Qt.LeftButton]:
            d = ui.ActionDialog(w,w.model.rows[0])
            ui.QTimer.singleShot(30,pick)
            w.dialog(d)
            assert (d.x.value(),d.y.value())==(pt if button==ui.Qt.LeftButton else (500,420))
    w.close()
    print("UI captures and checks passed at",scale)


"""Shared widgets, native pixel overlays and editors."""
import ctypes
from functools import partial, lru_cache
from pathlib import Path

from PySide6.QtCore import *
from PySide6.QtGui import *
from PySide6.QtWidgets import *
from PySide6.QtSvg import QSvgRenderer

user = ctypes.windll.user32
GOLD = '#F3B968'
STYLE = """
QWidget { color:#eee; font:13px "Microsoft YaHei UI"; }
QMainWindow,QDialog,QMessageBox,QMenu,QToolTip {background:#292929}
QFrame#panel {background:#373737; border-radius:7px;}
QLabel#muted {color:#bcbcbc; font-size:12px}
QLabel#title {font-size:15px;font-weight:bold}
QLabel#status {color:#f3b968}
QLineEdit,QSpinBox,QDoubleSpinBox,QComboBox,QPushButton,QTextEdit {
 background:#444; border:1px solid #505050; border-radius:4px; padding:4px 7px; min-height:20px;}
QPushButton {background:#404040;}
QPushButton:hover,QMenu::item:selected,QListView::item:hover {background:#535353}
QPushButton:pressed {background:#303030}
QPushButton:checked,QPushButton#record {color:#f3b968;background:#523f2e;border-color:#876336}
QPushButton#primary {background:#f3b968;color:#241b13;border-color:#f3b968;font-weight:bold}
QPushButton#primary:hover {background:#ffce89}
QPushButton#stop {background:#ae443d;color:white;border-color:#eb7568}
QPushButton#flat {background:transparent;border-color:transparent}
QPushButton#flat:hover {background:#494949}
QPushButton:disabled,QPushButton#primary:disabled,QPushButton#record:disabled {color:#999;background:#393939;border-color:#454545}
QLineEdit:focus,QSpinBox:focus,QDoubleSpinBox:focus,QComboBox:focus,QPushButton:focus {border-color:#f3b968}
QListView,QAbstractItemView,QScrollArea {background:#222;border:none;border-radius:5px;outline:none;selection-color:#fff;selection-background-color:#664e35}
QListView::item:selected {background:#59462f;border-left:3px solid #f3b968}
QMenu::item {padding:7px 20px}
QScrollBar:vertical {background:#303030;width:8px}
QScrollBar:horizontal {background:#303030;height:8px}
QScrollBar::handle {background:#727272;border-radius:4px;min-height:25px;min-width:25px}
QScrollBar::add-line,QScrollBar::sub-line {height:0;width:0}
QSplitter::handle {background:#292929}
QToolTip {border:1px solid #777;padding:5px}
QComboBox::drop-down {border:none;width:22px}
QSpinBox:disabled,QDoubleSpinBox:disabled,QComboBox:disabled {color:#a6a6a6;background:#393939}
QListWidget::item {padding-left:7px;}
"""

PATHS = {
    "target":"M2 12h6m8 0h6M12 2v6m0 8v6M4 12a8 8 0 1 0 16 0 8 8 0 1 0-16 0",
    "delete":"M4 6h16M9 6V3h6v3M6 6l1 15h10l1-15M10 10v7m4-7v7",
    "mouse":"M5 10a7 7 0 0 1 14 0v4a7 7 0 0 1-14 0zM12 6v4",
    "key":"M2 6h20v12H2zM6 10h1m4 0h1m4 0h1M8 14h8",
    "clock":"M3 12a9 9 0 1 0 18 0 9 9 0 1 0-18 0M12 7v5l4 2",
    "save":"M4 3h13l4 4v14H4zM8 3v6h8V3M8 21v-7h9v7",
    "play":"M6 4l14 8-14 8z", "stop":"M5 5h14v14H5z",
    "record":"M3 12a9 9 0 1 0 18 0 9 9 0 1 0-18 0M9 12a3 3 0 1 0 6 0 3 3 0 1 0-6 0",
    "plus":"M5 12h14M12 5v14", "up":"M5 15l7-7 7 7", "down":"M5 9l7 7 7-7",
    "prefs":"M3 7h5m5 0h8M3 17h10m5 0h3M8 5h5v4H8zM13 15h5v4h-5z",
    "close":"M6 6l12 12M6 18L18 6","min":"M5 12h14","max":"M5 5h14v14H5z",
}


@lru_cache(None)
def icon(name, color="#ddd"):
    svg = f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><path d="{PATHS[name]}" fill="none" stroke="{color}" stroke-width="1.7" stroke-linejoin="round" stroke-linecap="round"/></svg>'
    pix = QPixmap(64, 64)
    pix.fill(Qt.transparent)
    painter = QPainter(pix)
    QSvgRenderer(svg.encode()).render(painter)
    painter.end()
    return QIcon(pix)


class Check(QCheckBox):
    def paintEvent(self,event):
        painter=QPainter(self)
        painter.setRenderHint(QPainter.Antialiasing)
        y=(self.height()-14)//2
        painter.setBrush(QColor(GOLD if self.isChecked() else "#353535"))
        painter.setPen(QColor(GOLD if self.isChecked() or self.underMouse() else "#999"))
        painter.drawRoundedRect(1,y,14,14,3,3)
        if self.isChecked():
            painter.setPen(QPen(QColor("#292929"),1.8))
            painter.drawPolyline([QPoint(4,y+7),QPoint(7,y+10),QPoint(12,y+4)])
        painter.setPen(QColor("#eee" if self.isEnabled() else "#aaa"))
        painter.drawText(self.rect().adjusted(21,0,0,0),Qt.AlignLeft|Qt.AlignVCenter,self.text())


def label(text, role=""):
    w = QLabel(text)
    w.setTextFormat(Qt.PlainText)
    w.setObjectName(role)
    return w


def btn(text, fn, role="", symbol="", tip=""):
    b = QPushButton(text)
    b.setObjectName(role)
    b.setAutoDefault(False)
    b.setCursor(Qt.PointingHandCursor)
    if symbol:
        b.setIcon(icon(symbol, "#241b13" if role=="primary" else GOLD if role=="record" else "#eee"))
    if tip:
        b.setToolTip(tip)
        b.setAccessibleName(tip)
    b.clicked.connect(lambda: fn())
    return b


def row(*items):
    h = QHBoxLayout()
    h.setSpacing(5)
    for w in items:
        if w is None:
            h.addStretch()
        else:
            h.addWidget(w)
    return h


def panel():
    w = QFrame()
    w.setObjectName("panel")
    v = QVBoxLayout(w)
    v.setContentsMargins(12, 12, 12, 12)
    v.setSpacing(9)
    return w, v


class DecimalBox(QDoubleSpinBox):
    def textFromValue(self, value):
        return f"{value:.{self.decimals()}f}".rstrip("0").rstrip(".")


def number(lo=0, hi=99999999, val=0, decimals=0):
    w = DecimalBox() if decimals else QSpinBox()
    if decimals:
        w.setDecimals(decimals)
    w.setRange(lo, hi)
    w.setValue(val)
    w.setButtonSymbols(QAbstractSpinBox.NoButtons)
    return w


class Combo(QComboBox):
    def paintEvent(self,event):
        super().paintEvent(event)
        painter=QPainter(self)
        icon("down").paint(painter,self.width()-19,self.height()//2-7,14,14)


def combo(labels):
    w = Combo()
    w.addItems(labels)
    return w


def warn(parent, message):
    box = QMessageBox(parent)
    box.setWindowTitle("MacroTool")
    box.setTextFormat(Qt.PlainText)
    box.setText(str(message))
    box.addButton("知道了", QMessageBox.AcceptRole)
    box.exec()


def cursor():
    return win.cursor()


class Cover(QWidget):
    def __init__(self, screen, pick, parent=None):
        flags = Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
        if not pick:
            flags |= Qt.WindowTransparentForInput | Qt.WindowDoesNotAcceptFocus
        super().__init__(parent, flags)
        self.setAttribute(Qt.WA_TranslucentBackground)
        self.setAttribute(Qt.WA_ShowWithoutActivating, not pick)
        self.pick = pick
        self.point = QPointF()
        self.setScreen(screen)
        self.setGeometry(screen.geometry())
        if pick:
            self.setCursor(Qt.CrossCursor)

    def target(self, x, y):
        p = self.screen().geometry().topLeft()
        self.point = QPointF(x-p.x(), y-p.y()) / self.devicePixelRatioF()
        self.update()

    def paintEvent(self, event):
        p = QPainter(self)
        p.setRenderHint(QPainter.Antialiasing)
        p.setCompositionMode(QPainter.CompositionMode_Source)
        p.fillRect(self.rect(), QColor(0,0,0,153))
        p.setBrush(QColor(0,0,0,1 if self.pick else 0))
        p.setPen(QPen(QColor("#f3a433"), 5))
        p.drawEllipse(self.point, 75,75)
        p.setBrush(QColor("#f3a433"))
        p.setPen(Qt.NoPen)
        p.drawEllipse(self.point, 4,4)

    def mousePressEvent(self, event):
        self.pressed = event.button()
        try:
            self.coord = win.cursor()
        except OSError:
            # The Qt event still carries the press position on restricted desktops.
            p = self.screen().geometry().topLeft() + (event.position()*self.devicePixelRatioF()).toPoint()
            self.coord = p.x(), p.y()

    def mouseReleaseEvent(self, event):
        if self.pick and event.button() == getattr(self, "pressed", None):
            if event.button() in (Qt.LeftButton, Qt.RightButton):
                self.pick(self.coord if event.button()==Qt.LeftButton else None)

    def keyPressEvent(self, event):
        if self.pick and event.key()==Qt.Key_Escape and not QApplication.mouseButtons():
            self.pick(None)

    def closeEvent(self, event):
        if self.pick:
            self.pick(None)
        super().closeEvent(event)


def pick_point(dialog):
    loop = QEventLoop()
    result = []
    def finish(point):
        result.append(point)
        loop.quit()
    timer = QTimer()
    covers = []
    dialog.setWindowOpacity(0)
    try:
        for s in QApplication.screens():
            w = Cover(s, finish, dialog)
            covers.append(w)
            w.target(*cursor())
            w.show()
        covers[0].activateWindow()
        def follow():
            try:
                point=cursor()
            except OSError:
                finish(None)
                return
            for w in covers:
                w.target(*point)
        timer.timeout.connect(follow)
        timer.start(16)
        loop.exec()
        return result[0] if result else None
    finally:
        timer.stop()
        for w in covers:
            w.pick = None
            w.close()
            w.deleteLater()
        dialog.setWindowOpacity(1)
        dialog.activateWindow()


import win

BUTTONS = dict(left="左键",right="右键",middle="中键",x1="X1",x2="X2")
ACTIONS = dict(click="鼠标单击",double="鼠标双击",tap="键盘敲击",down="鼠标按下",
               up="鼠标抬起",move="鼠标移动",wheel="滚轮",key_down="键盘按下",
               key_up="键盘抬起",wait="等待")
UNITS = {"毫秒":1,"秒":1000,"分":60000,"时":3600000}


class KeyInput(QPushButton):
    def __init__(self, value, hot=False):
        super().__init__()
        self.hot = hot
        self.setAutoDefault(False)
        self.setCheckable(True)
        self.value = value
        self.toggled.connect(self.refresh)
        self.refresh()

    def refresh(self):
        if self.isChecked():
            self.setFocus()
            self.setText("请按键…")
        elif not self.hot:
            self.setText(win.key_name(self.value) if self.value else "点击后按键")
        elif not self.value:
            self.setText("未设置")
        else:
            mod, vk = self.value
            names = [name for mask,name in [(2,"Ctrl"),(1,"Alt"),(4,"Shift"),(8,"Win")] if mod & mask]
            names.append(win.key_name(dict(vk=vk,scan=user.MapVirtualKeyW(vk,0),extended=False)))
            self.setText(" + ".join(names))

    def focusOutEvent(self, event):
        self.setChecked(False)
        super().focusOutEvent(event)

    def event(self, e):
        if e.type()==QEvent.KeyPress and self.isChecked():
            vk, sc = e.nativeVirtualKey(), e.nativeScanCode()
            if not vk or e.isAutoRepeat():
                return True
            if self.hot:
                if vk in (16,17,18,91,92,160,161,162,163,164,165):
                    return True
                mods = sum(mask for mask,key in [(1,18),(2,17),(4,16),(8,91),(8,92)] if user.GetKeyState(key)&32768)
                self.value = [mods,vk]
            else:
                if vk in (16,17,18):
                    vk = user.MapVirtualKeyW((sc&255)|(0xe000 if sc&256 else 0),3) or vk
                self.value = dict(vk=vk,scan=sc&255,extended=bool(sc&256))
            self.setChecked(False)
            return True
        return super().event(e)


class Dialog(QDialog):
    def __init__(self, parent, title):
        super().__init__(parent)
        self.setWindowTitle(title)
        self.setMinimumWidth(360)
        self.form = QFormLayout(self)
        self.form.setRowWrapPolicy(QFormLayout.DontWrapRows)
        self.form.setFieldGrowthPolicy(QFormLayout.AllNonFixedFieldsGrow)
        self.form.setSpacing(12)
        self.form.setContentsMargins(20,20,20,20)

    def footer(self, title="确定"):
        self.form.addRow(row(None,btn("取消", self.reject),btn(title,self.accept,"primary")))


class Preferences(Dialog):
    def __init__(self,parent,service):
        super().__init__(parent,"MacroTool  /  设置")
        self.service=service
        self.keys={}
        for k,name in (("record","录制 / 停止录制"),("play","执行 / 停止执行")):
            key=KeyInput(service.settings["hotkeys"][k], True)
            self.keys[k]=key
            key.setMinimumWidth(220)
            self.form.addRow(name,row(key,btn("清除",partial(self.clear,key))))
        self.floating=Check("录制和执行时显示悬浮窗")
        self.floating.setChecked(service.settings["ui"].get("floating",True))
        self.form.addRow(self.floating)
        if service.conflicts:
            self.form.addRow(label(str(service.conflicts),"status"))
        paths=QTextEdit()
        paths.setPlainText("\n".join(map(str,service.paths)))
        paths.setReadOnly(True)
        paths.setFixedHeight(88)
        self.form.addRow("本地存储",paths)
        self.form.addRow(btn("打开配置文件夹",self.folder))
        self.footer("应用")

    def folder(self):
        p=next(Path(f) for f in self.service.paths if str(f).endswith("library.json"))
        if not QDesktopServices.openUrl(QUrl.fromLocalFile(str(p.parent))):
            warn(self,"无法打开 "+str(p.parent))

    def clear(self,key):
        key.value=[]
        key.refresh()

    def accept(self):
        try:
            self.service.bind({k:w.value for k,w in self.keys.items()},self.floating.isChecked())
            super().accept()
        except Exception as exc:
            warn(self,exc)


class ActionDialog(Dialog):
    def __init__(self,parent,a):
        super().__init__(parent,"编辑动作" if a else "添加动作")
        try:
            x,y = cursor()
        except OSError:
            x=y=0
            self.setWindowTitle("无法读取系统指针，请手动核对坐标")
            self.missing = "x" not in a
        self.kind=combo(ACTIONS.values())
        self.kind.setCurrentIndex(list(ACTIONS).index(a.get("type","click")))
        self.x=number(-999999,999999,a.get("x",x))
        self.y=number(-999999,999999,a.get("y",y))
        if getattr(self,"missing",False):
            for axis in (self.x,self.y):
                axis.setMinimum(-1000000)
                axis.setSpecialValueText("未设置")
                axis.setValue(-1000000)
        self.button=combo(BUTTONS.values())
        self.button.setCurrentText(BUTTONS[a.get("button","left")])
        self.key=KeyInput({k:a[k] for k in ("vk","scan","extended")} if "vk" in a else {})
        self.axis=combo(["垂直（正上负下）","水平（正右负左）"])
        self.axis.setCurrentIndex(int(a.get("horizontal",False)))
        self.delta=number(-32768,32767,a.get("delta",120))
        self.duration=number(.001,10**12,a.get("duration_us",1000000)/1000,3)
        self.hold=number(0,10**12,a.get("hold_us",50000)/1000,3)
        self.gap=number(1,99999999,100)
        f=self.form
        f.addRow("动作类型",self.kind)
        f.addRow("物理坐标",row(label("X"),self.x,label("Y"),self.y))
        f.addRow(btn("屏幕取点   ·   左键确定，右键或 Esc 取消",self.pick,"","target"))
        f.addRow("按键",self.button)
        f.addRow("物理键",self.key)
        f.addRow("方向",self.axis)
        f.addRow("滚动量",self.delta)
        f.addRow("等待 (ms)",self.duration)
        f.addRow("按住 (ms)",self.hold)
        f.addRow("双击间隔 (ms)",self.gap)
        self.footer()
        self.kind.currentIndexChanged.connect(self.toggle)
        self.toggle()

    def toggle(self):
        self.t=list(ACTIONS)[self.kind.currentIndex()]
        t=self.t
        mouse=t in ("down","up","click","double")
        xy=mouse or t in ("move","wheel")
        for i,b in enumerate((xy,xy,mouse,t.startswith("key") or t=="tap",t=="wheel",t=="wheel",t=="wait",t in ("click","double","tap"),t=="double"),1):
            self.form.setRowVisible(i,b)
        QTimer.singleShot(0,self.adjustSize)

    def pick(self):
        try:
            p=pick_point(self)
        except OSError as e:
            return warn(self,"无法访问当前输入桌面，请检查权限。\n"+str(e))
        if p:
            self.x.setValue(p[0])
            self.y.setValue(p[1])

    def accept(self):
        t=self.t
        if t=="wait":
            data=dict(duration_us=round(self.duration.value()*1000))
        elif t=="tap" or t.startswith("key"):
            data=self.key.value
            if not data:
                return warn(self,"请先选择按键")
        else:
            if min(self.x.value(),self.y.value())==-1000000:
                return warn(self,"无法读取系统指针，请手动填写坐标或检查当前输入桌面权限。")
            data=dict(x=self.x.value(),y=self.y.value())
            if t=="wheel":
                if not self.delta.value():
                    return warn(self,"滚动量不能为零")
                data.update(horizontal=bool(self.axis.currentIndex()),delta=self.delta.value())
            elif t!="move":
                data["button"]=list(BUTTONS)[self.button.currentIndex()]
        if t in ("tap","click","double"):
            k="key_" if t=="tap" else ""
            seq=[dict(data,type=k+"down"),dict(type="wait",duration_us=round(self.hold.value()*1000)),dict(data,type=k+"up")]
            if not self.hold.value():
                seq.pop(1)
            self.items=seq+[dict(type="wait",duration_us=self.gap.value()*1000)]+[a.copy() for a in seq] if t=="double" else seq
        else:
            self.items=[dict(data,type=t)]
        super().accept()


class StepDialog(Dialog):
    def __init__(self,parent,a,events):
        super().__init__(parent,"选择事件" if a["type"]=="event" else "暂停")
        self.pause=a["type"]=="pause"
        if self.pause:
            self.d=number(.001,10**12,a.get("duration_ms",1000)/1000,3)
            self.units=combo(["秒","毫秒"])
            self.form.addRow("暂停时长",row(self.d,self.units))
        else:
            search=QLineEdit()
            search.setPlaceholderText("搜索已保存事件")
            self.list=QListWidget()
            for e in events:
                w=QListWidgetItem(f'{e["name"]}  ·  ID {e["id"]}',self.list)
                w.setData(Qt.UserRole,e["id"])
                if e["id"]==a.get("event_id"):
                    self.list.setCurrentItem(w)
            self.list.itemDoubleClicked.connect(self.accept)
            self.form.addRow(search)
            self.form.addRow(self.list)
            search.textChanged.connect(self.filter)
        self.footer()

    def filter(self,q):
        for i in range(self.list.count()):
            w=self.list.item(i)
            w.setHidden(q.casefold() not in w.text().casefold())

    def accept(self):
        if self.pause:
            ms=self.d.value()*UNITS[self.units.currentText()]
            if abs(round(ms)-ms)>1e-6 or not 1<=round(ms)<=10**12:
                return warn(self,"暂停须为正整数毫秒")
            self.items=[dict(type="pause",duration_ms=round(ms))]
        else:
            item=self.list.currentItem()
            if not item or item.isHidden():
                return warn(self,"请先选中已保存的事件")
            self.items=[dict(type="event",event_id=item.data(Qt.UserRole))]
        super().accept()


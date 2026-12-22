"""MacroTool desktop shell."""
from time import monotonic
from bisect import bisect_right
from summary import Span, summarize
from ui_controls import *


def describe(a, events):
    t=a["type"]
    if t=="pause":
        return "clock","暂停",f'{a["duration_ms"]} ms'
    if t=="event":
        uid=a["event_id"]
        return "play",events[uid]["name"] if uid in events else "事件不存在",f"ID {uid}"
    if t=="wait":
        return "clock","等待",("%.3f"%(a["duration_us"]/1000)).rstrip('0').rstrip('.')+" ms"
    if "vk" in a:
        return "key",ACTIONS[t],win.key_name(a)
    name=ACTIONS[t].replace("鼠标",BUTTONS.get(a.get("button"),"鼠标"))
    if t=="wheel":
        name=("水平" if a["horizontal"] else "垂直")+f' {a["delta"]:+}'
    return "mouse",name,f'X {a["x"]}   Y {a["y"]}'


def ms(us):
    return f"{us/1000:.3f}".rstrip("0").rstrip(".")+" ms"


def summary_text(rows, span):
    a,b=rows[span.start],rows[span.end-1]
    kind=span.kind
    if kind=="tap":
        return "key",win.key_name(a)+" 敲击","按住 "+ms(span.us)
    button=BUTTONS.get(a.get("button"),"")
    if kind in ("drag","endpoints","move"):
        name={"drag":"拖动","endpoints":"拖动（仅端点）","move":"移动"}[kind]
        return "mouse",button+name+"  "+ms(span.us),f'({a["x"]}, {a["y"]}) → ({b["x"]}, {b["y"]})'
    xy=f'X {a["x"]}   Y {a["y"]}'
    if kind=="double":
        return "mouse",button+"双击",f"{xy}   {ms(span.us)} / {ms(span.gap)} / {ms(span.second)}"
    return "mouse",button+("单击" if kind=="click" else "长按"),xy+"   按住 "+ms(span.us)


class Details(QAbstractTableModel):
    def __init__(self):
        super().__init__()
        self.rows=[]
        self.events={}
        self.spans=None
        self.anchor=None

    def remap(self,compact):
        self.spans=None
        if compact:
            tolerance=tuple(max(0,user.GetSystemMetrics(i)//2) for i in (36,37))
            self.spans=summarize(self.rows,user.GetDoubleClickTime(),tolerance)

    def span(self,i):
        return self.spans[i] if self.spans is not None else Span(i,i+1)

    def visual(self,raw):
        if self.spans is None or raw<0:
            return raw
        return bisect_right(self.spans,raw,key=lambda s:s.end)

    def rowCount(self,parent=QModelIndex()):
        return len(self.rows if self.spans is None else self.spans)

    def columnCount(self,parent=QModelIndex()):
        return 4

    def data(self,index,role):
        if not index.isValid() or index.row()>=self.rowCount():
            return
        span=self.span(index.row())
        a=self.rows[span.start]
        c=index.column()
        if role in (Qt.DecorationRole,Qt.DisplayRole,Qt.ToolTipRole):
            parts=summary_text(self.rows,span) if span.kind else describe(a,self.events)
            if role==Qt.DecorationRole:
                if c==0:
                    return icon(parts[0],GOLD)
                if c==2 and "x" in a:
                    return icon("target")
                if c==3:
                    return icon("delete")
            if role==Qt.DisplayRole and c<2:
                return parts[1+c]
            if role==Qt.ToolTipRole:
                info="  ".join(parts[1:])+"\n双击编辑"
                if "vk" in a:
                    info+=f' · VK {a["vk"]} SC {a["scan"]} 扩展 {int(a["extended"])}'
                return [info,info,"定位预览" if "x" in a else "","删除"][c]
        if role==Qt.FontRole and c==1 and "vk" not in a:
            return QFont("Consolas")
        if role==Qt.ForegroundRole and a["type"]=="event" and a["event_id"] not in self.events:
            return QColor("#ff9684")


class Table(QTableView):
    moved=Signal(int,int)

    def __init__(self):
        super().__init__()
        self.setSelectionBehavior(QAbstractItemView.SelectRows)
        self.setSelectionMode(QAbstractItemView.SingleSelection)
        self.setShowGrid(False)
        self.horizontalHeader().hide()
        self.verticalHeader().setDefaultSectionSize(34)
        self.verticalHeader().setFixedWidth(46)
        self.setEditTriggers(QAbstractItemView.NoEditTriggers)
        self.setIconSize(QSize(16,16))
        self.drag=False

    def mousePressEvent(self,e):
        self.start=self.rowAt(int(e.position().y()))
        super().mousePressEvent(e)

    def mouseReleaseEvent(self,e):
        end=self.rowAt(int(e.position().y()))
        super().mouseReleaseEvent(e)
        if self.drag and self.start>=0 and end>=0 and end!=self.start:
            self.moved.emit(self.start,end)


class Bar(QWidget):
    stop=Signal()

    def __init__(self):
        super().__init__(None,Qt.Tool|Qt.FramelessWindowHint|Qt.WindowStaysOnTopHint|Qt.WindowDoesNotAcceptFocus)
        self.setAttribute(Qt.WA_ShowWithoutActivating)
        self.setObjectName("bar")
        self.setWindowTitle("MacroTool")
        self.info=label("","status")
        self.info.setFixedWidth(212)
        h=row(label("⠿"),self.info,btn("停止",self.stop.emit,"stop","stop"))
        self.setLayout(h)
        h.setContentsMargins(8,4,5,4)
        self.adjustSize()

    def mousePressEvent(self,e):
        self.windowHandle().startSystemMove()

    def closeEvent(self,e):
        self.stop.emit()
        super().closeEvent(e)

    def place(self,points):
        for screen in QApplication.screens():
            s=screen.geometry().topLeft()
            d=screen.devicePixelRatio()
            g=screen.availableGeometry().adjusted(12,12,-12,-12)
            for y in [g.y(),g.bottom()-self.height(),*range(g.y()+self.height(),g.bottom()-self.height(),self.height())]:
                for x in range(g.right()-self.width(),g.x()-1,-self.width()):
                    l,t=s.x()+(x-s.x())*d,s.y()+(y-s.y())*d
                    if not any(l-2<=px<=l+self.width()*d+2 and t-2<=py<=t+self.height()*d+2 for px,py in points):
                        self.setScreen(screen)
                        self.move(x,y)
                        self.show()
                        return
        raise ValueError("停止条没有安全位置，请减少覆盖全屏的点击位置")


class Window(QMainWindow):
    def __init__(self,service):
        super().__init__()
        self.s=service
        self.p=service.settings
        self.u=self.p["ui"]
        self.mode=""
        self.dirty=False
        self.loading=True
        self.covers=[]
        self.settings_error=""
        self.quitting=False
        self.bar=Bar()
        self.bar.stop.connect(self.stop)
        self.timer=QTimer(self)
        self.timer.timeout.connect(self.tick)
        self.auto=QTimer(self,singleShot=True)
        self.auto.timeout.connect(self.persist)
        self.preview_timer=QTimer(self,singleShot=True)
        self.preview_timer.timeout.connect(self.uncover)
        app=QApplication.instance()
        app.installEventFilter(self)
        app.setStyle("Fusion")
        palette=app.palette()
        for role,color in [(QPalette.Window,"#292929"),(QPalette.Button,"#444"),(QPalette.Base,"#222"),(QPalette.Highlight,GOLD),(QPalette.WindowText,"#eee"),(QPalette.Text,"#eee"),(QPalette.ButtonText,"#eee")]:
            palette.setColor(role,QColor(color))
        app.setPalette(palette)
        app.setStyleSheet(STYLE+"QWidget#bar {background:#292929} QHeaderView::section {background:#2e2e2e;color:#aaa;border:none}")
        self.setWindowTitle("MacroTool")
        self.setMinimumHeight(460)
        self.setWindowFlag(Qt.FramelessWindowHint)
        self.pin=Check("置顶")
        self.pin.setChecked(bool(self.u.get("pin")))
        self.setWindowFlag(Qt.WindowStaysOnTopHint,self.pin.isChecked())
        self.pin.toggled.connect(self.pin_window)
        self.prefs=btn("设置",self.preferences,"flat","prefs")
        self.status=label("就绪","status")
        self.status.setMinimumWidth(50)
        self.status.setSizePolicy(QSizePolicy.Ignored,QSizePolicy.Preferred)
        logo=label("")
        logo.setPixmap(QIcon(str(Path(__file__).parent/"assets/MacroTool.png")).pixmap(QSize(28,28),self.devicePixelRatioF()))
        base=QWidget()
        self.setCentralWidget(base)
        v=QVBoxLayout(base)
        v.setContentsMargins(14,8,14,8)
        v.setSpacing(10)
        top=row(logo,label(" MacroTool    ","title"),self.status,self.pin,self.prefs,
                        btn("",self.showMinimized,"flat","min","最小化"),btn("",self.zoom,"flat","max","最大化 / 还原"),
                        btn("",self.close,"flat","close","关闭"))
        top.setStretch(2,1)
        v.addLayout(top)
        self.tabs=[btn("事件列表",lambda:self.switch("events")),btn("执行链",lambda:self.switch("chains"))]
        for b in self.tabs:
            b.setCheckable(True)
            b.setFixedWidth(112)
        self.split=QSplitter()
        self.split.setHandleWidth(10)
        self.config()
        self.library()
        self.editor()
        self.split.setChildrenCollapsible(False)
        self.split.setStretchFactor(2,1)
        self.split.splitterMoved.connect(self.schedule)
        self.split.splitterMoved.connect(lambda *_:self.fit_view())
        v.addLayout(row(*self.tabs,None,
                        btn("运行配置",lambda:self.sidebar.setVisible(not self.sidebar.isVisible()),"","prefs")))
        v.addWidget(self.split)
        self.play_btn=btn("",self.play,"primary","play")
        self.play_btn.setStyleSheet("min-height:34px;max-height:34px")
        self.play_btn.setFixedHeight(44)
        self.play_btn.setSizePolicy(QSizePolicy.Expanding,QSizePolicy.Fixed)
        v.addLayout(row(self.play_btn,QSizeGrip(self)))
        rect=app.primaryScreen().availableGeometry()
        g=self.u.get("geometry")
        restored=False
        if isinstance(g,list) and len(g)==4 and all(type(x)==int and abs(x)<100000 for x in g):
            old=QRect(*g)
            for screen in app.screens():
                if screen.availableGeometry().contains(old):
                    rect=old
                    restored=True
                    break
        self.resize(min(rect.width(),1120 if not restored else rect.width()),min(rect.height(),740 if not restored else rect.height()))
        self.move(rect.center()-self.rect().center())
        sizes=self.u.get("widths")
        self.split.setSizes(sizes if isinstance(sizes,list) and len(sizes)==3 and all(type(x)==int and 0<x<100000 for x in sizes) else [264,250,552])
        if self.width()<940:
            self.sidebar.hide()
        if self.u.get("library_id")!=service.lib["library_id"]:
            self.u.update(events=None,chains=None,library_id=service.lib["library_id"])
        self.group=""
        self.switch("chains" if self.u.get("page")=="chains" else "events")
        service.hotkey.connect(self.command)
        if service.conflicts:
            self.status.setText("快捷键冲突，请打开设置查看")

    def config(self):
        self.sidebar=QScrollArea()
        self.sidebar.setWidgetResizable(True)
        self.sidebar.setMinimumWidth(249)
        self.split.addWidget(self.sidebar)
        w,v=panel()
        self.sidebar.setWidget(w)
        self.target=label("","status")
        self.target.setSizePolicy(QSizePolicy.Ignored,QSizePolicy.Fixed)
        v.addWidget(self.target)
        v.addWidget(label("轮间隔","title"))
        self.parts=[number(0,n) for n in (2777777,59,59,999)]
        for b,s in zip(self.parts,("时","分","秒","毫秒")):
            b.setToolTip(s)
            b.setAlignment(Qt.AlignCenter)
            b.setMinimumWidth(39)
            b.setSizePolicy(QSizePolicy.Ignored,QSizePolicy.Fixed)
        v.addLayout(row(*self.parts))
        h=row(*[label(t,"muted") for t in ["时","分","秒","毫秒"]])
        for i in range(4):
            h.itemAt(i).widget().setAlignment(Qt.AlignCenter)
        v.addLayout(h)
        self.jitter=number(0,10**13,0,1)
        self.speed=combo(["0.25","0.5","1","1.5","2","5","10"])
        self.speed.setEditable(True)
        self.speed.setInsertPolicy(QComboBox.NoInsert)
        self.delay=number(0,10**10,0,3)
        for title,control,suffix in (("随机 ±",self.jitter,"ms"),("倍速",self.speed,"×"),("倒计时",self.delay,"秒")):
            h=row(label(title),control,label(suffix))
            h.itemAt(0).widget().setFixedWidth(56)
            h.itemAt(2).widget().setFixedWidth(22)
            h.setStretch(1,1)
            v.addLayout(h)
        v.addSpacing(4)
        v.addWidget(label("持续时间","title"))
        self.mode_box=combo(["按完整轮数","按实际时长","手动停止"])
        self.count=number(1,10**13,1,1)
        self.duration=number(.000000001,10**13,1,9)
        self.unit=combo(UNITS.keys())
        for n in (self.duration,self.delay,self.jitter,self.count):
            n.setSizePolicy(QSizePolicy.Ignored,QSizePolicy.Fixed)
            n.setMinimumWidth(78)
        v.addWidget(self.mode_box)
        h=row(self.count,label("轮"))
        h.setStretch(0,1)
        v.addLayout(h)
        v.addLayout(row(self.duration,self.unit))
        self.caps=QWidget()
        layout=QVBoxLayout(self.caps)
        layout.setContentsMargins(0,8,0,4)
        layout.addWidget(label("捕获设置","title"))
        for k,t in zip(("buttons","wheel","keyboard","move"),("鼠标按键","滚轮","键盘","鼠标移动与拖动轨迹")):
            cb=Check(t)
            cb.setChecked(self.p["capture"][k])
            cb.toggled.connect(partial(self.capture,k))
            layout.addWidget(cb)
        v.addWidget(self.caps)
        v.addStretch()
        for n in [*self.parts,self.jitter,self.count,self.duration,self.delay]:
            n.valueChanged.connect(self.changed)
        for n in [self.unit,self.speed,self.mode_box]:
            n.currentTextChanged.connect(self.changed)

    def library(self):
        self.middle,v=panel()
        self.split.addWidget(self.middle)
        self.middle.setMinimumWidth(216)
        self.search=QLineEdit()
        self.search.setPlaceholderText("搜索名称或 ID")
        self.search.textChanged.connect(self.filter)
        v.addLayout(row(self.search,btn("新建",self.new,"","plus")))
        self.list=QListWidget()
        self.list.setSpacing(2)
        self.list.currentRowChanged.connect(self.select)
        v.addWidget(self.list)
        self.library_tools=QWidget()
        h=row(btn("复制",self.copy),btn("删除",self.remove),
                        btn("",lambda:self.sort(-1),"","up","上移条目"),btn("",lambda:self.sort(1),"","down","下移条目"))
        h.setContentsMargins(0,0,0,0)
        self.library_tools.setLayout(h)
        v.addWidget(self.library_tools)

    def editor(self):
        w,v=panel()
        self.split.addWidget(w)
        w.setMinimumWidth(390)
        self.rec=btn("开始录制",self.record,"record","record")
        self.redo=btn("重新录制",lambda:self.record("redo"))
        self.append=btn("追加录制",lambda:self.record("append"))
        self.rec.setSizePolicy(QSizePolicy.Expanding,QSizePolicy.Fixed)
        self.event_add=btn("添加事件",lambda:self.edit(kind="event"),"record","plus")
        self.pause_add=btn("插入暂停",lambda:self.edit(kind="pause"),"","clock")
        for b in (self.event_add,self.pause_add):
            b.setSizePolicy(QSizePolicy.Expanding,QSizePolicy.Fixed)
        v.addLayout(row(self.rec,self.redo,self.append,self.event_add,self.pause_add))
        self.caption=label("")
        self.name=QLineEdit()
        self.name.setPlaceholderText("输入名称，点击保存即可新建或重命名")
        self.name.textEdited.connect(self.edited)
        self.save_btn=btn("保存",self.save,"","save")
        self.save_btn.setFixedHeight(self.name.sizeHint().height())
        self.save_btn.setShortcut(QKeySequence.Save)
        v.addLayout(row(self.caption,self.name,self.save_btn))
        self.model=Details()
        self.table=Table()
        self.table.setModel(self.model)
        self.table.horizontalHeader().setSectionResizeMode(0,QHeaderView.Stretch)
        for i,n in enumerate((140,32,32),1):
            self.table.setColumnWidth(i,n)
        self.table.clicked.connect(self.clicked)
        self.table.doubleClicked.connect(lambda i:self.edit(i.row()) if i.column()<2 else None)
        self.table.moved.connect(self.move_row)
        self.empty=label("","muted")
        self.empty.setAlignment(Qt.AlignCenter)
        self.empty.setAttribute(Qt.WA_TransparentForMouseEvents)
        QVBoxLayout(self.table.viewport()).addWidget(self.empty)
        self.total=label("","title")
        self.add=btn("添加",self.edit,"","plus")
        self.duplicate=btn("复制",self.duplicate_step)
        self.toolbar=QWidget()
        h=row(self.add,self.duplicate,btn("编辑",self.edit_current),btn("",lambda:self.shift(-1),"","up","上移"),
              btn("",lambda:self.shift(1),"","down","下移"),btn("清空",self.clear))
        h.setContentsMargins(0,0,0,0)
        self.toolbar.setLayout(h)
        self.toggle=btn("",self.toggle_view)
        self.total.setSizePolicy(QSizePolicy.Ignored,QSizePolicy.Preferred)
        self.total.setMinimumWidth(72)
        tools=row(self.total,self.toggle,self.toolbar)
        tools.setStretch(0,1)
        v.addLayout(tools)
        v.addWidget(self.table)


    def eventFilter(self,obj,e):
        if e.type()==QEvent.Resize and obj is getattr(self,"table",None):
            self.fit_view()
        if self.mode and e.type() in (QEvent.KeyPress,QEvent.KeyRelease,QEvent.ShortcutOverride):
            if isinstance(obj,QWidget) and obj.window() in (self,self.bar):
                e.accept()
                return True
        return False

    def pin_window(self,value):
        self.setWindowFlag(Qt.WindowStaysOnTopHint,value)
        self.show()
        self.schedule()

    def zoom(self):
        self.showNormal() if self.isMaximized() else self.showMaximized()

    def mouseDoubleClickEvent(self,e):
        if e.position().y()<48:
            self.zoom()

    def mousePressEvent(self,e):
        if e.position().y()<48:
            self.windowHandle().startSystemMove()

    def resizeEvent(self,e):
        self.fit_view()
        self.schedule()

    def moveEvent(self,e):
        self.schedule()

    def schedule(self,*args):
        if not self.loading:
            self.auto.start(450)

    def persist(self):
        self.auto.stop()
        self.u.update(pin=self.pin.isChecked(),page=self.group)
        if not self.isMinimized() and not self.isMaximized():
            self.u["geometry"]=list(self.geometry().getRect())
        widths=self.split.sizes()
        if all(widths):
            self.u["widths"]=widths
        try:
            self.s.save_settings()
        except Exception as exc:
            if self.settings_error!=str(exc):
                self.settings_error=str(exc)
                warn(self,exc)

    def capture(self,k,val):
        self.p["capture"][k]=val
        self.schedule()

    def preferences(self):
        self.dialog(Preferences(self,self.s))
        self.status.setText("就绪" if not self.s.conflicts else "快捷键冲突")

    def dialog(self,d):
        self.uncover()
        self.s.mute(True)
        try:
            return d.exec()
        finally:
            d.deleteLater()
            self.s.mute(False)

    def ask(self,msg,yes="确定",discard=False):
        d=QMessageBox(self)
        d.setWindowTitle("MacroTool")
        d.setTextFormat(Qt.PlainText)
        d.setText(msg)
        y=d.addButton(yes,QMessageBox.AcceptRole)
        n=d.addButton("放弃",QMessageBox.DestructiveRole) if discard else None
        d.setDefaultButton(d.addButton("取消",QMessageBox.RejectRole))
        self.dialog(d)
        return 1 if d.clickedButton()==y else 2 if discard and d.clickedButton()==n else 0

    def protect(self):
        if not self.dirty:
            return True
        result=self.ask("当前更改尚未保存，是否保存？","保存",True)
        return result==2 or (result==1 and self.save())

    def changed(self,*args):
        if self.loading:
            return
        self.enabled_mode()
        if self.uid or self.name.text() or self.model.rows:
            self.edited()
        try:
            self.p["defaults"][self.group]=self.run_config()
            self.schedule()
        except ValueError:
            pass

    def enabled_mode(self):
        self.count.setEnabled(self.mode_box.currentIndex()==0)
        self.duration.setEnabled(self.mode_box.currentIndex()==1)
        self.unit.setEnabled(self.mode_box.currentIndex()==1)

    def run_config(self):
        try:
            speed=float(self.speed.currentText())
            if not 0<speed<=1e100:
                raise ValueError()
        except ValueError:
            raise ValueError("请输入有效的正数倍速")
        ms=round(self.duration.value()*UNITS[self.unit.currentText()])
        if not 0<ms<=10**13:
            raise ValueError("时长应在 1 到 10¹³ 毫秒之间")
        if not self.count.value().is_integer() or not self.jitter.value().is_integer():
            raise ValueError("轮数与随机偏差须为整数")
        return dict(mode=("count","time","manual")[self.mode_box.currentIndex()],
                    interval_ms=sum(w.value()*n for w,n in zip(self.parts,reversed(UNITS.values()))),
                    jitter_ms=round(self.jitter.value()),speed=speed,count=round(self.count.value()),
                    duration_ms=ms,unit=self.unit.currentText(),countdown_ms=round(self.delay.value()*1000))

    def switch(self,group):
        if group!=self.group and self.protect():
            self.uncover()
            self.group=group
            self.chain=group=="chains"
            self.field="steps" if self.chain else "actions"
            self.title="执行链" if self.chain else "事件"
            self.counter="next_chain_id" if self.chain else "next_event_id"
            for b in (self.rec,self.redo,self.append,self.add,self.caps):
                b.setVisible(not self.chain)
            for b in (self.event_add,self.pause_add,self.duplicate):
                b.setVisible(self.chain)
            self.toggle.setVisible(not self.chain)
            self.caption.setText(self.title+"名称")
            self.rebuild(self.u.get(group))
        self.tabs[0].setChecked(not self.chain)
        self.tabs[1].setChecked(self.chain)

    @property
    def entries(self):
        return self.s.lib[self.group]

    def rebuild(self,uid):
        self.loading=True
        self.search.clear()
        self.list.clear()
        self.model.events={e["id"]:e for e in self.s.lib["events"]}
        times={u:sum(a.get("duration_us",0) for a in e["actions"])/1e6 for u,e in self.model.events.items()}
        selected=None
        for e in self.entries:
            rows=e[self.field]
            speed=e.get("run",self.p["defaults"][self.group])["speed"]
            if self.chain:
                lost=sum(1 for a in rows if "event_id" in a and a["event_id"] not in times)
                seconds=sum(times.get(a.get("event_id"),0)/speed+a.get("duration_ms",0)/1000 for a in rows)
                desc=f"{len(rows)} 步 · {lost} 失效 · "+("时长未知" if lost else f"{seconds:.3f} s")
            else:
                lost=False
                desc=f'{len(rows)} 动作 · {times[e["id"]]/speed:.3f} s'
            item=QListWidgetItem(f'{e["name"]}   #{e["id"]}\n{desc}',self.list)
            item.setSizeHint(QSize(1,58))
            item.setToolTip(item.text())
            if lost:
                item.setForeground(QColor("#ff9684"))
            if uid==e["id"]:
                selected=e
                self.list.setCurrentItem(item)
        self.load(selected)

    def filter(self,q):
        for i in range(self.list.count()):
            w=self.list.item(i)
            w.setHidden(q.casefold() not in w.text().casefold())

    def select(self,i):
        if self.loading or i<0:
            return
        uid=self.entries[i]["id"]
        if self.protect():
            self.loading=True
            self.list.setCurrentRow(next(i for i,e in enumerate(self.entries) if e["id"]==uid))
            self.load(self.entries[self.list.currentRow()])
        else:
            self.loading=True
            self.list.setCurrentRow(self.index())
            self.loading=False

    def index(self):
        return next((i for i,e in enumerate(self.entries) if e["id"]==self.uid),-1)

    def load(self,e=None,draft=False):
        self.loading=True
        self.uid=e["id"] if e else None
        self.u[self.group]=self.uid
        self.name.setText(e["name"] if e else self.title+" "+str(self.s.lib[self.counter]) if draft else "")
        self.model.beginResetModel()
        self.model.rows=list(e[self.field]) if e else []
        self.model.remap(not self.chain and not self.u.get("full",False))
        self.model.endResetModel()
        r=(e or {}).get("run",self.p["defaults"][self.group])
        ms=r["interval_ms"]
        for w,n in zip(self.parts,reversed(UNITS.values())):
            value,ms=divmod(ms,n)
            w.setValue(value)
        self.jitter.setValue(r["jitter_ms"])
        self.speed.setCurrentText(str(r["speed"]))
        self.mode_box.setCurrentIndex(("count","time","manual").index(r["mode"]))
        self.count.setValue(r["count"])
        self.duration.setValue(r["duration_ms"]/UNITS[r["unit"]])
        self.unit.setCurrentText(r["unit"])
        self.delay.setValue(r["countdown_ms"]/1000)
        self.enabled_mode()
        self.dirty=False
        self.loading=False
        self.status.setText("就绪")
        self.refresh()
        self.schedule()

    def new(self):
        if self.protect():
            self.loading=True
            self.list.setCurrentRow(-1)
            self.load(draft=True)
            self.name.setFocus()
            self.name.selectAll()

    def current(self):
        saved=self.entries[self.index()] if self.uid else {}
        return {**saved,"id":self.uid or self.s.lib[self.counter],"name":self.name.text(),
                self.field:self.model.rows,"run":self.run_config()}

    def commit(self,entries,uid):
        try:
            self.s.save_library(dict(self.s.lib,**{self.group:entries}))
        except Exception as exc:
            warn(self,exc)
            return False
        self.rebuild(uid)
        self.status.setText("已保存")
        return True

    def save(self):
        if not self.name.text().strip():
            warn(self,"请填写"+self.title+"名称")
            return False
        try:
            e=self.current()
        except ValueError as exc:
            warn(self,exc)
            return False
        entries=self.entries.copy()
        if self.uid:
            entries[self.index()]=e
        else:
            entries.append(e)
        return self.commit(entries,e["id"])

    def copy(self):
        if self.uid and self.protect():
            e=self.entries[self.index()]
            copy=dict(e,name=e["name"]+" 副本",id=self.s.lib[self.counter])
            self.commit(self.entries+[copy],copy["id"])

    def remove(self):
        if not self.uid:
            return
        affected=[] if self.chain else [f'「{c["name"]}」第 {i} 步' for c in self.s.lib["chains"] for i,a in enumerate(c["steps"],1) if a.get("event_id")==self.uid]
        msg=f'确认删除「{self.entries[self.index()]["name"]}」及当前编辑？'
        if affected:
            msg+="\n以下引用将失效\n"+"\n".join(affected)
        if self.ask(msg,"仍然删除" if affected else "删除"):
            self.commit([e for e in self.entries if e["id"]!=self.uid],None)

    def sort(self,delta):
        i=self.index()
        if i>=0 and 0<=i+delta<len(self.entries) and self.protect():
            entries=self.entries.copy()
            entries.insert(i+delta,entries.pop(i))
            self.commit(entries,self.uid)

    def edited(self,*args):
        self.dirty=True
        self.status.setText("未保存")
        self.refresh()

    def refresh(self):
        count=len(self.model.rows)
        self.library_tools.setEnabled(bool(self.uid))
        self.total.setToolTip(f"显示 {self.model.rowCount()} 行 · 原始 {count} 条")
        self.toggle.setEnabled(not self.mode)
        self.fit_view()
        self.target.setText(self.title+"  /  "+(self.name.text() or "新建"))
        self.empty.setText("添加已保存的事件，或插入暂停" if self.chain else "开始录制，或手动添加第一个动作")
        self.empty.setVisible(not count)
        self.play_btn.setEnabled(self.mode=="play" or (not self.mode and count>0))
        self.save_btn.setEnabled(not self.mode and bool(self.uid or self.dirty or self.name.text()))
        for w in (self.redo,self.append):
            w.setEnabled(not self.mode and count>0)
        self.play_btn.setText("停止执行" if self.mode=="play" else "执行整条链" if self.chain else "执行所选事件")
        self.table.drag=bool(self.chain and not self.mode)

    def fit_view(self):
        if not hasattr(self,"toggle") or not hasattr(self,"chain"):
            return
        compact=self.model.spans is not None
        if compact and self.table.width()>540:
            self.total.setText(f"动作明细 {self.model.rowCount()} 行 · {len(self.model.rows)} 动作")
        else:
            self.total.setText(("步骤 " if self.chain else "动作明细 ")+str(self.model.rowCount()))
        action="显示" if compact else "隐藏"
        self.toggle.setToolTip(action+"完整信息")
        self.toggle.setText(action+"完整信息" if self.table.width()>502 else ("展开" if compact else "简化"))
        width=min(280,max(170,self.table.width()-265)) if compact else 150
        if self.table.columnWidth(1)!=width:
            self.table.setColumnWidth(1,width)

    def remap(self,compact,raw=None):
        i=self.table.currentIndex().row()
        if raw is None and 0<=i<self.model.rowCount():
            span=self.model.span(i)
            raw=span.start
            anchor=self.model.anchor
            if anchor and span.start<=anchor[0]<span.end and self.model.rows[anchor[0]] is anchor[1]:
                raw=anchor[0]
            self.model.anchor=(raw,self.model.rows[raw]) if compact else None
        top=self.table.rowAt(0)
        first=self.model.span(top).start if 0<=top<self.model.rowCount() else 0
        self.model.beginResetModel()
        self.model.remap(compact)
        self.model.endResetModel()
        if raw is not None and raw<len(self.model.rows):
            self.table.selectRow(self.model.visual(raw))
        if first<len(self.model.rows):
            self.table.scrollTo(self.model.index(self.model.visual(first),0),QAbstractItemView.PositionAtTop)
        self.refresh()

    def toggle_view(self):
        if self.chain or self.mode:
            return
        self.u["full"]=not self.u.get("full",False)
        self.remap(not self.u["full"])
        self.schedule()

    def clicked(self,i):
        if self.mode or not i.isValid():
            return
        span=self.model.span(i.row())
        a=self.model.rows[span.start]
        if i.column()==2 and "x" in a:
            if span.kind in ("drag","endpoints","move"):
                menu=QMenu(self)
                first=menu.addAction("预览起点")
                last=menu.addAction("预览终点")
                choice=menu.exec(QCursor.pos())
                if choice is None:
                    return
                if choice==last:
                    a=self.model.rows[span.end-1]
            self.preview(a)
        if i.column()==3:
            self.change(span.start,span.end-span.start,[])

    def change(self,i,n,rows):
        self.model.beginResetModel()
        self.model.rows[i:i+n]=rows
        self.model.remap(self.model.spans is not None)
        self.model.endResetModel()
        if not self.name.text() and not self.uid:
            self.name.setText(self.title+" "+str(self.s.lib[self.counter]))
        if self.model.rows:
            self.table.selectRow(self.model.visual(min(i+max(len(rows)-1,0),len(self.model.rows)-1)))
        self.edited()

    def move_row(self,i,j):
        if self.mode or not (0<=i<self.model.rowCount() and 0<=j<self.model.rowCount()):
            return
        a,b=self.model.span(i),self.model.span(j)
        self.model.beginResetModel()
        rows=self.model.rows
        part=rows[a.start:a.end]
        del rows[a.start:a.end]
        dest=b.end-len(part) if j>i else b.start
        rows[dest:dest]=part
        self.model.remap(self.model.spans is not None)
        self.model.endResetModel()
        self.table.selectRow(self.model.visual(dest))
        self.edited()

    def shift(self,n):
        i=self.table.currentIndex().row()
        self.move_row(i,i+n)

    def clear(self):
        if self.model.rows and self.ask("清空全部内容？","清空"):
            self.change(0,len(self.model.rows),[])

    def edit_current(self):
        i=self.table.currentIndex().row()
        if i>=0:
            self.edit(i)

    def duplicate_step(self):
        i=self.table.currentIndex().row()
        if i>=0:
            self.change(i+1,0,[self.model.rows[i].copy()])

    def edit(self,i=-1,kind=None):
        if self.mode:
            return
        selected=self.table.currentIndex().row()
        pos=self.model.span(selected).end if selected>=0 else len(self.model.rows)
        span=self.model.span(i) if i>=0 else Span(pos,pos)
        a=self.model.rows[span.start] if i>=0 else {}
        if span.kind:
            if (span.kind in ("click","hold","tap") and span.end-span.start<=3
                    and not any(r["type"]=="move" for r in self.model.rows[span.start:span.end])):
                a=dict(a,type="tap" if span.kind=="tap" else "click",hold_us=span.us)
            else:
                self.toggle_view()
                self.table.selectRow(span.start)
                self.table.scrollTo(self.model.index(span.start,0))
                return
        if self.chain:
            if (a.get("type") or kind)=="event" and not self.model.events:
                return warn(self,"请先在事件列表中保存一个事件")
            d=StepDialog(self,a or dict(type=kind),self.s.lib["events"])
        else:
            d=ActionDialog(self,a)
        if self.dialog(d):
            self.change(span.start,span.end-span.start,d.items)

    def uncover(self):
        self.preview_timer.stop()
        for w in self.covers:
            w.close()
            w.deleteLater()
        self.covers=[]

    def preview(self,a):
        self.uncover()
        try:
            if not any(l<=a["x"]<r and t<=a["y"]<b for l,t,r,b in win.screens()):
                return warn(self,"坐标已不在屏幕内，请双击该行重新取点")
            for s in QApplication.screens():
                w=Cover(s,None)
                self.covers.append(w)
                w.target(a["x"],a["y"])
                w.show()
            self.preview_timer.start(1000)
        except Exception as exc:
            self.uncover()
            warn(self,exc)


    def command(self,cmd):
        if QApplication.activeModalWidget():
            return
        if not self.mode:
            if cmd=="play" and self.play_btn.isEnabled():
                self.play()
            elif cmd=="record":
                self.record()
        elif self.mode=="record" and cmd=="finish":
            self.stop()

    def busy(self,mode):
        self.mode=mode
        for w in [self.sidebar,self.middle,self.toolbar,self.prefs,self.pin,self.name,self.event_add,self.pause_add,*self.tabs]:
            w.setEnabled(not mode)
        self.rec.setEnabled(mode!="play")
        self.rec.setText("停止录制" if mode=="record" else "开始录制")
        self.rec.setObjectName("stop" if mode=="record" else "record")
        self.rec.style().polish(self.rec)
        active=mode=="play"
        self.play_btn.setIcon(icon("stop") if active else icon("play","#241b13"))
        self.play_btn.setObjectName("stop" if active else "primary")
        self.play_btn.style().polish(self.play_btn)
        self.refresh()
        if mode:
            self.timer.start(30)
        else:
            self.timer.stop()
            self.bar.hide()

    def play(self):
        if self.mode=="play":
            return self.stop()
        if self.mode or not self.model.rows:
            return
        self.uncover()
        try:
            item=self.current()
            warning=self.s.check(item)
            if warning and not self.ask(warning,"继续"):
                return
            events=[self.model.events.get(a.get("event_id"),{}) for a in item["steps"]] if self.chain else [item]
            points={(a["x"],a["y"]) for e in events for a in e.get("actions",[]) if "x" in a and a["type"]!="move"}
            self.bar.info.setText("准备执行")
            if self.u.get("floating",True):
                self.bar.place(points)
            self.busy("play")
            self.s.play(item)
        except Exception as exc:
            self.busy("")
            warn(self,exc)

    def record(self,how="new"):
        if self.mode=="record":
            return self.stop()
        if self.mode:
            return
        if self.chain:
            self.switch("events")
            if self.chain:
                return
        if not any(self.p["capture"].values()):
            return warn(self,"请先开启至少一项捕获设置")
        if how=="new" and not self.protect():
            return
        if how=="redo" and not self.ask("重新录制将替换当前所有动作。","重新录制"):
            return
        self.uncover()
        self.previous=self.uid
        self.before=(self.model.rows,self.dirty) if how=="redo" else None
        self.how=how
        try:
            self.bar.info.setText("录制中")
            if self.u.get("floating",True):
                self.bar.place([])
            self.s.record()
        except Exception as exc:
            self.bar.hide()
            return warn(self,exc)
        if how=="new":
            self.loading=True
            self.list.setCurrentRow(-1)
            self.load(draft=True)
        elif how=="redo":
            self.model.beginResetModel()
            self.model.rows=[]
            self.model.remap(False)
            self.model.endResetModel()
        self.remap(False)
        self.started=monotonic()
        self.initial=len(self.model.rows)
        self.busy("record")
        self.table.scrollToBottom()
        self.tick()

    def ingest(self,rows):
        if rows:
            bar=self.table.verticalScrollBar()
            follow=bar.value()==bar.maximum()
            i=len(self.model.rows)
            self.model.beginInsertRows(QModelIndex(),i,i+len(rows)-1)
            self.model.rows.extend(rows)
            self.model.endInsertRows()
            if follow:
                self.table.scrollToBottom()
            self.dirty=True
            self.refresh()

    def stop(self):
        if self.mode=="play":
            self.s.stop()
        elif self.mode=="record":
            self.timer.stop()
            error=""
            try:
                self.ingest(self.s.end_record())
                error=self.s.warning
            except Exception as exc:
                error=str(exc)
            self.busy("")
            self.remap(not self.u.get("full",False))
            if len(self.model.rows)==self.initial:
                if self.how=="new":
                    self.rebuild(self.previous)
                elif self.how=="redo":
                    self.model.beginResetModel()
                    self.model.rows,self.dirty=self.before
                    self.model.remap(not self.u.get("full",False))
                    self.model.endResetModel()
                    self.refresh()
                self.status.setText("空录制已取消")
            else:
                self.status.setText("录制结束 · 请核对并保存")
                try:
                    self.s.check(self.current())
                except Exception as exc:
                    error=error or str(exc)
            self.before=None
            if error:
                warn(self,error)

    def tick(self):
        if self.mode=="record":
            self.ingest(self.s.drain())
            if self.mode!="record":
                return
            msg=f"录制中 · {monotonic()-self.started:.1f} 秒 · {len(self.model.rows)} 动作"
        elif self.mode=="play":
            running,msg,i,error=self.s.progress()
            i=self.model.visual(i)
            if i>=0 and self.table.currentIndex().row()!=i:
                self.table.selectRow(i)
                self.table.scrollTo(self.model.index(i,0))
            self.play_btn.setText("取消倒计时" if self.s.player.start is None else "停止执行")
            if not running:
                self.busy("")
                if error:
                    warn(self,error)
        else:
            return
        self.status.setText(msg)
        self.status.setToolTip(msg)
        self.bar.info.setText(self.bar.info.fontMetrics().elidedText(msg,Qt.ElideMiddle,self.bar.info.width()-2))
        self.bar.info.setToolTip(msg)

    def closeEvent(self,e):
        if self.mode:
            self.stop()
            if self.mode=="play":
                e.ignore()
                self.close_when_idle()
                return
        self.uncover()
        if not self.protect():
            e.ignore()
            return
        self.persist()
        self.bar.hide()
        QApplication.instance().removeEventFilter(self)
        self.s.shutdown()
        e.accept()

    def close_when_idle(self):
        if self.mode=="play":
            QTimer.singleShot(25,self.close_when_idle)
        else:
            self.close()


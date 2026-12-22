"""Render the Windows shell icon of the actual release, without a desktop capture."""
from pathlib import Path
from PySide6.QtCore import QFileInfo,Qt
from PySide6.QtGui import QFont,QPainter,QPixmap
from PySide6.QtWidgets import QApplication,QFileIconProvider

root=Path(__file__).resolve().parents[1]
exe=root/"dist/MacroTool/MacroTool.exe"
assert exe.is_file()
app=QApplication([])
icon=QFileIconProvider().icon(QFileInfo(str(exe)))
assert not icon.isNull()
canvas=QPixmap(440,360)
canvas.fill(Qt.GlobalColor.darkGray)
p=QPainter(canvas)
p.fillRect(canvas.rect(),Qt.GlobalColor.black)
icon.paint(p,108,30,224,224)
p.setPen(Qt.GlobalColor.white)
p.setFont(QFont("Segoe UI",15))
p.drawText(0,263,440,80,Qt.AlignmentFlag.AlignCenter,exe.name)
p.end()
assert canvas.save(str(root/"docs/images/exe.png"))

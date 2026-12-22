a = Analysis(['main.py'], datas=[('assets/MacroTool.ico','assets'),('assets/MacroTool.png','assets')], excludes=['tkinter','unittest'])
pyz = PYZ(a.pure)
exe = EXE(pyz, a.scripts, [], exclude_binaries=True, name='MacroTool',
          console=False, icon='assets/MacroTool.ico', version='version.txt', upx=False)
coll = COLLECT(exe, a.binaries, a.datas, name='MacroTool', upx=False)


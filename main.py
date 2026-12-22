import sys
from pathlib import Path

import win


def main():
    win.dpi()
    from PySide6.QtWidgets import QApplication, QMessageBox
    from PySide6.QtGui import QIcon
    from service import Service
    from ui import Window

    app = QApplication(sys.argv)
    app.setApplicationName("MacroTool")
    app.setWindowIcon(QIcon(str(Path(__file__).parent/"assets/MacroTool.ico")))
    root = Path(sys.executable if getattr(sys, "frozen", False) else __file__).resolve().parent
    service = None
    try:
        service = Service(root)
        window = Window(service)
        window.show()
        notices = service.library.warnings + [service.prefs.notice]
        if any(notices):
            from ui_controls import warn
            warn(window,"\n".join(notices))
        return app.exec()
    except Exception as exc:
        QMessageBox.critical(None, "MacroTool · 无法启动", str(exc))
        return 1
    finally:
        if service:
            service.shutdown()


if __name__ == "__main__":
    sys.exit(main())


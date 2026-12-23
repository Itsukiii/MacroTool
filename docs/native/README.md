# MacroTool 0.9.2 窗口回归

## 键盘简化

同一组 314 条合成动作在运行中的发布程序内显示为 17 行。[简化视图](keyboard.png)覆盖组合键、Shift 输入、共享 Ctrl、独立等待、鼠标、长序列及自动重复。[完整视图](keyboard-full.png)保留所有按下、抬起和等待。使用隔离目录的样例，未向外部程序发送样例按键。

## 核心界面同尺寸对照

下图左侧为 0.9.1，右侧为 0.9.2。两侧独立启动程序，用 PrintWindow 捕获原始客户区，按原像素尺寸并排，间隔 16 像素，无拉伸、修饰或网页重绘。点击原图可按实际大小核对细节。弹窗的系统标题栏未纳入客户区截图。

| 界面 | 同尺寸对照 | 0.9.1 原图 | 0.9.2 原图 |
| --- | --- | --- | --- |
| 事件列表 1198 × 780 DIP | [查看](compare-events.png) | [旧版](before/events.png) | [新版](events.png) |
| 设置 498 × 493 DIP | [查看](compare-settings.png) | [旧版](before/settings.png) | [新版](settings.png) |
| 关闭询问 440 × 177 DIP | [查看](compare-close.png) | [旧版](before/close.png) | [新版](close.png) |

## 真实程序窗口

- 由 tools/demo.ps1 在独立目录生成 6 个事件和 3 个事件组。「导出本周报表」含 37 条原始动作，覆盖单击、等待、键盘、滚轮、拖动、双击、连续移动等，另含长名称和重复引用。这个库仅用于显示，未执行其中的键鼠动作。
- [简化](events.png) · [完整](full.png) · [事件组](groups.png) · [空列表](empty.png) · [已置顶](pinned.png)
- [新增动作](add.png) · [编辑动作](edit.png) · [添加后](added.png) · [选择事件](choose.png) · [插入暂停](pause.png) · [下拉选项](dropdown.png)
- [执行状态](running.png) · [悬浮窗](floating.png) · [录制状态](recording.png) · [托盘菜单](tray.png)
- [最小](small.png) · [1027 × 749](compact.png) · [1198 × 780](events.png) · [1440 × 900](large.png) 各尺寸按 DIP 计。
- 真实窗口在 144 DPI 桌面运行。另用 MEASURE 版本模拟主窗口布局比例，[100%](layout-96.png)、[125%](layout-120.png)、[150%](layout-144.png)、[200%](layout-192.png)。该方法不更改系统缩放，不验证实际多屏 DPI 切换。

## 复现方式

Windows 11（10.0.26300）、Intel Core 5 220H、16 个逻辑处理器，CodexSandboxDesktop 隔离桌面，PowerShell 5.1。使用调试脚本的 .NET Framework 仅供测试，不是应用运行依赖。关闭所有 MacroTool 实例，在独立桌面从项目根目录执行。

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/verify.ps1 -Exe dist/MacroTool/MacroTool.exe -Record
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/profile.ps1 -Exe build/measure/MacroTool.exe
~~~

第一条命令复制单 EXE 到含中文与空格的测试目录，子进程 PATH 仅有 System32。默认会更新截图，-SkipMetrics 省略性能测量，-ScreensOnly 只运行示例库窗口截图。脚本使用定向 Win32 消息。-Record 开启真实监听，请只在无其他输入的独立桌面运行。省略此开关将跳过空录制。回放前只在副本中把所有事件替换为等待 60 秒。脚本会临时注册快捷键，并在并发测试后强制结束此次启动的存活进程验证重启。结束后仅清理临时目录。第二条命令需要先按[验收报告](../验收报告.md)构建测量版。

补充截图包括[键盘焦点](focus.png)、[主窗下拉](mode.png)、[保存草稿](unsaved.png)和[输入错误](warning.png)。

## 窗口与任务验收

- 0.9.2 主窗样式为 0x16CE0000，实测系统最小化与恢复命令通过。标题栏最小化、重复启动恢复、四边和四角命中、标题拖动命中通过。图钉连续切换 20 次，窗口句柄、位置、大小、置顶标志正确，短周期查询未观察到隐藏和前台变化。未采样每一帧。
- Tab 焦点名称、Enter 打开设置、空格切换捕获选项、下拉选项键盘切换、Esc 放弃、Enter 确定、外部点击关闭、焦点恢复与工作区边界均已验证。取消退出后保留输入的中文草稿。中文字符串由 WM_SETTEXT 写入，未操作真实 IME 候选框。
- 新版在询问出现时三种状态均已停止，悬浮窗已消失。勾选记住后分别通过取消、Esc、WM_CLOSE 返回，任务均未续跑，偏好仍为 null。另测保存选择后再次启动、手动最小化、两项自动最小化四组合、任务中唤醒再停止、事件组执行中手动覆盖与退出。
- 取点与预览在实际遮罩窗口上定向发送消息，检查 Esc、右键取消、左键回填和定时消失。真实鼠标不穿透、跨物理屏输入及 Explorer 重启需另测。托盘注册在隔离桌面失败，确认主窗口仍可见，菜单图来自真实系统菜单，触发方式为发送托盘回调消息。

- 关闭询问在 0.9.1 的同桌面独立副本上先测，仅等待回放、倒计时、空录制三种路径打开询问框时仍显示任务标题且存在悬浮窗，取消后仍在运行。
- Windows 的 SPI_GETANIMATION 返回 1，DwmIsCompositionEnabled 返回 1。同桌面普通 WS_OVERLAPPEDWINDOW 对照窗口样式为 0x14CF0000，0.9.1 样式为 0x960E0000。两者都能处理 SC_MINIMIZE 和 SC_RESTORE，IsIconic 相应切换，IsWindowVisible 保持为真。读取 DWMWA_TRANSITIONS_FORCEDISABLED 均返回 E_INVALIDARG，未据此判断窗口是否禁用动画。定向消息无法验证真实任务栏点击或目测系统过渡。

## 运行测量

Stopwatch 从请求启动计至可见主窗口响应同步 WM_NULL。200 ms 后采样工作集和私有提交。未清空系统缓存，采样包含脚本和系统调度开销。按顺序先运行空键组，再运行 Ctrl+Alt+F9 和 Ctrl+Alt+F10 双热键组。测量无法代替真正的冷启动或实体指针连续性。


| 热键 | 响应 ms | 工作集 MiB | 私有 MiB |
|---|---:|---:|---:|
| 空 | 262.5 | 42.38 | 19.21 |
| 空 | 262.54 | 42.48 | 19.45 |
| 空 | 265.27 | 42.36 | 19.27 |
| 空 | 265.98 | 42.41 | 20.93 |
| 空 | 269.38 | 42.7 | 21.31 |
| 空 | 266.63 | 42.62 | 18.91 |
| 双键 | 270.29 | 42.65 | 20.36 |
| 双键 | 268.71 | 42.51 | 19.43 |
| 双键 | 273.14 | 42.61 | 19.58 |
| 双键 | 277.8 | 42.73 | 21.63 |
| 双键 | 314.41 | 42.88 | 19.11 |
| 双键 | 275.85 | 42.47 | 19.39 |

中位数分别为 265.625 ms 和 274.495 ms。设置窗口开关 12 次前后，GDI 对象始终为 36，USER 对象由 25 升至 26，此后第 4、8、12 次观察均为 26。短测不能排除长期资源泄漏。

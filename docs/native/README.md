# MacroTool 0.9.3 窗口回归

## 品牌图标

[主窗口](events.png) · [从发布 EXE 逐帧提取](icons.png) · [四档标题栏原像素裁切](icons-dpi.png) · [资源校验](phase5/icons.txt) · [窗口图标测量](phase5/icons-dpi.txt)

每档通过 SVG 独立渲染并对预乘透明度采样。预览图按原像素显示。标题栏裁切按 100%、125%、150%、200% 排列。96 与 144 DPI 另有真实窗口跨屏测量。其余为测量构建模拟，系统图标缓存未改动。

## 第五阶段证据

- [快速交叠打字](overlap.png) · [同一数据完整视图](overlap-full.png) · [离开动作列表后的窗口](hover-exit.png) · [设置与关于](settings.png)
- [真实窗口与逐行颜色](phase5/windows.txt) · [取点、跨屏和悬停检查](phase5/extra.txt) · [CTest](phase5/ctest.txt)
- 运行中的 Windows 程序通过 PrintWindow 获取客户区截图。列表内容使用合成样例。悬停退出检查在截图前读取窗口 DC，避免截图触发的重绘掩盖残影。
- [基线窗口](phase5/before-window.txt) · [新版窗口](phase5/after-window.txt) · [基线混合屏](phase5/before-mixed.txt) · [新版混合屏](phase5/after-mixed.txt) · [生产换算测试](phase5/geometry.txt)
- [耗时汇总](phase5/stats.txt) · [冷取点旧](phase5/before-cold.txt) · [冷取点新](phase5/after-cold.txt) · [旧时间线](phase5/before-trace.txt) · [新时间线](phase5/after-trace.txt)
- [0.9.2 原始证据](../history/native-0.9.2/native/README.md) · [验收报告](../验收报告.md)

## 键盘简化

同一组 314 条合成动作在运行中的发布程序内显示为 17 行。[简化视图](keyboard.png)覆盖组合键、Shift 输入、共享 Ctrl、独立等待、鼠标、长序列及自动重复。[完整视图](keyboard-full.png)保留所有按下、抬起和等待。使用隔离目录的样例，未向外部程序发送样例按键。

## 核心界面同尺寸对照

下图左侧为 0.9.1，右侧为 0.9.3。两侧独立启动程序，用 PrintWindow 捕获原始客户区，按原像素尺寸并排，间隔 16 像素，无拉伸、修饰或网页重绘。点击原图可按实际大小核对细节。弹窗的系统标题栏未纳入客户区截图。

| 界面 | 同尺寸对照 | 0.9.1 原图 | 0.9.3 原图 |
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

## 增量复现

在同一工作目录的 MSVC x64 开发环境执行。请在可独占的隔离桌面依次运行，避免其他输入。MixedOnly 需要第二块屏幕。phase5 脚本使用 Node.js 和 Git 生成一次性测量源码，基线来自本地 3f541d6。普通发布构建无此依赖。

~~~powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/verify.ps1 -Exe dist/MacroTool/MacroTool.exe -GeometryOnly
powershell -NoProfile -ExecutionPolicy Bypass -File tools/verify.ps1 -Exe dist/MacroTool/MacroTool.exe -MixedOnly
powershell -NoProfile -ExecutionPolicy Bypass -File tools/phase5.ps1 before
powershell -NoProfile -ExecutionPolicy Bypass -File tools/phase5.ps1 after
powershell -NoProfile -ExecutionPolicy Bypass -File tools/phase5.ps1 extra
node tools/phase5-stats.cjs
~~~

时间线单位为毫秒。open 记录轮次、show 完成、暗层及环绘制完成、排空队列和绘制耗时。新版两层共用提交时间，取前三个时间戳的最大值计算首个完整画面提交。move 依次为排队、区域、分派、绘制提交、整个样本和相对时刻，部分计时区间重叠。burst 是 64 条消息的队列处理耗时和验证结果。resources 为轮次、GDI、USER、工作集字节和进程线程数。tab 记录场景、切换序号、同步处理耗时及每次 EndDraw 后的时间与归一化位置，统计到首次抵达目标为止。场景 0 至 3 依次为空库、普通库、万行动作、万行动作加鼠标移动。计时范围不含物理屏幕扫描。

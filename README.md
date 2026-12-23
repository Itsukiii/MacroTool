# MacroTool 0.9.1

Windows 10 / 11 x64 键鼠录制与回放工具。C++20、Win32、Direct2D、DirectWrite，便携单文件运行。

![事件列表](docs/native/events.png)

## 使用

1. 将发布包中的 MacroTool.exe 解压到有写权限的目录。首次运行会在程序旁创建 settings.json 与 config。一个 Windows 用户只运行一个实例，从其他目录启动也会唤起原窗口。
2. 在「事件列表」勾选需要捕获的输入。默认关闭移动轨迹，此时拖动保留端点和时间。选择开始录制、重新录制或追加录制，结束后核对动作，命名并保存。避免在录制期间输入密码。只有主动录制时才收集动作。
3. 可在列表中按名称或数字 ID 搜索。点击动作选中，双击编辑，方向键切换行，Delete 删除，Ctrl+S 保存。简化视图按组合动作操作，复杂动作可切到完整信息逐项编辑。新增单击默认按住 50 ms。定位预览持续一秒，取点用左键确认，右键或 Esc 取消。
4. 在「事件组」中添加已保存的事件或插入暂停。引用仅依靠数字 ID，同 ID 的替代事件直接生效。缺失引用保留原位，确认继续后会在缺失步骤停止。每次引用执行一遍，整组独立设置轮数、倍速和轮间隔，组内显式暂停保持原时长。
5. 执行前检查目标窗口、坐标、倒计时和停止方式。回放会实际输入，建议先在空白测试窗口试跑。设置里可指定两项切换热键，清空后可通过主窗或悬浮窗停止。空闲时只注册已设置的系统热键。自动最小化录制和执行可分别开关，默认均关闭，悬浮窗默认开启。
6. 标题栏支持拖动、图钉置顶和最小化。关闭时可每次询问、进入托盘或直接退出。入托盘后任务继续，双击图标或再次启动恢复。托盘右键可明确退出。设置底部可打开配置目录和 GitHub 仓库。

## 迁移和备份

退出程序后备份整个程序目录。在新目录放入 EXE，复制 settings.json 和整个 config 文件夹。V2 使用 config/macros、config/chains 下的独立 JSON 和 config/library.json 元数据，保留内部字段及 format_version。V1 转换前会生成 settings.v1.bak 和 config/library.v1.bak。重复 ID、无效文件或外部修改会触发保护，请先备份再处理冲突。回退时退出新版，恢复完整备份到独立空目录。

examples 是示例库。将其内容复制到一份独立的 EXE 旁试用，避免覆盖个人数据。示例包含真实点击坐标，执行前请修改。

## 从源码构建

安装 Visual Studio 2022 的「使用 C++ 的桌面开发」、MSVC v143 x64、Windows 10 或 11 SDK 和 CMake 3.24 或更高版本。将 cmake 与 ctest 加入 PATH，在仓库根目录运行 PowerShell。

~~~powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1
~~~

默认使用 VS 2022 x64 Release。也可在已配置 MSVC 和 Ninja 的 x64 开发者终端加 -Ninja。加 -NoPublish 只编译并运行 CTest。构建前先退出发布目录中的程序，脚本只更新目标二进制和 ZIP，保留用户数据。

- dist/MacroTool/MacroTool.exe 可独立运行。
- dist/MacroTool-win-x64.zip 仅含上述 EXE。
- dist/diagnostics/pointer_probe.exe 是[现场指针诊断工具](docs/指针测量.md)。
- native 下为应用源码和三组 CTest 测试，tests/v1 为兼容性样本。第三方 JSON 使用内置的 [nlohmann/json 3.12.0](third_party/nlohmann/LICENSE.MIT)。
- 在隔离测试桌面关闭全部 MacroTool 后，可运行 powershell -NoProfile -ExecutionPolicy Bypass -File .\tools\verify.ps1 -Exe dist/MacroTool/MacroTool.exe。此脚本会刷新 docs/native 下的截图。只有在独立、无其他输入的测试桌面才添加 -Record。
- [验收报告](docs/验收报告.md)记录实测范围及尚待现场核验项。[界面验证](docs/native/README.md)附截图及自动化记录。

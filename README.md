# MacroTool 0.10.0

[![Release](https://img.shields.io/badge/release-v0.10.0-blue)](https://github.com/Itsukiii/MacroTool/releases/tag/v0.10.0)
[![License](https://img.shields.io/badge/license-GPLv3-blue)](LICENSE)

录制和回放键鼠宏，或使用独立连点器自动点击当前指针位置。便携单文件运行，另提供 Microsoft Store 候选包。

基于C++20、Win32、Direct2D、DirectWrite，运行于Windows 10 / 11 x64。

![MacroTool 0.10.0 连点器界面，展示点击设置、触发方式、连点规则和实时统计](docs/0.10.0/click-default.png)

[事件列表](docs/store/screenshots/events.png) · [事件组](docs/store/screenshots/groups.png) · [连点器](docs/0.10.0/click-default.png)

[隐私政策（简体中文）](https://macrotool.itsuki.world/privacy-zh) · [Privacy policy (English)](https://macrotool.itsuki.world/privacy-en)

## 使用

1. 将发布包中的 MacroTool.exe 解压到有写权限的目录。便携版首次运行会在程序旁创建 settings.json 与 config，商店版使用 Windows 为当前用户分配的 LocalState。一个 Windows 用户只运行一个实例，从其他目录启动也会唤起原窗口。
2. 在「事件列表」勾选需要捕获的输入。默认关闭移动轨迹，此时拖动保留端点和时间。选择开始录制、重新录制或追加录制，结束后核对动作，命名并保存。避免在录制期间输入密码。只有主动录制时才收集动作。
3. 可在列表中按名称或数字 ID 搜索。点击动作选中，双击编辑，方向键切换行，Delete 删除，Ctrl+S 保存。简化视图按组合动作操作，复杂动作可切到完整信息逐项编辑。新增单击默认按住 50 ms。定位预览持续一秒，取点用左键确认，右键或 Esc 取消。
4. 在「事件组」中添加已保存的事件或插入暂停。引用仅依靠数字 ID，同 ID 的替代事件直接生效。缺失引用保留原位，确认继续后会在缺失步骤停止。每次引用执行一遍，整组独立设置轮数、倍速和轮间隔，组内显式暂停保持原时长。
5. 执行前检查目标窗口、坐标、倒计时和停止方式。回放会实际输入，建议先在空白测试窗口试跑。设置里可指定两项切换热键，清空后可通过主窗或悬浮窗停止。自动最小化录制和执行可分别开关，默认均关闭，悬浮窗默认开启。
6. 用执行热键启动时，先松开主键和组合修饰键，随后开始倒计时或执行。等待期间仍可停止。按钮启动无需等待松键。
7. 标题栏支持拖动、图钉置顶和最小化。默认关闭方式为「每次询问」，弹框前会停止当前任务并保留录制草稿，取消后不会续跑。预先选定「最小化至托盘」时，关闭窗口后任务继续。双击托盘图标或再次启动可恢复。普通最小化不会停止任务。
8. 用 Tab 或 Shift+Tab 在可见控件间切换，空格切换复选框，Enter 激活按钮。下拉列表支持方向键、Enter 和 Esc。窄屏可用「运行配置」收起左栏，配置较长时用滚轮或 Page Up / Page Down 翻页。

## [连点器](docs/0.10.0/click-default.png)

- 打开第三页，默认每 100 ms 单击一次左键，次数不限。建议先选「次数」并填 1，在空白测试窗口试用。点「开始连点」后有 1 秒移开指针，也可以直接取消。主按钮、悬浮窗和托盘可停止。指向本应用或托盘时暂停发送，计时继续。
- 可选左右键、中键和两个侧键。间隔从按下起算，支持随机范围。自动按下时长取间隔的一半向下取整，最多 20 ms。手动值可为零，须小于最短间隔。实际 CPS 按最近一秒成功发送的完整点击对统计，受调度影响，目标软件可能忽略输入。
- 触发键默认空，录入后可选择触发方式。可绑定全局键盘或鼠标组合，切换模式再次按下停止，按住模式松开即停。触发键启动没有倒计时。修饰键仍会影响目标。开启鼠标拦截会阻止匹配按键传给其他窗口，请慎用左右键。要恢复正常操作，在本页清除绑定。
- 有效参数写入活动目录的 `config/autoclicker.json`，随库迁移。启动不自动执行，统计不保存。录制、回放和连点不能同时运行。

## 0.10.0 使用提示

- 首次启用键盘录制时，可在提示中打开[中文隐私政策](https://macrotool.itsuki.world/privacy-zh)，也可以通过「设置 → 隐私政策」查看。点击「继续」才会确认。取消不会替换原事件。确认后该设置随数据目录保存。录制可跨应用，明文文件可能还原输入。关闭悬浮窗时请留意窗口标题与任务栏录制提示，可恢复窗口后停止，或使用录制热键、托盘菜单。

- 应用图标来自 [MacroTool.svg](assets/MacroTool.svg)。标题栏、Windows 大小图标及托盘共用同一组多尺寸资源。[查看从 EXE 提取的图标](docs/phase7/icons.png)。
- 取点时以左键按下位置为准，右键或 Esc 取消。
- 停止录制时，为本轮保留且尚未松开的键或鼠标按钮补记抬起。追加录制不会改写原有动作。若出现配对提示，请切换完整视图核对。

## 滚轮简化视图

[连续滚动](docs/phase7/wheel.png)按相邻间隔不超过 500 ms、同方向、同轴、修饰键不变合并。中间移动和滚轮坐标相对起点每轴最多偏移 8 像素。累计滚动量按 120 单位一格换算。独立 Ctrl 缩放可整行操作，共用修饰键时编辑会先展开。[完整视图](docs/phase7/wheel-full.png)与回放保留全部原始动作。

## 键盘简化视图

[简化视图](docs/store/screenshots/keyboard.png)和[完整视图](docs/native/keyboard-full.png)使用同一份原始动作。普通按键和组合键显示总耗时。连续两个以上可打印键之间，从上个主键抬起到下个主键按下累计等待不超过 500 ms 时合成一行。短暂交叠的可打印键按按下顺序显示，例如 [asd 和 hello](docs/native/overlap.png)。支持数字小键盘及明确的运算符。普通主键按住至少 500 ms 单独显示长按。配对完整且交叠的不同修饰键可单独构成组合。Shift 可参与大小写和符号，快捷键、特殊键、鼠标及超时会中断合并。标注“美式键位”的内容按美式键帽和 Shift 展示，未记录键盘布局、Caps Lock 或输入法上屏结果。长序列截断显示，完整视图可逐条核对。

选中行后用复制图标或 Ctrl+D 在其后插入副本。移动、删除和复制均覆盖整行原始动作，含内部等待。相邻副本满足条件时会重新合并显示。按住 Ctrl 连续操作时，各组合键分行显示。编辑涉及共用修饰键时会先展开，原操作取消，请核对按下和抬起再编辑。自动重复或无法配对的动作保留原始行。

## 迁移和备份

两个渠道按用户共用单实例，第二次启动只唤起先启动的一份。切换前请从托盘彻底退出。商店版不会自动导入便携版。

1. 打开[设置 → 数据目录](docs/phase7/settings.png)，悬停查看完整路径。空闲时点「更改目录…」，选择可信空文件夹或已有完整数据的目录。录制以明文保存，请留意共享和云盘同步。
2. [复制并切换](docs/phase7-addendum/copy.png)会保留旧副本，之后只更新新位置。取消勾选保留选项即可[移动](docs/phase7-addendum/move.png)，核验并启用后才会尝试清理源文件。若有占用、变更或中断，请核对两处内容后再自行清理。切换成功后应用会自动重启一次并打开新库。如交接失败，请按提示手动启动并核对两处数据。
3. [使用已有数据](docs/phase7/existing.png)会使用目标自己的设置及库，不合并。恢复默认时可能选回过时副本，若要迁回最新数据，请先移走默认位置的旧库。两个渠道各自在默认位置保存 data-location.json，不会沿目标文件夹内的定位文件继续跳转。
4. 商店卸载或重置会清除 LocalState 和其中的定位文件或副本。请选择包外的普通文件夹，重装后手动选回。外部副本不会随卸载清除。彻底删除方法见 [隐私政策](PRIVACY.md)。发现外置盘失联时可[重试或重新选择](docs/phase7/recovery.png)。

V2 使用 config/macros、config/chains 下的独立 JSON 和 config/library.json 元数据，保留内部字段及 format_version。V1 转换前会生成 settings.v1.bak 和 config/library.v1.bak。重复 ID、无效文件或外部修改会触发保护，请先备份再处理冲突。回退时退出新版，恢复完整备份到独立空目录。

examples 是示例库。将其内容复制到一份独立的 EXE 旁试用，避免覆盖个人数据。示例包含真实点击坐标，执行前请修改。

## 从源码构建

安装 Visual Studio 2022 的「使用 C++ 的桌面开发」、MSVC v143 x64、Windows 10 或 11 SDK 和 CMake 3.24 或更高版本。将 cmake 与 ctest 加入 PATH，在仓库根目录运行 PowerShell。

~~~powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1
~~~

默认使用 VS 2022 x64 Release。也可在已配置 MSVC 和 Ninja 的 x64 开发者终端加 -Ninja。加 -NoPublish 只编译并运行 CTest。构建前先退出发布目录中的程序，脚本更新目标二进制和 ZIP，保留用户数据。

- dist/0.10.0-final/MacroTool/MacroTool.exe 可独立运行。
- dist/0.10.0-final/MacroTool-win-x64.zip 仅含 EXE，内嵌 LICENSE、NOTICE.txt 和第三方许可。正式发布时应在[发布页](https://github.com/Itsukiii/MacroTool/releases)同时提供对应源码包 MacroTool-0.10.0-source.zip，解压后可按本节构建。
- build/x64/pointer_probe.exe（Ninja） 是[现场指针诊断工具](docs/指针测量.md)。
- native 下为应用源码和五组 CTest 测试，tests/v1 为兼容性样本。第三方 JSON 使用内置的 [nlohmann/json 3.12.0](third_party/nlohmann/LICENSE.MIT)。
- 应用品牌只维护 assets/MacroTool.svg。更新 SVG 后执行 `powershell -NoProfile -STA -ExecutionPolicy Bypass -File tools/icons.ps1`，重新构建后执行 `powershell -NoProfile -ExecutionPolicy Bypass -File tools/verify-icons.ps1`。已附生成的 ICO，正常编译直接使用。脚本按当前 SVG 的路径、圆角矩形和变换渲染，设计结构改变时应复核。
- 功能图标采用内嵌矢量轮廓，详见[图标来源与许可](third_party/README.md)。正常构建不需要下载图标或安装转换器。
- 在隔离测试桌面关闭全部 MacroTool 后，可运行 powershell -NoProfile -ExecutionPolicy Bypass -File .\tools\verify.ps1 -Exe dist/0.10.0-final/MacroTool/MacroTool.exe。此脚本会刷新 docs/native 下的截图。添加 -ClickOnly 可单测连点配置，-PickerOnly 可单测系统目录选择及切换。只有在独立、无其他输入的测试桌面才添加 -Record。
- [0.10.0 界面回归](docs/0.10.0/acceptance.md)、[0.9.5 追加版验收](docs/phase7-addendum/acceptance.md)、[0.9.5 首轮验收报告](docs/phase7/acceptance.md)、[0.9.4 验收报告](docs/store/acceptance.md)及[商店提交资料](docs/store/submission.md)。[0.9.3 验收报告](docs/验收报告.md)记录实测范围及尚待现场核验项。[界面验证](docs/native/README.md)附截图及自动化记录。

## 构建商店候选包

使用 Windows 10 1809 或更高版本 x64、Windows PowerShell 5.1、上述编译环境与包含 x64 MakeAppx 的 Windows SDK。运行以下命令，脚本复用便携构建、CTest 和 ZIP 白名单，独立渲染 SVG，并校验解包文件与内嵌 EXE。支持 -Ninja，非标准 SDK 路径用 -MakeAppx 指向完整 SDK 的 x64\makeappx.exe。

~~~powershell
powershell -NoProfile -STA -ExecutionPolicy Bypass -File .\build-store.ps1
~~~

输出位于 dist/0.10.0-final，版本取自 packaging/store/AppxManifest.xml.in。候选 MSIX 未签名，不能直接作为本地安装包。脚本不修改证书或系统策略。详细步骤见[商店提交资料](docs/store/submission.md)。

## 开源许可证

本项目自身代码采用 [GNU General Public License v3.0](LICENSE)（GPL-3.0-only）开源许可证。

你可以自由使用、学习、修改和分发本项目，包括商业用途。对外分发受 GPL 约束的软件或衍生作品时，须遵循 GPL v3.0 的条款，保留版权及许可声明，并按要求提供完整的对应源代码。

第三方依赖及资源遵循各自的许可证，详见 [第三方资源与许可](third_party/README.md) 和 [nlohmann/json 许可证](third_party/nlohmann/LICENSE.MIT)。

Copyright (C) 2026 Itsukiii

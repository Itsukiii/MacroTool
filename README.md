# MacroTool

[![Release](https://img.shields.io/badge/release-v0.10.0-blue)](https://github.com/Itsukiii/MacroTool/releases/tag/v0.10.0)
[![License](https://img.shields.io/badge/license-GPLv3-blue)](LICENSE)

MacroTool 是一款键盘/鼠标宏录制与自动重放工具，附带鼠标连点器。通过便携EXE运行。另提供 Microsoft Store 下载。

基于C++20、Win32、Direct2D、DirectWrite，运行于Windows 10 / 11 x64。

**[下载最新 Windows x64 便携版（v0.10.0）](https://github.com/Itsukiii/MacroTool/releases/download/v0.10.0/MacroTool-win-x64.zip)** · [如何使用？](#配置与使用) · [数据迁移](#迁移和备份)

![MacroTool 0.10.0 事件列表，展示六个预设事件及「导出本周报表」的动作和运行配置](docs/0.10.0/events.png)

[隐私政策（简体中文）](https://macrotool.itsuki.world/privacy-zh) · [Privacy policy (English)](https://macrotool.itsuki.world/privacy-en)

## 软件特性

- 键盘与鼠标操作[录制、编辑及自动回放](#事件列表)
- 提供[简化视图](#简化视图)，自动合并点击、组合键及连续输入
- 支持[多事件编排](#事件组)、循环执行与自定义等待时间
- 可调节回放速度、执行次数、持续时间及间隔
- 独立[连点器](#连点器)，支持固定或随机间隔、按住或切换触发
- 支持[全局快捷键](#设置页)、[悬浮窗](#悬浮窗)及缩小至系统托盘后台运行
- 支持多显示器、高 DPI 缩放及屏幕取点
- 免费开源，无广告，无需登录，数据[保存在本地](#迁移和备份)

## 配置与使用

将便携包解压到有写入权限的文件夹，双击 `MacroTool.exe` 即可使用。窗口较窄时，点击「运行配置」展开左侧选项。

### 事件列表

![MacroTool 0.10.0 事件列表界面](docs/store/screenshots/events.png)

可录制或手动编辑一系列键盘、鼠标操作并保存为独立事件，针对单个事件配置循环运行。

1. 在左侧「捕获设置」中勾选需要录制的动作类型。默认不录制鼠标移动轨迹，拖动操作仅记录按下和抬起时的坐标。
2. 点击「开始录制」新建事件并开始录制，录制内容实时显示在右侧「动作项」中。点击「停止录制」结束录制。
3. 双击动作项可编辑，点击「＋」可手动添加动作。选中动作项后可复制、删除或点击上下箭头调整动作顺序。参阅[简化视图](#简化视图)。
4. 填写事件名称，点击「保存」或按 `Ctrl+S` 保存事件。
5. 在左侧运行配置栏可调节**每次执行后**插入的间隔、随机偏差和执行前倒计时，以及事件执行速度、执行轮数或持续时间。
6. 在事件列表中选中事件，点击「执行所选事件」开始按照配置自动执行。点击「停止执行」可提前结束。

选中已有事件后，点击「重新录制」可替换原有动作，点击「追加录制」可在原有动作末尾继续录制。

鼠标动作支持坐标定位及屏幕取点。点击「定位」可预览动作对应的屏幕位置。取点时点击鼠标左键确认，右键或 `Esc` 取消。

录制和执行时可隐藏软件窗口，支持全局热键控制，参阅[设置页](#设置页)。

**录制内容以明文保存，请勿在录制期间输入密码等敏感信息。**

### 事件组

![MacroTool 0.10.0 事件组界面](docs/store/screenshots/groups.png)

可将多个事件编组串联运行，可针对整个事件组配置循环运行。

1. 在「事件列表」中编辑并保存各个事件，切换到「事件组」，点击「＋」新建，填写事件组名称。
2. 点击「添加事件」从已有事件列表中选择事件。点击「插入暂停」可插入延时。点击上下箭头调整行为顺序。
3. 与事件列表类似，在左侧运行配置栏可调节**每完整执行一次事件组后**插入的间隔、事件组执行速度、执行轮数或持续时间等。
4. 点击「执行事件组」开始按照配置自动执行。点击「停止执行」可提前结束。

组内插入的暂停不随倍速变化。同一事件可以多次添加。

在「事件列表」中修改并保存事件后，事件组自动更新引用。若原事件已删除，可编辑替换或移除缺失的步骤。

### 连点器

![MacroTool 0.10.0 连点器界面，展示点击设置、触发方式、连点规则和实时统计](docs/0.10.0/click-default.png)

跟随鼠标指针，以配置的按键和频率自动点击。录制、回放和连点不能同时运行。

1. **选择按键和间隔**：可选左键、中键、右键及两个侧键。选择随机间隔时，填写最短和最长间隔。「按下时长」默认自动，手动设置时须短于最短间隔。
2. **设置连点规则**：可按次数、时长限制，或持续至手动停止。
3. **开始和停止**：点击「开始连点」后倒计时 1 秒后开始执行连点，可从主窗口、悬浮窗或托盘菜单停止。指针移回 MacroTool 窗口或托盘时会暂停点击，计时仍会继续。

可在「触发键」处录入热键来启动连点器。触发键启动没有倒计时。

| 触发方式 | 开始/停止                        |
| -------- | -------------------------------- |
| 切换     | 按一次触发键启动，再按一次则停止 |
| 按住     | 按住触发键启动，松开则停止       |

若不希望触发连点的鼠标按键同时作用于目标窗口，可开启「拦截触发按键」。绑定左键或右键时请**谨慎使用**，以免影响日常点击。关闭拦截或清除绑定即可恢复。

连点器配置自动保存。运行时实际 CPS 可能低于理论频率，若发生点击遗漏现象可尝试加大间隔。

### 悬浮窗

悬浮窗默认开启。录制时显示已用时间和动作数，回放时显示执行进度，连点时显示鼠标按键、点击次数、每秒点击次数（CPS）和已用时间。点击停止按钮可结束当前任务。

### 设置页

![MacroTool 0.10.0 设置页面](docs/0.10.0/settings.png)

点击右上角的齿轮图标打开设置页面。

- **热键**：点击「录制 / 停止录制」或「执行 / 停止执行」右侧输入框配置按键或组合键热键。**连点器的触发键在连点器页面单独设置。**
- **窗口行为**：设置录制、执行时是否自动最小化及是否显示悬浮窗。若关闭悬浮窗，建议先设置录制和执行热键。
- **关闭方式**：可选「每次询问」「最小化至托盘」或「直接退出」。退出询问时将停止当前任务，取消退出后不恢复任务。若需关闭主窗口后继续运行，请预先选择「最小化至托盘」。双击托盘图标可恢复窗口。
- **数据目录**：点击「打开数据目录」查看设置和录制文件。参阅[迁移和备份](#迁移和备份)。

修改后点击「应用」，保存并应用所有设置项。

## 简化视图

在「动作项」工具栏点击「完整」或「简化」切换视图。切换视图不影响回放顺序。

- **简化视图**：一次点击、双击、拖动、连续滚轮、`Ctrl` + 滚轮、组合键或键盘连续输入自动合并为一行，仅显示按键。
- **完整视图：**所有鼠标、键盘的按下、延时、抬起动作均完整显示，可用于精细调整。
- 在简化视图进行编辑时，复制、移动和删除作用于整组动作。

[键盘简化](docs/store/screenshots/keyboard.png) · [键盘完整动作](docs/native/keyboard-full.png) · [滚轮简化](docs/phase7/wheel.png) · [滚轮完整动作](docs/phase7/wheel-full.png)

## 迁移和备份

在[设置 → 数据目录](docs/phase7/settings.png)中查看当前数据位置。便携版数据目录默认在程序EXE同级目录，商店版默认使用当前用户的 `LocalState`。

数据目录下的 `settings.json` 保存程序设置，`config` 文件夹用于存放事件（`macros`）、事件组（`chains`）、连点器配置（`autoclicker.json`）及事件库索引（`library.json`）。

**所有数据均以明文 JSON 格式保存在本地，请注意数据安全。**

**备份数据**：完全退出 MacroTool，将数据目录下的 `settings.json` 和 `config` 文件夹复制到备份位置。

**切换目录**：先保存编辑中的内容并停止任务，打开「设置 → 更改目录…」，选择目标文件夹。

| 目的 | 操作 |
| --- | --- |
| 复制到新目录（保留副本） | 选择空目录，保留默认勾选，点击[复制并切换](docs/phase7-addendum/copy.png)。 |
| 移动至新目录 | 选择空目录，取消勾选「在原位置保留一份数据」，确认[移动](docs/phase7-addendum/move.png)。 |
| 恢复备份或使用外部库 | 选择同时包含 `settings.json` 和 `config` 的文件夹，点击[使用已有数据](docs/phase7/existing.png)。当前库不会与目标库合并。 |

切换成功后程序自动重启。外置盘断开时，可在重新连接后[重试或重新选择目录](docs/phase7/recovery.png)。

**卸载或重置商店版**会清除 `LocalState`，请在卸载或重置前备份所需数据至其他目录。便携版和商店版共用运行实例，切换版本前请先从托盘退出。

更多信息见[隐私政策](PRIVACY.md)。

## 从源码构建

MacroTool 使用 C++20、Win32、Direct2D 和 DirectWrite 开发。

安装 Visual Studio 2022 的「使用 C++ 的桌面开发」、MSVC v143 x64、Windows 10 或 11 SDK 和 CMake 3.24 或更高版本。将 cmake 与 ctest 加入 PATH，在仓库根目录运行 PowerShell。

~~~powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1
~~~

默认使用 VS 2022 x64 Release。也可在已配置 MSVC 和 Ninja 的 x64 开发者终端加 -Ninja。加 -NoPublish 只编译并运行 CTest。构建前先退出发布目录中的程序，脚本更新目标二进制和 ZIP，保留用户数据。

- dist/0.10.0-final/MacroTool/MacroTool.exe 可独立运行。
- dist/0.10.0-final/MacroTool-win-x64.zip 仅含 EXE，内嵌 LICENSE、NOTICE.txt 和第三方许可。正式发布时应在[发布页](https://github.com/Itsukiii/MacroTool/releases)同时提供对应源码包 MacroTool-0.10.0-source.zip，解压后可按本节构建。
- build/x64/pointer_probe.exe（Ninja） 是[现场指针诊断工具](docs/指针测量.md)。
- native 下为应用源码和CTest 测试，tests/v1 为兼容性样本。第三方 JSON 使用内置的 [nlohmann/json 3.12.0](third_party/nlohmann/LICENSE.MIT)。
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


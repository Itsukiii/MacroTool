# MacroTool 0.9.4 · 第六阶段验收报告

2026-12-24 · 本地候选，未签名、未安装、未提交认证。便携 Release、MSIX 制作及解包检查通过。不能据此认定已通过商店审核或已完成安装态验收。

## 基线、环境和交付

当前 main 的 HEAD 为 380d84c，工作区含上轮尚未写入该仓库的冻结修改。开发前对照独立发布副本 v0.9.3（4eb14965e0ca55f5ca6a3d005ba925baed7b08cf），182 个文件内容一致（文本忽略行尾）。保留工作区及 0.9.3 副本，未改 Git 历史、证书信任、开发者模式和安全策略。测试未从实际用户数据目录启动。原发布二进制另存 build/backup-0.9.3。

Windows 11 x64 10.0.26300.0 隔离桌面，MSVC 19.44.35230，CMake 4.5.1 / Ninja，Windows SDK 10.0.26100.0，Windows PowerShell 5.1。原 SDK 的 MakeAppx 因缺失并行程序集无法启动，改用工作区内 Microsoft.Windows.SDK.BuildTools 10.0.26100.9457 的完整 x64 工具目录。未向应用引入 SDK 或 NuGet 运行时。

| dist 相对路径 | 字节数 | SHA256 |
|---|---:|---|
| MacroTool/MacroTool.exe | 882688 | e114c259f964ed3f8cee0d587beff68491e99a3fa4c941f1b54f8ba413bf71d4 |
| MacroTool-win-x64.zip | 490575 | e8d72727f6efb03a7853e76a78a3fa930b2381964b414c2827509e93c6b634bc |
| MacroTool_1.0.4.0_x64.msix | 512355 | 16d45a582a9375d7ed20c2181d4ea53921246d685cc1042257a961121a0dd2c3 |

对应源码 MacroTool-0.9.4-source.zip 含 C++、测试、示例、图案原件、ICO、资源、清单、构建与渲染脚本、README、政策及许可证。校验见 dist/SHA256SUMS.txt。只分发指定 ZIP、源码及校验文件，勿整体复制 dist 或本机程序目录。

## 工程及静态核查

- 进程先以用户 SID 取得全局事件，再决定数据路径。第二个实例只触发已有窗口，不会进入加载或绑定热键。按 [GetCurrentPackageFullName](https://learn.microsoft.com/en-us/windows/win32/api/appmodel/nf-appmodel-getcurrentpackagefullname) 查询长度，仅 NO_PACKAGE 使用 EXE 目录；合法的缓冲区不足结果使用 WinRT [ApplicationData.Current.LocalFolder](https://learn.microsoft.com/en-us/uwp/api/windows.storage.applicationdata.localfolder)。其他错误终止，绝不回退搜索其他库。Store 的元数据、对象、原子临时文件和 V1 备份共用该根目录，设置按钮取同一根目录。Release 无应用崩溃日志，MEASURE 专用启动日志也已改用该目录。
- 版本来自 CMake。固定版本 0.9.4.0，字符串和关于页 0.9.4。保留 [EXE 清单](evidence/exe-manifest.xml) 的 asInvoker、uiAccess=false，以及入口 SetProcessDpiAwarenessContext 的 PerMonitorV2。静态 CRT，LINK /DUMP /DEPENDENTS 仅见 Windows 系统库。MSIX 采用 Windows.Desktop 10.0.17763.0 作为 [MSIX 原生支持](https://learn.microsoft.com/en-us/windows/msix/msix-supported-platforms) 起点，覆盖程序所用 Win10 DPI 接口。MaxVersionTested 10.0.26300.0 对应本机运行环境，未测试最低系统的安装。
- [清单](../../packaging/store/AppxManifest.xml.in) 直接使用预留名称 ItsukiUesugi.MacroTool、CN=36E14AFA-A741-4A37-933A-C17E5789CDCA、Itsuki Uesugi。商店版本单独取自清单的 1.0.4.0。仅 runFullTrust，zh-CN，x64，Windows.FullTrustApplication。脚本以便携 ZIP 的固定七项为输入，加入清单及三张独立 SVG 渲染图。使用 [MakeAppx](https://learn.microsoft.com/en-us/windows/uwp/packaging/create-app-package-with-makeappx-tool) 标准 pack、unpack，未使用 /nv。逐文件比对 SHA256，清单原字节、两个渠道的 EXE 和许可一致。共 11 项输入，另有 AppxBlockMap.xml 和 [Content_Types].xml。没有测试工具、个人设置、录制、调试文件、证书或私钥。详见[完整列表和输出](evidence/store.txt)。
- [44](evidence/Square44x44Logo.png)、[50](evidence/StoreLogo.png)、[150](evidence/Square150x150Logo.png) 像素图已验尺寸、四角透明、白底和深色线条，并目检。[EXE 17 档图标](evidence/icons.txt)全部匹配。四张[商店截图](submission.md)使用合成演示库，事件、事件组、设置各 1797×1170，简化键盘 1797×1350，满足桌面截图最低 1366×768。设置画面由 PrintWindow 按实际坐标合成主窗口与模态窗口，截图未拉伸。已查看图案、层次与文字。
- 首次键盘录制在修改草稿及启动引擎前[请求确认](evidence/privacy.png)，默认取消。确认写入 settings.json 可选布尔字段 keyboard_notice_v1，不改变 format_version 或捕获开关。若保存失败不启动录制。没有键盘捕获时不要求确认。任务期间可用热键、主窗口、悬浮窗停止，托盘菜单增加停止录制。关闭悬浮窗时更新任务栏状态，标题与托盘提示反映录制状态。
- 录制与回放由用户触发，空闲仅注册系统热键，任务结束卸载钩子。回放可能监听停止快捷键。代码核查未发现上传、遥测、读取剪贴板还原文字或外部处理服务，GitHub 和政策链接由系统浏览器打开。设置与首次键盘录制提示指向中文页，打开政策不代表确认录制。详见[隐私政策（简体中文）](https://macrotool.itsuki.world/privacy-zh) · [Privacy policy (English)](https://macrotool.itsuki.world/privacy-en)及[许可、图案和商店填写资料](submission.md)。

## 正式隐私页核查

2026-12-24 通过 HTTPS 匿名 GET 两个正式地址，均直接返回 200，语言切换互相指向正式页。两页的六节说明与应用行为一致。引擎过滤程序自身操作及注入事件，用户勾选的捕获项决定写入哪些动作。全局快捷键、跨窗口录制、回放可能触发外部提交、数据目录与明文 JSON、无定期清理、删除组保留引用事件均与实现相符。网站 HTML 只引用同站图标，未见分析脚本或跟踪像素。网站访问与本地录制分开，未审计托管方服务器。发布 ZIP 和 MSIX 均通过 NOTICE.txt 携带双语网址，EXE 资源 109 内嵌相同文本。未增加第三方组件，GPL、MIT、Apache-2.0 原文与冻结副本逐字节相同。隔离桌面检查两个按钮文案及确认状态，未启动个人默认浏览器。中文页为 Partner Center 主地址。

## 已执行的回归

| 类别 | 结果及证据 |
|---|---|
| CTest | [4/4 通过](evidence/store.txt)。engine 6.30 s、store 0.38 s、dialogs 0.17 s、geometry 0.02 s。覆盖模拟输入与回放、简化逻辑、V1 副本升级和备份、删除及冲突保护、尺寸计算。新增包身份返回值、异常拒绝、双临时根与确认状态隔离测试。 |
| 便携版真实进程、合成消息 | 将 ZIP 解压至中文含空格路径，单独复制 EXE 到临时库，子进程 PATH 仅 System32。[窗口回归](evidence/Record.txt)通过编辑与事件组、跨屏取点、共享修饰键、合成 WM_HOTKEY 取消、按钮确认、保存并重启、连续四轮录制、重录、追加、关闭前停止、悬浮窗及自动最小化组合、并发启动。空闲三秒 CPU 时间增量 0 ms。 |
| 实际显示器与模拟几何 | [窗口](evidence/GeometryOnly.txt)及[双屏](evidence/MixedOnly.txt)通过。主屏 144 DPI、副屏 96 DPI，副屏调整后重启十次稳定在 1136×734，返回主屏及重启为 1704×1101。 |
| 两个启动顺序 | [双向激活](evidence/channels.txt)通过。分别先启动便携 ZIP 及 MSIX 解包 EXE，另一个唤起已有窗口且没有创建数据。仅鼠标模式不弹提示、不授予键盘确认。两者均无包身份，LocalState 仅做了逻辑与模拟目录验证。 |

## 源码重建复核

将交付源码展开到独立空目录，重新编译全部 22 个步骤，四组测试再次通过，MakeAppx 标准打包和解包再次成功。两次编译分别核对包内文件。独立编译的 PE 时间戳可能不同，工程未承诺跨目录、跨时间的确定性构建。重建件仅供复核。交付 EXE、便携 ZIP 和 MSIX 内部逐字节一致。

## 复现

使用已配置 MSVC x64 的 Windows PowerShell，按 [README](../../README.md) 安装依赖。以下命令在无个人数据、无其他输入的独立测试桌面、源码副本根目录运行。测试会刷新副本内的截图。按实际 SDK 路径传入 -MakeAppx，标准安装可省略。

~~~powershell
.\build-store.ps1 -Ninja
$check = (Get-ChildItem build/store-*/check/MacroTool.exe | Sort-Object LastWriteTime -Descending | Select-Object -First 1).FullName
Expand-Archive dist/MacroTool-win-x64.zip 'build/中文 验证'
$exe = (Resolve-Path 'build/中文 验证/MacroTool.exe').Path
powershell -NoProfile -ExecutionPolicy Bypass -File tools/verify-icons.ps1 -Exe $exe
powershell -NoProfile -ExecutionPolicy Bypass -File tools/verify.ps1 -Exe $exe -Record
powershell -NoProfile -ExecutionPolicy Bypass -File tools/verify.ps1 -Exe $exe -GeometryOnly
powershell -NoProfile -ExecutionPolicy Bypass -File tools/verify.ps1 -Exe $exe -MixedOnly
powershell -NoProfile -ExecutionPolicy Bypass -File tools/verify.ps1 -Exe $exe -UnpackedExe $check
~~~

输出证据隐去本机路径、随机测试目录和隔离桌面编号。

## 上架前仍需完成

1. 本环境没有已授权的受信任签名测试环境。未安装 MSIX，未修改证书、策略或开发者模式。请在授权测试机保存候选原件，另用匹配 Publisher 的测试签名副本验证普通用户冷启动、打开 LocalState、建立事件和事件组、重启读取、双渠道分别先启动、单热键绑定与库隔离。再用相同身份的低版本测试包创建演示数据，原地升级到 1.0.4.0，比对数据、排序及设置。备份后测试卸载和重置。不得对个人库执行。
2. 隔离桌面没有 Explorer 托盘宿主，已测试托盘失败回退。Explorer 实际打开数据目录、任务栏红色状态、托盘停止与恢复、实体热键、普通权限记事本 abc 回放和 Windows 10 仍待验证。现有引擎排除注入键盘输入，未将合成消息冒充实体输入。
3. 本机未找到 Windows App Certification Kit 的 appcert.exe，未运行 WACK，没有微软认证结果。签名安装后在测试机执行 WACK 并保存报告。发布前完成[提交资料](submission.md)列出的对应源码下载、图案授权、账号、许可与分级复核。

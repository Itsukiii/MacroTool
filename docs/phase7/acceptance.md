# MacroTool 0.9.5 · 第七阶段验收

**结论：可交付本地候选，暂不建议提交商店。** 便携版、原生回归和 MSIX 静态验证通过。没有具备独立证书信任的普通用户 Windows 测试机，不能确认包升级、卸载保留或重装行为。首版 0.9.4 在审，本轮未修改提交、线上政策、UAC 或证书信任，未提交 Git、打标签、推送或发布。

## 数据丢失风险

- 默认复制保留切换前快照。两处不再同步，切回默认可能看到较旧的内容。移动在新库加载、可写性及字节检查通过、定位提交后，才会在本次操作内清理源文件。遇到锁定、并发修改或中断，可能残留部分文件。先检查新库再手工清理，程序不会在下次启动自动重删。
- 卸载或重置商店版应按会清除 LocalState 处理。需保留时选择包外的普通文件夹。其他应用包的 LocalState 也有卸载风险。定位文件不随库复制，重装后须主动选回。录制以明文保存，共享盘与云盘可能扩散内容。重要库先另存独立离线备份。
- 定位文件保存绝对路径、库 ID 和必要的重新告知标志。库 ID 变化会阻止启动，但无法据此区分同 ID 的历史副本。文件级原子提交不能保证整盘突然失联或断电时系统已持久化所有写入。不要在迁移期间拔盘、同步或用其他程序编辑目录。
- 尚未实测系统盘耗尽、真实掉电、网络盘断连、全部文件系统别名和权限组合。写入期间抛错是模拟中断。普通外置目录卸载保留仍须完成下方安装态验证。

## 构建与证据

2026-12-24，Windows x64，main 基线 4511e09，MSVC 19.44.35230、Windows SDK 10.0.26100.0、CMake 4.5、Ninja、Release 静态 CRT。只在临时目录展开工具，未安装系统组件。[测试摘录及清单](results.txt)

在配置好 x64 开发环境并将 SDK x64 工具加入 PATH 后执行。界面测试采用独立的项目副本，避免刷新早期验收截图。仅在无人输入的独立测试桌面使用 -Record。

~~~powershell
.\build-store.ps1 -Ninja -MakeAppx (Get-Command makeappx.exe).Source
ctest --test-dir build/x64 -C Release --output-on-failure
.\tools\verify.ps1 -Exe .\dist\0.9.5\MacroTool\MacroTool.exe -Record -SkipMetrics
.\tools\verify-icons.ps1
~~~

| 项目 | 证据及结论 |
|---|---|
| 原生回归 | engine、store、dialogs、geometry 4/4，最终一轮 8.16 秒。先独立运行 P0，再集成滚轮。 |
| 便携原地替换 | 将合成示例放到独立目录，先运行正式 0.9.4 EXE 副本，退出后换成 0.9.5 再启动退出。5 个 config 文件及 settings.json 字节不变，无额外定位文件。 |
| 存储兼容 | V1 只读探测不写入，确认加载后生成备份。V2 核对对象、顺序、ID、引用、扩展字段、备份和设置。复制后仅编辑 B，回到 A 保持旧内容，空的新默认库能再次打开 B，重新要求键盘告知。LocalState 目录模拟不具备包身份。 |
| 迁移安全 | 临时库实测 C: → D: → C: 移动、中文空格、迁回空默认、无关文件保留。拒绝同目录重复操作、根目录、嵌套和不完整库。模拟复制中断、加载前错误、定位提交前错误，注入目标新增文件、定位文件被改、源文件变化，实际占用源 settings.json。失败前原库可用，启用后清理失败保留新库。 |
| 真实 Win32 窗口 | 独立 Codex 测试桌面，144 DPI。[默认](settings.png)和[自定义](custom.png)状态、[复制](copy.png)、[移动](move.png)、[使用已有数据](existing.png)、[故障恢复](recovery.png)。通过合成定位启动，点击恢复默认走同一迁移流程。取消后复选框恢复，未保存草稿可取消或保存迁移，退出再开验证。未自动操作系统选目录器。 |
| 交互回归 | 快捷键冲突测试、并发激活、跨目录单实例、关闭提示、置顶、取点与取消、事件及组编辑、隐私告知、连续四轮录制、重录、追加、自动最小化与悬浮窗组合通过。无 Explorer 托盘，仅验证不可用提示与模拟双击。 |
| 滚轮 | [简化](wheel.png)与[完整](wheel-full.png)共用 27 个合成动作，简化为 9 行。4 次 −120、间隔 32/28/41 ms 显示向下 4 格及 101 ms。两次 +30 显示 0.5 格。覆盖 500000/500001 μs、多次等待、四向、反转、零值回退、首点偏移 8/9 像素、按键及鼠标打断、左右 Ctrl 和共享修饰键。 |
| 一致性 | 界面自动化复制、删除和移动完整 Ctrl 滚动段并逐项核对 JSON。原生测试核对 Span 连续性、编辑展开、多次切换后的原始序列和模拟回放时间、动作类型、键值、坐标、delta、轴及释放状态。仅以录制动作判断，不识别目标窗口或验证应用缩放效果。1 万条滚轮测试单次 7.676 ms（测试目标 /Od），通用万行窗口切换 6 次 17.24–29.03 ms，非帧率保证。 |

## 发布核对

- 目录 `D:\Project\MKM\dist\0.9.5\`。便携 ZIP 只有 MacroTool.exe，974336 字节为解压后 EXE 大小。数值版本 0.9.5.0，显示 0.9.5。包路径 `D:\Project\MKM\dist\0.9.5\MacroTool_1.0.5.0_x64.msix`。
- MakeAppx 打包及解包核验通过。ItsukiUesugi.MacroTool，CN=36E14AFA-A741-4A37-933A-C17E5789CDCA，Itsuki Uesugi，1.0.5.0 x64。最低系统 10.0.17763.0，仅沿用 runFullTrust，候选无测试签名。包内和便携 EXE SHA-256 相同。先后互换启动解包 EXE 与便携版通过单实例验证，二者均为无包身份进程。
- GPL-3.0-only，版权归属 Itsukiii。EXE 内嵌许可与声明，MSIX 另附原文，保留 nlohmann/json、Fluent、Octicons 和 Apache-2.0 声明，无新增第三方运行库。17 个 [EXE 图标资源](icons.png) 与 ICO 字节匹配。发布时在同页提供完整对应源码 MacroTool-0.9.5-source.zip 和 SHA256SUMS.txt。
- [提交资料与权限说明](../store/submission.md)及[中英文政策同步稿](../store/privacy-095.md)已准备。首版通过且安装态验收通过后，在同一产品创建更新。首版退回则先处理认证反馈。

## 安装态待验步骤

本机 EnableLUA=0，未找到 Windows Sandbox 或独立虚拟机。测试桌面只能隔离窗口，无法隔离机器证书信任。

1. 在可还原的独立 Windows VM，用同一短期证书签署两个版本的副本，仅在 VM 的 LocalMachine/TrustedPeople 信任测试公钥。普通用户安装 1.0.4.0，建测试事件、组及设置，记录包身份、LocalState 文件及 ID。
2. 不卸载，退出后用 Add-AppxPackage 更新至 1.0.5.0，核对包名、版本、默认路径、全部事件和组。选择包外空目录 B，重启、修改、再重启，记录 B 的逐文件哈希。
3. 正常卸载，先核对 LocalState、注册和 B 哈希。重装后在设置选回 B，选「使用已有数据」，验证读写、无敏感内容的测试事件执行及持久化。测试恢复默认和回切。撤销 VM 快照，勿改宿主信任。

## 简体中文更新日志

现在可以在「设置 → 数据目录」选择保存位置，复制或移动设置、事件和事件组，也可以直接打开已有数据。默认保留原位置的副本。重装后，重新选择外部目录即可使用原来的数据。

简化视图支持合并连续滚轮和 Ctrl + 滚轮操作。完整视图及回放保留每次滚动和原有时间间隔。

## Reviewer notes

No sign-in is required. Use a standard Windows account and non-sensitive test data. Open Settings → 数据目录 → 更改目录… and select an empty folder outside the package. Keep the default checkbox selected and choose 复制并切换. Reopen MacroTool, verify the active folder, edit a test event and quit. After reinstalling, select the same folder and choose 使用已有数据. Check the event and event group. Select 恢复默认 to return to the default location. Compare the individual wheel actions in full view with the grouped rows in simplified view. No target application behavior is required for this comparison.

# MacroTool · Microsoft Store 提交资料

2026-12-24 候选稿，应用 0.9.4，包 1.0.4.0，简体中文。尚未发布、安装或送审。

## Partner Center

| 项目 | 填写值 |
|---|---|
| 产品名 | MacroTool |
| Identity Name | ItsukiUesugi.MacroTool |
| Publisher | CN=36E14AFA-A741-4A37-933A-C17E5789CDCA |
| PublisherDisplayName | Itsuki Uesugi |
| 文件 | MacroTool_1.0.4.0_x64.msix（未签名商店候选，不上传本机测试签名副本） |
| 平台 | Windows.Desktop，Windows 10 1809 起，x64，zh-CN |
| 类别建议 | 实用程序与工具 |
| 搜索词建议 | 键鼠录制、宏回放、重复操作、组合键、自动化 |
| 支持与联系 | https://github.com/Itsukiii/MacroTool/issues |
| 隐私政策（主要提交地址，zh-CN） | https://macrotool.itsuki.world/privacy-zh |
| Privacy policy（English） | https://macrotool.itsuki.world/privacy-en |
| 许可 | GPL-3.0-only，https://github.com/Itsukiii/MacroTool/blob/main/LICENSE |
| 完整对应源码 | https://github.com/Itsukiii/MacroTool/releases/tag/v0.9.4 中的 MacroTool-0.9.4-source.zip |

2026-12-24 免登录检查：中英文隐私政策均返回 HTTP 200，双向语言切换地址正确。Partner Center 默认填写中文地址。支持页和主分支许可页可访问。0.9.4 完整源码与发布页尚待发布，发布后请复查匿名下载，并在商店描述及许可栏保留许可与源码入口。核对账户、预留身份、定价、市场、分级和自定义许可条款后由发布者提交。不要使用旧版源码链接。

## 商店短描述

录制、编辑和回放 Windows 键鼠操作，可将多个事件安排为可重复执行的事件组。

## 商店描述

把重复的桌面操作录成事件，检查每一步，再按需回放。简化视图可以快速找到点击、拖动、组合键和连续输入。切换到完整视图，可微调每次按下、抬起和等待的时间。

- 在屏幕上取点，预览点击位置。
- 将事件与暂停排成事件组，设置循环、间隔和速度。
- 自定义录制与执行快捷键，可选悬浮窗和系统托盘。
- 在本机管理数据，无需登录。通过设置打开数据目录，彻底退出后备份。

适用于 Windows x64。录制可能包含其他应用中的输入，数据以明文保存在本机。请勿录制敏感信息。回放前请确认目标窗口和显示器布局。重置或卸载前请备份。

许可与完整对应源码（GPL-3.0-only）：https://github.com/Itsukiii/MacroTool/releases/tag/v0.9.4

## 截图顺序与图注

1. [事件列表](screenshots/events.png) · 逐步检查录制结果，调整执行参数。
2. [键盘简化](screenshots/keyboard.png) · 在同一列表查看组合键、连续输入和长按。
3. [事件组](screenshots/groups.png) · 编排多个事件及其间的等待。
4. [设置](screenshots/settings-window.png) · 设置快捷键、悬浮窗和关闭方式，打开本地数据目录或查看隐私政策。

## Restricted capability justification

MacroTool is a native Win32 desktop utility. It requires runFullTrust for user-initiated cross-application keyboard and mouse recording and playback with low-level hooks and SendInput. It runs as a standard user. Recording hooks are active only during recording sessions. During playback a keyboard hook may listen for the stop shortcut. Idle shortcuts use RegisterHotKey. The app does not elevate privileges or bypass input restrictions. Saved macros and settings are local plaintext files. There is no telemetry or upload of recordings.

## Notes for certification

No sign-in is required. The privacy policy is available in Settings and in the first keyboard recording prompt. Choose English on the policy page or open https://macrotool.itsuki.world/privacy-en directly. Use an isolated test account and a blank, normal-privilege Notepad document. Exit any portable instance including its tray icon. In MacroTool, enable keyboard capture only. Set distinct recording and playback toggle shortcuts in Settings. Start recording, cancel the first notice and verify recording did not start. Start again and accept the notice. Focus Notepad, type abc, then stop with the recording shortcut. Inspect and save the event. Select one playback, place the caret on a blank line in Notepad and use the playback shortcut. Verify abc. Delete the test event. Never type sensitive data while recording. The notice is remembered in the current settings. Use Settings → 打开数据目录 to inspect local files.

## 许可与图案核查

- 项目源码 Copyright (C) 2026 Itsukiii，[GPL-3.0-only](../../LICENSE)。二进制附 [NOTICE](../../NOTICE.txt)、完整许可和第三方原文。依据 [GPLv3 第 6 条](https://gcc.gnu.org/onlinedocs/libstdc%2B%2B/manual/appendix_gpl.html)，在分发位置明确指向免费、可持续下载的完整对应源码与构建文件。发布前核对商店附加条款及 DRM 设置，避免对 GPL 授权再加限制。
- [第三方清单](../../third_party/README.md)保留 nlohmann/json、Fluent、Octicons 的 MIT 许可及 Abseil 片段的 Apache-2.0。参见 [Apache 的 GPLv3 兼容说明](https://www.apache.org/licenses/GPL-compatibility.html)。GitHub 标识仅用于仓库入口，不暗示背书。
- 预留应用图案来自仓库 assets/MacroTool.svg，Git blob 660de3dd6389a242ea56709da0b87e37ef1106c6 与用户指定的 bf04e6af 原件一致。个人标识保留 tree_da.svg、itsuki-dark.svg 及 PNG。仓库可验证来源和转换过程，未找到独立的原创证明或商店分发授权书。上架前请 Itsuki Uesugi 确认两套图案及署名的商业分发权并留存依据。
- [商店政策 10.5.1](https://learn.microsoft.com/en-us/windows/apps/publish/store-policies)、[上架检查表](https://learn.microsoft.com/en-us/windows/apps/publish/store-readiness-checklist)、[包要求](https://learn.microsoft.com/en-us/windows/apps/publish/publish-your-app/msix/app-package-requirements)、[桌面截图要求](https://learn.microsoft.com/en-us/windows/apps/publish/publish-your-app/msix/screenshots-and-images)。后续仅在清单维护四段商店版本，按数值递增前三段，末段留零。

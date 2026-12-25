# MacroTool · Microsoft Store 提交资料

2026-12-25 候选稿，应用 0.10.0，包 1.1.0.0，简体中文。尚未发布、安装或送审。

## Partner Center

| 项目 | 填写值 |
|---|---|
| 产品名 | MacroTool |
| Identity Name | ItsukiUesugi.MacroTool |
| Publisher | CN=36E14AFA-A741-4A37-933A-C17E5789CDCA |
| PublisherDisplayName | Itsuki Uesugi |
| 文件 | dist/0.10.0-final/MacroTool_1.1.0.0_x64.msix（未签名商店候选，不上传本机测试签名副本） |
| 平台 | Windows.Desktop，Windows 10 1809 起，x64，zh-CN |
| 类别建议 | 实用程序与工具 |
| 搜索词建议 | 键鼠录制、宏回放、重复操作、组合键、自动化 |
| 支持与联系 | https://github.com/Itsukiii/MacroTool/issues |
| 隐私政策（主要提交地址，zh-CN） | https://macrotool.itsuki.world/privacy-zh |
| Privacy policy（English） | https://macrotool.itsuki.world/privacy-en |
| 许可 | GPL-3.0-only，https://github.com/Itsukiii/MacroTool/blob/main/LICENSE |
| 完整对应源码 | https://github.com/Itsukiii/MacroTool/releases/tag/v0.10.0 中的 MacroTool-0.10.0-source.zip |

首次提交 0.9.4 审核期间请勿操作。待首版上架并通过[更新验收](../0.10.0/acceptance.md)后，沿用原产品创建更新。若首版被退回，请先按原因处理。提交前同步[中英文政策稿](privacy-0100.md)，复核匿名访问与源码下载。上述 v0.10.0 地址预留，尚未发布。

## 商店短描述

录制、编辑和回放 Windows 键鼠操作，可将多个事件安排为可重复执行的事件组。

## 商店描述

把重复的桌面操作录成事件，检查每一步，再按需回放。简化视图可以快速找到点击、拖动、组合键和连续输入。切换到完整视图，可微调每次按下、抬起和等待的时间。

- 在屏幕上取点，预览点击位置。
- 将事件与暂停排成事件组，设置循环、间隔和速度。
- 自定义录制与执行快捷键，可选悬浮窗和系统托盘。
- 复制或移动到可信空目录，或重新选择已有库。默认复制保留独立旧副本。移动后如有残留，请核对再删除。卸载会清除默认数据，普通外部文件需自行删除。

适用于 Windows x64。录制可能包含其他应用中的输入，数据以明文保存在本机。请勿录制敏感信息。回放前请确认目标窗口和显示器布局。重置或卸载前请备份。

许可与完整对应源码（GPL-3.0-only）：https://github.com/Itsukiii/MacroTool/releases/tag/v0.10.0

## 截图顺序与图注

1. [事件列表](screenshots/events.png) · 逐步检查录制结果，调整执行参数。
2. [键盘简化](screenshots/keyboard.png) · 在同一列表查看组合键、连续输入和长按。
3. [事件组](screenshots/groups.png) · 编排多个事件及其间的等待。
4. [设置](../phase7/settings.png) · 设置快捷键、悬浮窗和关闭方式，打开本地数据目录或查看隐私政策。

5. [连续滚轮](../phase7/wheel.png) · 逐条保留原始动作，简化视图显示方向、累计格数和耗时。

## Restricted capability justification

MacroTool is a native Win32 desktop utility. It requires runFullTrust for user-initiated cross-application keyboard and mouse recording and playback with low-level hooks and SendInput. It runs as a standard user. Recording hooks are active only during recording sessions. During playback a keyboard hook may listen for the stop shortcut. Recording and playback shortcuts use RegisterHotKey when idle. The pointer-following auto-clicker uses SendInput and, only with a configured shortcut, global low-level keyboard or mouse hooks to detect physical presses and releases even when minimized. Optional mouse interception suppresses the matched button pair. No clicker input history is stored. The app does not elevate privileges or bypass input restrictions. Saved macros and settings are local plaintext files. There is no telemetry or upload of recordings.

## Notes for certification

No sign-in is required. The privacy policy is available in Settings and in the first keyboard recording prompt. Choose English on the policy page or open https://macrotool.itsuki.world/privacy-en directly. Use an isolated test account and a blank, normal-privilege Notepad document. Exit any portable instance including its tray icon. In MacroTool, enable keyboard capture only. Set distinct recording and playback toggle shortcuts in Settings. Start recording, cancel the first notice and verify recording did not start. Start again and accept the notice. Focus Notepad, type abc, then stop with the recording shortcut. Inspect and save the event. Select one playback, place the caret on a blank line in Notepad and use the playback shortcut. Verify abc. Delete the test event. Never type sensitive data while recording. The notice is remembered in the current settings. Use Settings → 打开数据目录 to inspect local files.

## 更新说明

新增跟随指针的连点器，可设间隔、时长、次数及全局快捷键。切换目录后自动重启，连点参数随库保存。

现在可以在「设置 → 数据目录」选择保存位置，复制或移动设置、事件和事件组，也可以直接打开已有数据。默认保留原位置的副本。重装后，重新选择外部目录即可使用原来的数据。

简化视图支持合并连续滚轮和 Ctrl + 滚轮操作。完整视图及回放保留每次滚动和原有时间间隔。

## Additional reviewer steps

On 连点器 set a count of 1. Start and move the pointer to a blank Notepad document within one second. Verify the counter stops at 1. Leave the optional global shortcut empty. Check config/autoclicker.json after migration and recovery.

Use Settings → 数据目录 → 更改目录… to select an empty folder outside LocalState. Leave 在原位置保留一份数据 checked and choose 复制并切换. After automatic restart, verify the active path, edit a test event and quit. After reinstalling, select the same folder and choose 使用已有数据. Verify the event and group. Use 恢复默认 to switch back. Record several scrolls and a Ctrl + wheel gesture in Notepad. Compare the simplified and full views. Only use non-sensitive input.

## 许可与图案核查

- 项目源码 Copyright (C) 2026 Itsukiii，[GPL-3.0-only](../../LICENSE)。二进制附 [NOTICE](../../NOTICE.txt)、完整许可和第三方原文。依据 [GPLv3 第 6 条](https://gcc.gnu.org/onlinedocs/libstdc%2B%2B/manual/appendix_gpl.html)，在分发位置明确指向免费、可持续下载的完整对应源码与构建文件。发布前核对商店附加条款及 DRM 设置，避免对 GPL 授权再加限制。
- [第三方清单](../../third_party/README.md)保留 nlohmann/json、Fluent、Octicons 的 MIT 许可及 Abseil 片段的 Apache-2.0。参见 [Apache 的 GPLv3 兼容说明](https://www.apache.org/licenses/GPL-compatibility.html)。GitHub 标识仅用于仓库入口，不暗示背书。
- 预留应用图案来自仓库 assets/MacroTool.svg，Git blob 660de3dd6389a242ea56709da0b87e37ef1106c6 与用户指定的 bf04e6af 原件一致。个人标识保留 tree_da.svg、itsuki-dark.svg 及 PNG。仓库可验证来源和转换过程，未找到独立的原创证明或商店分发授权书。上架前请 Itsuki Uesugi 确认两套图案及署名的商业分发权并留存依据。
- [商店政策 10.5.1](https://learn.microsoft.com/en-us/windows/apps/publish/store-policies)、[上架检查表](https://learn.microsoft.com/en-us/windows/apps/publish/store-readiness-checklist)、[包要求](https://learn.microsoft.com/en-us/windows/apps/publish/publish-your-app/msix/app-package-requirements)、[桌面截图要求](https://learn.microsoft.com/en-us/windows/apps/publish/publish-your-app/msix/screenshots-and-images)。后续仅在清单维护四段商店版本，按数值递增前三段，末段留零。

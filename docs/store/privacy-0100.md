# 0.10.0 隐私页面同步稿

下列段落用于替换现有双语页面中的保存与删除说明。同步时也请更新适用版本、日期及首次确认段落，保留原联系方式和其他条款。仅供发布者审核，尚未更改线上页面。

## [简体中文](https://macrotool.itsuki.world/privacy-zh)

适用于 MacroTool 0.10.0，Microsoft Store 包 1.1.0.0。

便携版默认保存在程序目录，商店版默认使用当前用户的 LocalState。你可以在设置中选择其他文件夹。应用在默认目录中保存定位信息，包括所选绝对路径、库标识以及必要时的键盘录制重新确认标记。复制或移动同一库会保留键盘录制确认状态，选用已有库后会再次提示。

连点器跟随当前指针发送鼠标点击。快捷键默认关闭。绑定后，即使窗口最小化，应用也会按需全局监听键盘或鼠标输入来判断触发与松开。开启拦截会阻止匹配的实体鼠标按键及对应抬起传给其他应用。可在连点器中清除绑定。连点器不保存输入历史或统计。参数及快捷键以明文保存在活动目录的 config/autoclicker.json，随库复制或移动。切换目录后应用自动重启，定位信息可包含外部库快捷键待确认标记。

设置、事件、事件组及升级备份以明文保存。录制可能还原输入内容，请只选择可信目录。有权限的其他用户、共享存储或云盘服务可能访问或同步这些文件。应用不会主动上传录制内容。

复制会保留原位置的独立副本，以后的更改仅写入活动目录。移动会在新库验证并启用后尝试删除已迁移且未改变的源文件，占用、变更或中断可能留下副本。卸载或重置商店版会清除其默认数据及定位信息，其他应用包的 LocalState 也可能随相应应用卸载而清除。普通外部目录中的文件不会随本应用卸载清除，重装后须手动重新选择。要彻底删除，请先确认各副本路径，完全退出，再分别删除各位置中属于本应用的 settings.json、config 内库文件及相关 .v1.bak 备份，并清除默认位置的 data-location.json。另行管理共享或云端的副本。

## [English](https://macrotool.itsuki.world/privacy-en)

Applies to MacroTool 0.10.0, Microsoft Store package 1.1.0.0.

By default, the portable edition uses the executable's folder and the Store edition uses the current user's LocalState. You can select a different folder in Settings. The default location holds a locator with the selected absolute path, library ID and, when needed, a flag requiring a new keyboard recording acknowledgement. Copying or moving the same library preserves the acknowledgement. Opening an existing library requires confirmation again before keyboard recording.

The auto-clicker follows the pointer. Its shortcut is off by default. When configured, it monitors global keyboard or mouse events as needed to detect activation and release, even when minimized. Optional interception blocks the matching physical mouse press and release from reaching other apps. Clear the binding to disable it. The clicker saves no input history or statistics. Parameters and the binding are stored as plaintext in config/autoclicker.json in the active folder and copied or moved with the library. Switching folders restarts the app. The locator may flag an external shortcut for confirmation.

Settings, events, event groups and upgrade backups are plaintext. Recordings may reveal what you typed. Choose a trusted folder. Other authorized users, shared storage providers or cloud sync services may access or replicate the files. MacroTool does not upload recordings.

Copy keeps an independent snapshot. Later changes go only to the active folder. Move attempts to remove verified, unchanged source files after the destination has been validated and activated. Locked or changed files and interruptions can leave copies. Uninstalling or resetting the Store app clears its default data and locator. Another package's LocalState may be cleared when that package is removed. Ordinary external folders survive removal of this app. Select the folder again after reinstalling. To erase all copies, note each location, quit completely, then remove MacroTool's settings.json, library files under config and associated .v1.bak backups at each location. Remove data-location.json from the default location. Manage any shared or cloud copies separately.

# 第三方代码与图标

| 内容 | 原始来源 | 随附许可 |
|---|---|---|
| json.hpp | [nlohmann/json v3.12.0](https://github.com/nlohmann/json/tree/v3.12.0) | [MIT](nlohmann/LICENSE.MIT) |
| json.hpp 内的 [Abseil 片段](https://github.com/abseil/abseil-cpp/tree/10cb35e459f5ecca5b2ff107635da0bfa41011b4) | Copyright 2018 The Abseil Authors | [Apache-2.0](nlohmann/Apache-2.0.txt) |
| 工具栏与动作图标 | [Microsoft Fluent UI System Icons](https://github.com/microsoft/fluentui-system-icons/tree/acc9fdaa5aa29883ff9acf9b5c944c18d2eb7331/assets)，20 Regular | [MIT](fluent/LICENSE) |
| GitHub 标记 | [GitHub Primer Octicons](https://github.com/primer/octicons/blob/main/icons/mark-github-24.svg)，[24 单位轮廓原件](octicons/mark-github-24.svg) | [MIT](octicons/LICENSE) |

[MIT](https://www.gnu.org/licenses/license-list.html#Expat) 和 [Apache-2.0](https://www.apache.org/licenses/GPL-compatibility.html) 与 GPLv3 兼容。上游版权及许可保留不变，见 [NOTICE.txt](../NOTICE.txt) 和原始头文件。程序资源 104–108 分别包含 JSON、Octicons、Fluent、Abseil 的许可及项目许可证，109 为版权声明。GitHub 图形只用于项目仓库链接。个人树形标识源自仓库的 [tree_da.svg](../assets/tree_da.svg)，使用固定浅色的 [itsuki-dark.svg](../assets/itsuki-dark.svg)。应用 ICO 从 [MacroTool.svg](../assets/MacroTool.svg) 生成。

[icons.h](../native/icons.h) 保存转换后的矢量路径，作为构建输入。将 SVG 坐标转成绝对坐标，展开简写和弧段并等比居中到 20 × 20 单位，坐标以千分之一单位存储。命令 0–4 分别表示闭合、起点、直线、二次和三次贝塞尔曲线，-1 结束。运行时按需生成 Direct2D 几何路径，按目标 DPI 绘制。开发时使用 svgpath 2.6.0 做一次性坐标变换，无需向应用链接或分发该工具。

Fluent 轮廓按资源文件名选取，别名包括 Plus 对应 Add，Chevron 对应 Chevron Down，Check 对应 Checkmark，Close 对应 Dismiss，Trash 对应 Delete，Mouse 对应 Cursor Click，Group 对应 Layer，List 对应 Text Bullet List，Sliders 对应 Options，Clear 对应 Eraser，Min 对应 Subtract，Move 对应 Arrow Move，NewRecord 对应 Arrow Counterclockwise，Append 对应 Add Circle，Event 对应 Flash。图钉使用可旋转的独立直线几何。

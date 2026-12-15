<p align="center">
  <img src="resources/icon.png" width="86" alt="nodepad+++ 图标">
</p>
<h1 align="center">nodepad+++</h1>
<p align="center"><strong>Windows 本地图文笔记与纯文本编辑器</strong></p>
<p align="center">把截图、表格、代码和流程图写进同一份 Markdown，随手记录，也能导出 Word。</p>

<p align="center">
  <a href="https://github.com/zbc-ly/nodepad-plus-plus-plus/releases"><img alt="下载 Windows 便携版" src="https://img.shields.io/badge/下载-Windows_x64-245e46"></a>
  <img alt="当前版本 0.19.2" src="https://img.shields.io/badge/版本-0.19.2-536b63">
  <img alt="C++ 和 Qt 6" src="https://img.shields.io/badge/C%2B%2B-Qt_6-456d62">
</p>

<p align="center">
  <a href="#下载与开始">下载与开始</a> ·
  <a href="#功能展示">功能展示</a> ·
  <a href="#与-notepad-怎么选">与 Notepad++ 怎么选</a> ·
  <a href="#从源码构建">从源码构建</a>
</p>

![研发计划与周报汇报界面：支持有序序号、待办清单、提示框、语法高亮代码框、精确表格与一键导出 Word](docs/screenshots/hero-rd-plan-light.png)

## 下载与开始

1. 从 [GitHub Releases](https://github.com/zbc-ly/nodepad-plus-plus-plus/releases) 下载 Windows x64 便携 ZIP，完整解压到一个可写目录。
2. 打开 `nodepad+++.exe`，选择一个本地文件夹作为笔记工作区。
3. 按 **Ctrl+N** 新建 Markdown 图文笔记，或按 **Ctrl+Shift+N** 新建 TXT。直接粘贴截图，第一次按 **Ctrl+S** 默认落到工作区根目录，也可从列表点进子目录。

流程图预览需要 [Microsoft Edge WebView2 Runtime](https://developer.microsoft.com/microsoft-edge/webview2/)。Mermaid 渲染文件随软件分发，可离线使用。

## 功能展示

### 图文排障、曜石暗色主题与 Word 导出

支持 **清朗亮系** 与 **曜石暗系** 一键无缝切换。截图可原比例粘贴到正文，支持 1:1 清晰显示、原图查看与拖动缩放；表格可批量调整选区的列宽、行高和对齐。**Ctrl+/** 在图文与源码间切换，**Ctrl+F / Ctrl+H** 支持正则文内查找替换，**Ctrl+Shift+W** 离线导出带图片、表格与代码高亮的 `.docx`（自动保持纸面配色，Word 会重新分页，Mermaid 在 Word 中保留为源码）。

![曜石暗色主题图文排障复盘界面，包含监控截图缩放、提示框、SQL 代码高亮与正则文内查找浮层](docs/screenshots/dark-incident-report.png)

### Mermaid 离线流程图（源码与画布联动编辑）

**Ctrl+Shift+M** 打开分栏预览。左侧编辑 Mermaid 源码，右侧实时离线渲染，支持滚轮缩放、拖拽平移和无损 SVG 导出；常见流程图节点还可以直接在画布上双击改文字、添加后续节点和拖拽连线，修改即时写回源码。

![Mermaid 流程图源码与离线画布实时联动，支持画布内双击编辑节点文字与导出 SVG](docs/screenshots/mermaid-flow.png)

### 本地工作区归档、历史版本对照与恢复

**Ctrl+P** 按名称快速打开，**Ctrl+K** 全文搜索工作区正文，**F11** 进入专注写作。临时笔记自动保存草稿，重启工作区后可无缝继续；正式笔记自动压缩保留最近 30 份本地历史版本，按 **Ctrl+Alt+H** 即可左右对照差异并一键恢复。

![本地 30 份历史版本左右差异对照、工作区按目录保存窗口与离线 Word 交付](docs/screenshots/history-workspace-delivery.png)

## 与 Notepad++ 怎么选

**nodepad+++ 的优势是把图文记录、整理和交付放在同一个工作区。** 写排障记录时，可以直接贴截图、整理表格、补流程图，最后导出 Word。Notepad++ 更适合编辑代码、配置、日志和各类纯文本文件。

| 工作场景 | nodepad+++ | Notepad++ |
| --- | --- | --- |
| 写图文说明、会议纪要、排障记录 | 内置 Markdown 图文编辑、截图缩放、表格调整、Word 导出 | 官方编辑器以文本和源码为主，可通过插件扩展 |
| 写 Mermaid | 内置源码与预览分栏、常见节点可视化编辑和 SVG 导出 | 可作为文本编辑器编辑 Mermaid 源码，预览通常通过扩展或外部工具 |
| 整理本地资料、找回改动 | 文件夹工作区、全文搜索、草稿恢复、历史版本比较 | 提供文件夹工作区、会话恢复和备份设置 |
| 批量改代码、处理不同编码的文本 | UTF-8 TXT、Markdown 源码、正则查找替换 | 多编码处理、宏录制回放、插件管理与更丰富的源码编辑功能 |

对比基于两款软件的内置功能，Notepad++ 的扩展能力见 [官方用户手册](https://github.com/notepad-plus-plus/npp-usermanual)。

## 文件放在哪里

正文是工作区中的 `.md` 和 `.txt`。图片、草稿、历史和会话存放在工作区的 `.nodepad/`。表格尺寸和图片显示尺寸由同目录的布局文件记录。迁移时复制整个工作区目录即可保留正文、图片和布局。

## 从源码构建

项目使用 C++17、Qt 6.8.3 和 MinGW，构建脚本使用 CMake 与 Ninja。安装方式、WebView2 SDK 和测试说明见 [开发与使用说明](native/README.md)。

```powershell
powershell -ExecutionPolicy Bypass -File scripts/build-native.ps1 -Test -Package
```

截图来自程序的示例工作区。第三方组件许可见 [Qt 随包许可](native/licenses/) 和 [Mermaid 许可](resources/mermaid/LICENSE)。

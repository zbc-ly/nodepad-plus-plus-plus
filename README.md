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
  <a href="#功能截图">功能截图</a> ·
  <a href="#与-notepad-怎么选">与 Notepad++ 怎么选</a> ·
  <a href="#从源码构建">从源码构建</a>
</p>

![浅色编辑界面，包含工作区、表格编辑工具、提示框和代码块](docs/screenshots/editor-light.png)

## 下载与开始

1. 从 [GitHub Releases](https://github.com/zbc-ly/nodepad-plus-plus-plus/releases) 下载 Windows x64 便携 ZIP，完整解压到一个可写目录。
2. 打开 `nodepad+++.exe`，选择一个本地文件夹作为笔记工作区。
3. 按 **Ctrl+N** 新建 Markdown 图文笔记，或按 **Ctrl+Shift+N** 新建 TXT。直接粘贴截图，第一次按 **Ctrl+S** 默认落到工作区根目录，也可从列表点进子目录。

流程图预览需要 [Microsoft Edge WebView2 Runtime](https://developer.microsoft.com/microsoft-edge/webview2/)。Mermaid 渲染文件随软件分发，可离线使用。

## 功能截图

### 图文编辑与 Word 导出

截图可粘贴到正文，支持原图查看、拖动缩放。表格可批量调整选区的列宽、行高和对齐。**Ctrl+/** 在图文与源码间切换，**Ctrl+Shift+W** 导出带图片和表格的 `.docx`。Word 会重新分页，Mermaid 在 Word 中保留为源码。

<details>
<summary>查看暗色主题与文内查找</summary>

![暗色编辑界面与查找浮层](docs/screenshots/editor-dark.png)

</details>

### Mermaid 流程图

**Ctrl+Shift+M** 打开预览。左侧改 Mermaid 源码，右侧实时预览，可缩放、平移和导出 SVG。常见流程图节点还可以在画布上改文字、添加后续节点和连线。

| 离线预览 | 画布内编辑节点 |
| :---: | :---: |
| <img src="docs/screenshots/mermaid-preview.png" width="320" alt="暗色 Mermaid 流程图预览"> | <img src="docs/screenshots/mermaid-edit.png" width="320" alt="在画布上修改流程图节点文字"> |

### 工作区与恢复

**Ctrl+P** 按名称快速打开，**Ctrl+K** 搜工作区正文，**F11** 进入专注编辑。临时笔记自动保存草稿，重新打开工作区后可继续编辑。正式笔记最多保留最近 30 份历史版本，按 **Ctrl+Alt+H** 可比较和恢复。

<details>
<summary>查看工作区保存窗口和历史对比</summary>

![首次保存时可直接从工作区列表选择目录](docs/screenshots/save-workspace.png)

![历史版本与当前正文左右对照](docs/screenshots/history.png)

</details>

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

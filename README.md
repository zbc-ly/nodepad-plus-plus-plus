<p align="center">
  <img src="resources/icon.png" width="86" alt="nodepad+++ 图标">
</p>
<h1 align="center">nodepad+++</h1>
<p align="center"><strong>Windows 本地图文笔记与纯文本编辑器</strong></p>
<p align="center">把截图、表格、代码和流程图写进同一份 Markdown，随手记录，也能导出 Word。</p>

<p align="center">
  <a href="https://github.com/zbc-ly/nodepad-plus-plus-plus/releases"><img alt="下载 Windows 便携版" src="https://img.shields.io/badge/下载-Windows_x64-245e46"></a>
  <img alt="当前版本 0.21.0" src="https://img.shields.io/badge/版本-0.21.0-536b63">
  <img alt="C++ 和 Qt 6" src="https://img.shields.io/badge/C%2B%2B-Qt_6-456d62">
  <a href="LICENSE"><img alt="MIT License" src="https://img.shields.io/badge/开源协议-MIT-2f6f55"></a>
</p>

<p align="center">
  <a href="#下载与开始">下载与开始</a> ·
  <a href="#功能展示">功能展示</a> ·
  <a href="#开发背景">开发背景</a> ·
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

### 内置 AI 助手与 Mermaid AI 生成 / 修复

**Ctrl+Shift+Y** 打开右侧 AI 助手面板（支持 OpenAI 兼容接口与本地 Ollama，API Key 使用 Windows DPAPI 加密存储在本地 `nodepad-ai.json` 中，不随安装包分发）。支持流式 Markdown 对话、自定义 Prompt 模板、**Ctrl+Shift+G** 对选区快速执行 AI 指令、工作区只读检索与大日志按日期精确提取工具调用，以及在 Mermaid 预览面板中一键 **AI 生成流程图** 与语法报错时的 **AI 自动修复**。

### 本地工作区归档、按需文档目录与历史恢复

**Ctrl+P** 按名称快速打开，**Ctrl+K** 全文搜索工作区正文，**F11** 进入专注写作。新增 **Ctrl+Shift+D** / 右键快捷插入日期分隔线、当前时间与小节分隔线（TXT 与 MD 通用，单步 `Ctrl+Z` 可撤回）；新增 **Ctrl+Shift+I** 右侧「按需汇总」文档目录面板，支持大 TXT 日志按 `YYYY-MM` 年月分组折叠、正倒序切换、行号标注、实时筛选与精准跳转，打字与粘贴零性能开销。临时笔记自动保存草稿，正式笔记自动压缩保留最近 30 份本地历史版本（**Ctrl+Alt+H** 左右对照恢复）。

![本地 30 份历史版本左右差异对照、工作区按目录保存窗口与离线 Word 交付](docs/screenshots/history-workspace-delivery.png)

## 开发背景

日常研发与办公中，我之前一直习惯用 Notepad++ 随手记东西——启动快、轻量、不折腾。但用久了以后，在实际工作场景里逐渐遇到了一些纯文本编辑器难以满足的定制化需求：

- **工作汇报与方案汇报必须图文结合**：研发计划、项目周报、架构评审方案如果只用纯文本 `.txt` 发出去，缺少重点标注、表格结构和现场截图，领导和跨部门同事很难一眼看懂；但每次为了汇报再打开重型文档软件从头排版，又非常打断日常记录的节奏。
- **高频排版能力希望开箱即用**：写技术方案与排障复盘时，经常需要用**提示框**标出风险与结论、用**代码框**保留清晰语法高亮、把**截图与表格**自然融合在同一篇正文里，有时还要顺手补一张架构或发布流程图，纯文本工具很难顺畅完成。
- **技术方案需要直接写好、统一管理**：平时沉淀下来的技术方案、评审纪要和运行日志，如果散落在桌面或不同软件里很难查找和回溯，希望能在一个纯本地工作区里按目录写好、分类归档、全文搜索并留存历史版本。

因此做了 **nodepad+++** —— 延续本地轻快、多标签、随时打开即写的顺手体验，同时把**提示框、代码框、图文表格融合、离线 Mermaid 流程图、本地目录管理与一键导出 Word** 收拢到同一个工具里。平时像记事本一样随手写好沉淀，需要向上汇报或对外同步时，直接交付清晰专业的图文文档。

## 文件放在哪里

正文是工作区中的 `.md` 和 `.txt`。图片、草稿、历史和会话存放在工作区的 `.nodepad/`。表格尺寸和图片显示尺寸由同目录的布局文件记录。迁移时复制整个工作区目录即可保留正文、图片和布局。

## 从源码构建

项目使用 C++17、Qt 6.8.3 和 MinGW，构建脚本使用 CMake 与 Ninja。安装方式、WebView2 SDK 和测试说明见 [开发与使用说明](native/README.md)。

```powershell
powershell -ExecutionPolicy Bypass -File scripts/build-native.ps1 -Test -Package
```

截图来自程序的示例工作区。第三方组件许可见 [Qt 随包许可](native/licenses/) 和 [Mermaid 许可](resources/mermaid/LICENSE)。

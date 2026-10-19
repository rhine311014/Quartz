# Q14g 计划：翻译与缩放（用户文字的多语言、语言选择、设计页 100% 缩放）

设计：`docs/superpowers/specs/2026-10-19-quartz-q14g-translate-zoom-design.md`（R1–R12）。工作树照旧 `.claude/worktrees/q14-designer`（Q14f 本地提交之后接着做）。
用例名英文、含 `Q14g`；纯判据放无部件的函数里（QCoreApplication 用例），界面走子进程。

## T1 纯逻辑与文档模型

- 新 `布局/UiI18n.h/.cpp`：可翻的键、套译文、视图名、导出 / 导入 `.ts`、`i18n` 属性的收拾。
- `UiView::mapNames` 与 JSON `names`、`operator==`、修复；`UiCatalog` 收拾控件时收拾 `i18n`；种类 `languageSelect`。
- 用例：新 TestUiI18n、TestUiDoc。

## T2 编辑会话与设计页

- `UiEditSession`：`setTranslation` / `setViewNameTranslation` / `importTranslations`；表格改行列丢出界单元格的译文。
- 属性面板「翻译」组（控件可翻属性、表格单元格、视图名）；工具条「导出翻译…」「导入翻译…」（用例走钩子）；「100%」档位与 Ctrl+0。
- 用例：TestUiEditSession。

## T3 运行画面

- `m_strUiLang`（启动取 `i18n::current()`）；建 / 重配控件套译文；页签名、对话框标题按语言；`LanguageSelectWidget` 与 `onLanguageChosen`（写设置、审计、重配、底栏说重启）。

## T4 界面子进程场景 `i18n` 与文档

- 场景见设计 §4；CONTEXT（用户文字翻译、语言选择）、`src/09界面/README.md`、README 一段、取舍记录、ADR 0038（用户文字的译文存在画面文档里、运行时即时切、程序文字照旧重启）、译文。

## 实际差异

- T1：新 API `uiSourceLanguage` / `uiTranslation` / `uiWithTranslation` / `uiNormalizeViewNames` / `kUiI18nKey`；导入核 `<source>`（源文字变了的单独计数）、按字节与按字两种入口、认 `<numerusform>`、拒别的语言的文件；导出写 `sourcelanguage`；
  值清单与连了开放项的格不可翻；TestUiDoc 种类数 33 → 34。
- T2：单元格的译文放在单元格编辑器下面一行（`cellTr:<语言>`），翻译组只列文字类属性，视图名译文在工作区组；设计页 `setTsFilePickerForTests` 钩子，导出 / 导入前 `commitPending`、文件框回来核会话序号、
  `QSaveFile` 原子写、32 MB 上限、缺省放 recipes 根、目标语言取第一个非源语言；工作区套 `QScrollArea`，画布 `setActualSize` / `actualSize` / `zoomChanged` / `syncMinimumForZoom`；打开回到适应窗口。
- T3：`onLanguageChosen` 改成公开的 `setUiLanguage`（排队连接、用例直接调）；换语言整批重建（没有原地重配）、开着的对话框关掉、先交拿焦点的编辑框；设置与此刻不一致时照写；对话框按钮悬停按语言；下拉项「中文 (zh)」。
- T4：i18n 场景覆盖语言选择（标签 / 对话框按钮 / 页签 / 对话框标题 / 表格 / 函数图 / 按钮）、设置写回与审计内容、同一种不动、换文档换角色不变、认不出回落、关对话框、设计页翻译组 / 单元格译文行 / 视图名、
  导出导入（没交的也导出、导入后面板与存盘、源文字变了不套、不是 .ts）、100%（滚动条、点选、Ctrl+0、改尺寸、重开回到适应窗口）、预览。

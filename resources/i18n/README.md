# 界面译文（resources/i18n）

设计：`docs/superpowers/specs/2026-09-29-quartz-p6-i18n-sdk-design.md`（裁定 P6-a … P6-i）。

- **源文字是中文**，写在 `tr("…")`（QObject 子类里）或 `QCoreApplication::translate("<类名或文件名>", "…")`（自由 / 静态函数里）。
- `quartz_en.ts`：英文译文（lupdate 管，进库）。构建时 lrelease 成 `.qm`、嵌进程序的 `:/i18n/`（`src/10应用/CMakeLists.txt`、`src/tests/CMakeLists.txt`）。
- 语言在「系统设置 → 界面语言」选，**重启生效**；中文什么都不装（没有译文就是中文原样，用例不受影响）。
- 日志、审计、导出（CSV）不随界面语言变——审计与日志调用里的中文不包翻译调用；与数据比对的中文在行尾写 `// i18n: skip`。

## 流水线（`scripts/i18n.py`）

```
python scripts/i18n.py update                 # lupdate 扫界面源码 → quartz_en.ts；同一句原文别处有译文的自动补上
python scripts/i18n.py todo .tmp_test/todo.json  # 没译的列成 JSON，把每条的 "en" 填上
python scripts/i18n.py fill .tmp_test/todo.json  # 写回 .ts
python scripts/i18n.py check [路径 …]          # 源码里没包进翻译调用的中文（缺省查已迁完的块）；改了词法先跑 selftest
python scripts/i18n.py stats                  # 各上下文已译 / 未译
python scripts/i18n.py wrap <文件> [上下文]     # 把一个文件里漏包的中文 QStringLiteral 包进 tr() / translate()；包完逐处过一眼（数据字改回并标 skip）
```

`TestI18n` 查 `quartz_en.ts` 里没有没译完的条目——界面加了新字而没跑流水线，全量就红。

## 术语表（英文界面的统一译法）

| 中文 | English | 说明 |
|---|---|---|
| 工位 | Station | |
| 节点 | Node | 流程里的一个算子实例 |
| 算子 / 工具 | Tool | |
| 方案 | Recipe | 一整套工位 + 流程 + 参数 |
| 调机态 / 生产态 | Setup mode / Run mode | |
| 操作员 / 工程师 / 管理员 | Operator / Engineer / Administrator | |
| 试跑 | Trial run | |
| 运行到此 | Run to Here | |
| 检查项 | Check item | |
| 判定（节点 / 列） | Judge（节点）/ Verdict（结果列） | |
| 合格 / 不合格 | OK / NG | 界面照旧写 OK / NG |
| 提示（Warn 级） | Warn | |
| 上限 / 下限 | Upper limit / Lower limit；表头 Max / Min | |
| 存图 | Image saving | |
| 诊断包 | Diagnostic package | |
| 确定 / 取消 / 关闭 | OK / Cancel / Close | |
| 「…」引号 | "…" | 英文里用直引号 |
| 对位 / 对位工位 | Alignment / Alignment station | 20261005 BV 对位复刻 P1-6a |
| 品种 | Product | BV 的 Job；品种号写 NNN（001 起） |
| 补偿 / 下料补偿 | Offset / Unload offset | |
| 平台 / 中间平台 | Stage / Intermediate stage | |
| 旋转中心 | Rotation center | |

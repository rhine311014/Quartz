# 视觉体系原型（P3-0）

> 原型 · 用完即弃：回答「P3 视觉体系长什么样」。不是产品代码；用户 10-28 选定的结论写在设计 `docs/superpowers/specs/2026-10-28-quartz-p3-visual-system-design.md`，真软件照设计做。

- 在线版（Artifact，私有）：https://claude.ai/artifact/8GbPzQU873k6RB6PqVGZuh
- 源文件：`quartz-visual-system.html`（单文件，没有 `<html>/<head>` 外壳，发布 Artifact 用的就是它；图标从 jsdelivr 载 lucide@0.460.0）
- 五屏：生产画面 / 调机 · 检测工位 / 设备 · 通讯 / 叠加图形 / 控件清单；三方案：现状（main 2c45e46d 的样子）/ A 蓝灰层次 / B 石墨紧凑；软件深浅两套
- 用户选择：**A**，顶栏入口图标加字，区块要 28 px 标题条

本地看：在本目录外套一层 `<!doctype html><meta charset="utf-8">` 再用 `python -m http.server` 打开（直接双击没有字符集声明会乱码）。
验收（改了就走一遍）：Playwright 逐屏 × 三方案 × 深浅检查顶栏 / 底栏 `scrollWidth <= clientWidth`；390 宽页面不横滚；控制台除 favicon 404 外无报错。

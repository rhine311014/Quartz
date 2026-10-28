# 界面图标（Lucide）

- 来源：[Lucide](https://lucide.dev) 的 `lucide-static@0.460.0`（jsdelivr），2026-10-28 下载，原样未改；许可证 ISC，全文见同目录 `LICENSE`。
- 用法：界面代码只通过 `src/09界面/主题/Icons.h`（`themedIcon` / `iconImage`）取图标，按名字（文件名去掉 `.svg`）引用；
  SVG 里的 `currentColor` 在运行时换成令牌色，按屏幕缩放比渲染。不要在业务代码里直接 `QIcon(":/icons/x.svg")`——那样不着色、也不跟主题。
- 加图标：从同一版本下载对应的 `<名字>.svg` 放进本目录，重新配置 CMake（`file(GLOB … CONFIGURE_DEPENDS)` 会收进资源）。

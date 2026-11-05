# BV 降为兼容模式：一种触发源，不再是装配的执行核心

《机器视觉探索》10-10 定稿：装配对标凌云光 VisionAssembly Pro，BetterVision 复刻只当可复用资产。BV 的 PLC 指令与寄存器协议改成「BV 兼容模式」触发源，把指令翻译成动作、按 BV 格式回复；装配逻辑全部在装配工位的节点里。P1 / P2 的 golden 用例在新引擎上全过之后，BV 工位切到新引擎，`AlignEngine` 下线。在此之前两者并存，现有 BV 工位照常跑。

## Consequences

- 对位数学库 `quartz_align_math` 继续用，作为工步节点的内部实现。
- BV 没有贴后复检指令（FCHC 是候补 ACF 检测），复检在 BV 兼容模式下走通用命令。

> 修订（2026-11-02，对照清单 U2，已被推翻）：BV 不降为兼容模式，整套删除——对位引擎、BV 导入、BV 对位页、按品种模板、BV 的 PLC 指令与寄存器协议、基恩士上位链路 BV 口径（`pcLinkBv`）、超时保链（`keepLinkOnTimeout`）、BV 粗定位工具都不再有。保留：对位数学库 `quartz_align_math`（去掉 AlignSizeCheck、BvNumeric）、位置端口接口（挪到 `装配/IPositionPort.h`）、PLC 字读写接口（改名 `运行时/IWordIo.h`）、参考文档 `docs/reference/bettervision`。装配位置工位的 Mark 改用形状匹配；老方案打开时 BV 粗定位节点换成形状匹配、`pcLinkBv` 通道换成普通 `pcLink`、`align` 段丢掉，各提醒一次。

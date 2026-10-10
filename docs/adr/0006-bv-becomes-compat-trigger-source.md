# BV 降为兼容模式：一种触发源，不再是装配的执行核心

《机器视觉探索》10-10 定稿：装配对标凌云光 VisionAssembly Pro，BetterVision 复刻只当可复用资产。BV 的 PLC 指令与寄存器协议改成「BV 兼容模式」触发源，把指令翻译成动作、按 BV 格式回复；装配逻辑全部在装配工位的节点里。P1 / P2 的 golden 用例在新引擎上全过之后，BV 工位切到新引擎，`AlignEngine` 下线。在此之前两者并存，现有 BV 工位照常跑。

## Consequences

- 对位数学库 `quartz_align_math` 继续用，作为工步节点的内部实现。
- BV 没有贴后复检指令（FCHC 是候补 ACF 检测），复检在 BV 兼容模式下走通用命令。

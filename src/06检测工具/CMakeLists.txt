# 20260903 ZJH 每个子目录一个 SHARED target（spec §12）；S1 起在这里逐个 add_subdirectory
add_subdirectory(00模板)
add_subdirectory(01图像源)
add_subdirectory(02形状匹配)
add_subdirectory(03卡尺)
add_subdirectory(04找圆)
# 20260913 ZJH M5-T3：像素转物理（A-19）。把上游像素读数按工位标定换算成 µm/mm 并按物理单位判上下限
add_subdirectory(05像素转物理)
add_subdirectory(06判定)
add_subdirectory(10斑点)
add_subdirectory(11浓淡检测)
add_subdirectory(12拟合直线)
add_subdirectory(13几何运算)
add_subdirectory(14一维码)
add_subdirectory(15二维码)
add_subdirectory(16OCR)
# 20260913 ZJH M4-P5：三个通信节点（O-02 通信层的算子出口）。它们只经 abi::ICommAccess 访问通信，
# 不链 quartz_comm、也不链 Qt6::Network——算子看不见 socket，这是分层约束不是巧合
add_subdirectory(07PLC读)
add_subdirectory(08PLC写)
add_subdirectory(20发送结果)
# 20260913 ZJH M2-T1：位置修正（A-06 / 基恩士 K8「位置修正是所有工具的第一步」）
# 20261103 ZJH 17位置修正（Fixture）整个删掉（用户 11-03：匹配自己就发基准，下游直接跟它；老方案装载时摘掉，见 01视觉内核/RetiredTools.h）
add_subdirectory(18计算)   # 20260929 ZJH P5b：计算（按表达式算上游的值并判上下限）
# 20260913 ZJH M6a：预处理（A-01，五段定序流水；帧平均走自研 SIMD 内核）
add_subdirectory(21预处理)
# 20260913 ZJH M6a：几何校正（A-02，摆正 / 圆环展开 / 裁剪缩放，均可跟随基准）
add_subdirectory(22几何校正)
# 20260913 ZJH M6b：找椭圆 / 找矩形 / 找顶点（A-11）。前两个与找圆同款 metrology 骨架，
# 第三个是两边求交（有意不用灰度角点检测器，理由在 25找顶点/FindCornerParams.h 的头注）
add_subdirectory(23找椭圆)
add_subdirectory(24找矩形)
add_subdirectory(25找顶点)
# 20260913 ZJH M6b：卡尺阵列（A-15，沿线/弧均匀布 N 个卡尺，量的是「这一条上均匀不均匀」）
add_subdirectory(26卡尺阵列)
# 20260913 ZJH M6c：轮廓缺陷（A-17，实测轮廓与稳健拟合出的理想几何之差 → 缺口/毛刺段）
add_subdirectory(27轮廓缺陷)
# 20260913 ZJH M6c：差分比对（A-22，多张 OK 图训方差模型；判据来源是**样本**，要示教）
add_subdirectory(29差分比对)
# 20260913 ZJH A-46：成像质量闸门（削顶/压黑/清晰度/对比度四条各自判，只判不改图）
add_subdirectory(30成像质量)
# 20260916 ZJH M6e P1：表面纹理（书 7.4/8.3/9.3/16.3–16.5：频域带通 / Laws / 顶帽底帽 + 共生矩阵四特征）
add_subdirectory(31表面纹理)
# 20260916 ZJH M6e P2：划痕（书 10.2.3 / 16.2：lines_gauss 亚像素脊线 → 长度筛 → 条数/最长/总长/最宽）
add_subdirectory(32划痕)
# 20260916 ZJH M6e P4：灰度相关匹配 NCC（书 11.1.2 / 11.4.2，缺口存档 A-07：失焦、轻微形变、纹理件用它）
add_subdirectory(33灰度匹配)
# 20260916 ZJH M6e P5：形变匹配（书 11.4.5–11.4.7：局部形变 / 透视形变 / 描述符，一个节点三种模式）
add_subdirectory(34形变匹配)
# 20260918 ZJH P3（用户 09-18 对照参考软件 XXVision）：五个通用图像节点——二值化、两图运算、
# 固定几何变换、边缘图、颜色提取。前三个补的是「一张图进一张图出」的常规手段，
# 后两个补的是本项目此前完全没有的两类产物：边缘图与彩色处理
add_subdirectory(35二值化)
add_subdirectory(36图像运算)
add_subdirectory(37图像变换)
add_subdirectory(38边缘图)
add_subdirectory(39颜色提取)
# 20260923 ZJH 用户 09-22：「现场有高低差，这个算法可以在视野内让成像完全一致进行检测」。
# 两个都治高低差，但治的不是同一件事——光度立体治**明暗不均**（把倾斜造成的明暗抹平），
# 景深融合治**虚实不均**（把超出景深而糊掉的部分补清楚）。两者都要 HALCON 3D Metrology 模块
add_subdirectory(40光度立体)
add_subdirectory(41景深融合)
# 20260923 ZJH 用户 09-23：「这个工具应该是在当前图片上把模糊的那一部分变清晰吧，不需要升降 Z 轴拍两次」
# ——他说的是景深融合，而那个确实非拍多张不可（糊掉的细节物理上不在传感器上了）。
# 这个节点才是他要的：单张图上的锐化与反卷积。能救"整张有点发软"，救不了"这块清楚那块糊"
add_subdirectory(42去模糊)
# 20260927 ZJH ④ 条件跳过（用户 09-27「没走到的分支 = 中性跳过、不算 NG」）：「条件」门控节点，谁跑谁不跑由引擎定
add_subdirectory(43条件)
# 20260930 ZJH 深度学习分类（DlClassify）：scripts/new_tool.ps1 生成
add_subdirectory(44深度学习分类)
# 20260930 ZJH 深度学习异常检测（DlAnomaly）：scripts/new_tool.ps1 生成
add_subdirectory(45深度学习异常检测)
# 20260930 ZJH 深度学习分割（DlSegment）：scripts/new_tool.ps1 生成
add_subdirectory(46深度学习分割)
# 20260930 ZJH 趋势边缘（TrendEdge）：scripts/new_tool.ps1 生成
add_subdirectory(47趋势边缘)
# 20261102 ZJH 第 3 刀 P3（决定 U2 删 BV）：BV 粗定位（BvRoughLocate，原 48粗定位）插件删除；老方案里的这种节点打开时由
# 01视觉内核/LegacyLocate 换成形状匹配
# 20261021 ZJH 点集拟合（FitPoints）：scripts/new_tool.ps1 生成
add_subdirectory(49点集拟合)
# 20261021 ZJH 数据历史（DataHistory）：scripts/new_tool.ps1 生成
add_subdirectory(50数据历史)
# 20261021 ZJH 颜色识别（ColorRecognize）：scripts/new_tool.ps1 生成
add_subdirectory(51颜色识别)
# 20261109 ZJH 对位 Mark 取数（MarkPick）：位置工位 Mark 工具链的「选数据」节点（设计 docs/superpowers/specs/2026-11-09-quartz-mark-tool-chain-design.md）
add_subdirectory(52Mark取数)

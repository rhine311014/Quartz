# alignlib-02 对位算法库：UVW 平台运动学（vsUVW - 副本.cpp，死文件）

> 分片范围：`vsAlignTool10/vsUVW - 副本.cpp` 全文 1–1040 行（UTF-8 BOM，1040 行全部读完）。
> **该文件没有参与编译**：`vsAlignTool10/vsAlign10.vcxproj:142` 只编 `vsUVW.cpp`，头文件是 `Include/vsUVW.h`（vcxproj:150）。本副本是现行 `vsUVW.cpp` 的**旧版快照**，二者逐行 diff 后只有一处实质代码差异（见 §6），其余差异全是注释：现行 `vsUVW.cpp` 的中文注释已被「UTF-8 当 GBK 再存」弄成乱码，副本的注释反而是干净的，可作为现行文件的注释对照本。
> 下文行号不加前缀时指本副本；现行文件对应函数行号相同（127/366/585/764/829/937），diff 存于 `_tmp/alignlib02_uvw_diff.txt`。

## 覆盖清单

| 类::函数 / 定义 | 起止行 | 一句话作用 |
|---|---|---|
| `#include "stdafx.h"` / `#include "vsUVW.h"` | 3–4 | 引入类声明（CX1X2Y / CXY1Y2 / CX1X2Y1Y2、枚举） |
| 旧注释块（XXY 五步说明） | 8–12 | 早期「先把连接点右旋 90° 再算」思路的步骤说明 |
| （注释掉）`CX1X2Y::ConvertXYDPltfmPosToX1X2YPltfmPos` | 13–56 | 最早版正解：把 X1X2Y 当成右旋 90° 的 XY1Y2 来算，只有固定滑块公式 |
| （注释掉）`CPlatformX1X2YInfo::ConvertXYDPltfmPosToX1X2YPltfmPos` | 58–124 | 第二版正解（按滑块类型分支），已迁到 CX1X2Y，内容与 127–193 同构 |
| `CX1X2Y::ConvertXYDToX1X2Y` | 127–193 | **正解**：XYD（标准方向）→ X1、X2、Y 三轴绝对位置 |
| 注释块（X1X2Y 逆解五步说明） | 196–203 | 逆解步骤说明 |
| （注释掉）`CX1X2Y::ConvertX1X2YPltfmPosToXYDPltfmPos` | 205–255 | 最早版逆解（旋 90° 模型，`sqrt(fabs(delta))`） |
| （注释掉）`CPlatformX1X2YInfo::ConvertX1X2YPltfmPosToXYDPltfmPos` | 258–364 | 第二版逆解；移动滑块退化分支写成 `A/C`（符号错，现行版已改 `-A/C`） |
| `CX1X2Y::ConvertX1X2YToXYD` | 366–472 | **逆解**：X1、X2、Y 三轴 → XYD（标准方向） |
| 注释块（XYY 三步说明） | 475–479 | XY1Y2 逆解说明 |
| （注释掉）`CPlatformXY1Y2Info::ConvertXY1Y2PltfmPosToXYDPltfmPos` | 480–580 | 第二版 XY1Y2 逆解，与 585–685 同构 |
| `CXY1Y2::ConvertXY1Y2ToXYD` | 585–685 | **逆解**：Y1、Y2、X 三轴 → XYD |
| 注释块（XYY 正解说明） | 689–693 | 说明 |
| （注释掉）`CPlatformXY1Y2Info::ConvertXYDPltfmPosToXY1Y2PltfmPos` | 694–758 | 第二版 XY1Y2 正解，与 764–826 同构 |
| `CXY1Y2::ConvertXYDToXY1Y2` | 764–826 | **正解**：XYD → Y1、Y2、X |
| `CX1X2Y1Y2::ConvertX1X2Y1Y2ToXYD` | 829–935 | **逆解**：四轴 → XYD，实际只用 X1、X2、Y1，Y2 被忽略 |
| `CX1X2Y1Y2::ConvertXYDToX1X2Y1Y2` | 937–1040 | **正解**：XYD → X1、X2、Y1、Y2；**Y2 用「镜像」公式**（与现行版不同，且有 bug） |

关联定义（不在本分片，但公式依赖，已核对）：`Include/vsUVW.h:13-17` `UVWAxisDirectType{eUVWAxisDirectNegative=-1, eUVWAxisDirectPositive=1}`；`vsUVW.h:20-24` `UVWSliderType{eUVWFixedSlider=0, eUVWShiftSlider=1}`；`vsUVW.h:27-97/103-168/174-262` 三个类。`CBBInclude/vsUVW.h` 与 `Include/vsUVW.h` 字节相同。

## 工作原理

### 1. 定位：这是什么

UVW（「XXY / XYY」）平台没有独立的 θ 轴，而是用三根（或四根）直线轴通过「滑块 + 转动副」联动台面，同时产生平移和转动。BetterVision 的对位求解永远在**虚拟 XYD 空间**（X、Y 平移 + D 转角）里做，然后在通讯层把 XYD 换算成各物理轴位置再发给 PLC。本文件就是这层换算：

- 正解 `ConvertXYDToXXX`：给定台面位姿 (X0, Y0, D0)，求各物理轴的**绝对**读数。
- 逆解 `ConvertXXXToXYD`：给定各物理轴读数，求台面位姿。

三种构型：

| 类 | 平台枚举（`vsAlignToolDef.h:321-335`） | 轴 | 轴类型 |
|---|---|---|---|
| `CX1X2Y` | `ePlatformX1X2Y = 1` | X1、X2（沿 X）、Y（沿 Y） | 两 X 一 Y |
| `CXY1Y2` | `ePlatformXY1Y2 = 2` | Y1、Y2（沿 Y）、X（沿 X） | 两 Y 一 X |
| `CX1X2Y1Y2` | `ePlatformX1X2Y1Y2 = 14` | X1、X2、Y1、Y2 | 两 X 两 Y（冗余一轴） |

### 2. 坐标与符号约定（必须原样复刻）

1. **外部「标准方向」**（XYD 输入输出、上层对位结果、PLC 收到的偏移）：X 右为正，Y **下**为正，D 顺时针为正，单位度（注释 251「X右Y下顺时针」、300「左手系」）。
2. **算法方向**（函数内部）：右手系，X 右、Y 上、逆时针为正。进入时做
   $x = X_0,\ y = -Y_0,\ \theta = -D_0$（133–136、168–170、771–773、943–946），退出逆解时反做 $X_0 = x,\ Y_0 = -y,\ D_0 = -\theta$（409–411、465–467、629–631、872–874）。
   这正好是一次 Y 镜像 $F=\mathrm{diag}(1,-1)$：$F R(D) F = R(-D)$，所以标准方向下的「位姿 = 旋转 D + 平移 (X0,Y0)」与算法方向下的「旋转 −D + 平移 (X0,−Y0)」是同一个刚体运动。
3. **角度换算常数**：$\theta_{rad} = \theta \cdot \tilde\pi / 180$，逆解 $\theta = \arctan(\cdot)\cdot 180/\tilde\pi$，其中 $\tilde\pi = 3.14159265$（截断值，144、174、406、462 等处）。正逆两侧用同一个常数，所以往返无误差；与 `M_PI` 相差 3.59e-9，相对误差 1.1e-9。
4. **连接点坐标** $P=(p_x,p_y)$（`m_X1Pos`/`m_X2Pos`/`m_YPos`/`m_Y1Pos`/`m_Y2Pos`）**不做 Y 翻转**，直接当算法方向（Y 上）坐标使用，原点即旋转中心。函数内的 `ptOri` 恒为 (0,0)（138–140、377–379、424–425、597–599、775–777、840–842、887–888、948–950），因此 `constUV`/`constW` 恒为 0，是死参数。
5. **轴方向系数** $\sigma\in\{+1,-1\}$（`m_nX1CoordType` 等，`eUVWAxisDirectNegative=-1`）：
   - 正解最后一步：物理轴值 = σ × 算法轴值（158–160、185–187、795–797、821–823、968–970、1014–1016）。
   - 逆解第一步：算法轴值 = σ × 物理轴值（373–375、419–421、593–595、639–641、836–838、882–884）。
   - 物理含义（头文件注释 `vsUVW.h:10-12,87-89`）：σ=+1 时 X 类轴「向右为正」，Y 类轴「向**上**为正」。注意 Y 类轴 σ=+1 时与标准方向 Y（向下为正）**相反**：纯平移 $Y_0=+1$ 时 Y 轴读数为 −1（实测向量见 §7）。
6. 长度单位与轴读数、连接点坐标一致（工程上为 mm），函数本身不关心单位。

### 3. 参数与配置

| 字段（`vsUVW.h`） | 含义 | 缺省 | 持久化键（`VisionASM10/vsBaseVisionAlign.cpp`） |
|---|---|---|---|
| `m_nUVWSliderType` | 滑块结构：0=固定滑块（类型 1，「转动副链接在下面的轴上」），1=移动滑块（类型 2，「转动副链接在上面的平台上」）（`vsUVW.h:20-24`） | 0 | `SliderType`（XY1Y2 节点 2049，X1X2Y 节点 2127，X1X2Y1Y2 节点 2205） |
| X1X2Y：`m_X1Pos,m_X2Pos,m_YPos` | 三个连接点相对旋转中心的坐标 | (67.5,−57)、(67.5,57)、(−57,67.5)（`vsUVW.h:37-39`；`vsAlignToolDef.h` X1X2Y 构造同值） | 节点 `PlatX1X2YInfo`：`X1PosX/X1PosY/X2PosX/X2PosY/YPosX/YPosY`，方向 `X1CType/X2CType/YCType` |
| XY1Y2：`m_Y1Pos,m_Y2Pos,m_XPos` | 同上 | (−78.5,79)、(78.5,79)、(70,−78.5)（`vsUVW.h:113-115`） | 节点 `PlatXY1Y2Info`：`Y1PosX…XPosY`，`XCType/Y1CType/Y2CType` |
| X1X2Y1Y2：`m_X1Pos..m_Y2Pos` | 四个连接点 | (67.5,−57)、(−67.5,57)、(57,67.5)、(−57,−67.5)——**中心对称布置**（`vsUVW.h:185-188`） | 节点 `PlatX1X2Y1Y2Info`：`X1PosX…Y2PosY`、`X1CType…Y2CType`、`RelativeOffset` |
| `m_bRelativeOffset`（仅四轴） | 通讯层用：TRUE 时 Y2 增量走运动学，FALSE 时走镜像公式 | FALSE（`vsUVW.h:192`） | `RelativeOffset` |

缺省几何有两个退化特征，逆解靠它们落入特殊分支：X1X2Y 缺省 $B = p_{1x}-p_{2x} = 0$；XY1Y2 缺省 $C = q_{1y}-q_{2y} = 0$。

### 4. 正解（XYD → 轴）：两种滑块的几何模型

记 $c=\cos\theta,\ s=\sin\theta,\ t=\tan\theta,\ k=\sec\theta-1 = 1/\cos\theta - 1$。

**(a) 移动滑块 eUVWShiftSlider=1**（转动副固定在台面上，轴的滑块带一个横向导轨）：连接点 P 跟着台面做刚体运动 $P' = R(\theta)P + (x,y)$，X 类轴读数 = P 的 X 向位移，Y 类轴读数 = P 的 Y 向位移：

$$u = (c-1)p_x - s\,p_y + x \qquad(\text{X 类轴，153–154、963–964})$$
$$w = s\,p_x + (c-1)p_y + y \qquad(\text{Y 类轴，152、790–791、962})$$

XY1Y2 的 X 轴同用 $u$ 式（789），Y1/Y2 用 $w$ 式（790–791）。

**(b) 固定滑块 eUVWFixedSlider=0（缺省）**（转动副固定在轴的滑座上，台面上开一条沿「台面局部垂直方向」的导槽，滑座在导槽里滑）：
- X 类轴的滑座在 $(p_x+u,\ p_y)$，必须落在过 $P'$、方向为台面局部 Y 轴 $(-s,c)$ 的直线上：$\big((p_x+u)-P'_x\big)c + (p_y-P'_y)s = 0$，解得
$$u = k\,p_x - t\,p_y + t\,y + x \qquad(179–180、814、1008–1009)$$
- Y 类轴的滑座在 $(p_x,\ p_y+w)$，必须落在过 $P'$、方向为台面局部 X 轴 $(c,s)$ 的直线上，解得
$$w = t\,p_x + k\,p_y - t\,x + y \qquad(181、815–816、1010)$$

我推导后与源码逐项一致，且数值往返验证通过（§7）。两种模型在小角度下一阶相同（$k\approx0,\ t\approx s\approx\theta$），差别是固定滑块多了 $t\,y$、$-t\,x$ 的耦合项。

正解流程（以 `CX1X2Y::ConvertXYDToX1X2Y` 为例，127–193）：按 `m_nUVWSliderType` 分支（default 落到固定滑块，164–165）→ 翻转到算法方向 → 套公式 → 乘 σ 输出。正解没有失败路径；$\theta=\pm90°$ 时 $\tan/\sec$ 发散，没有防护。

### 5. 逆解（轴 → XYD）

逆解只用「两根同向轴之差」解角度，再用「一根同向轴 + 一根正交轴」解平移。

#### 5.1 X1X2Y（`ConvertX1X2YToXYD` 366–472）

输入先乘 σ 得 $u_1,u_2,w$。令
$A = u_1-u_2+(p_{1x}-p_{2x}),\ B = p_{1x}-p_{2x},\ C = p_{1y}-p_{2y}$（382–384、428–430）。

**移动滑块**（370–414）：由 $u_1-u_2=(c-1)B - sC$ 得 $A = cB - sC$，平方消 c：
$$(B^2+C^2)s^2 + 2AC\,s + (A^2-B^2) = 0$$
- 若 $|B| > \varepsilon$（`DBL_EPSILON`）：$\delta = A^2C^2-(A^2-B^2)(B^2+C^2)$（389），$\delta<0$ 直接 `return`（390–393）；两根 $s_{1,2} = (-AC \mp \sqrt\delta)/(B^2+C^2)$，取**绝对值小的**（394–396）。
- 否则（B≈0，缺省几何走这里）：$s = -A/C$（400）。
- $c = \cos(\arcsin s)$（402），$x = u_1-(c-1)p_{1x}+s\,p_{1y}$（404），$y = w - s\,p_{Yx} - (c-1)p_{Yy}$（405），$\theta=\arcsin(s)\cdot180/\tilde\pi$（406）。

**固定滑块**（415–469）：由 $u_1-u_2 = kB - tC$ 得 $A = B\sec\theta - tC$，平方：
$$(B^2-C^2)t^2 - 2AC\,t + (B^2-A^2) = 0$$
- 若 $\big||B|-|C|\big| < \varepsilon$（二次项消失）：$t = (B^2-A^2)/(2AC)$（433–436）。
- 否则：仅当 $|B|>\varepsilon$ 才算 $\delta = A^2C^2-(B^2-C^2)(B^2-A^2)$，否则 δ 保持 0（439–443）；$\delta<0$ 则 `return`（444–447）；两根 $t_{1,2}=(AC\mp\sqrt\delta)/(B^2-C^2)$，取绝对值小的（448–450）。B=0 时 δ 的真值本来就是 0，结果 $t=-A/C$，正确。
- $c=\cos(\arctan t),\ k = 1/c-1$（453–454）；
  $C_1 = u_1 - k\,p_{1x} + t\,p_{1y} \ (= x + t y)$（457），$C_2 = w - t\,p_{Yx} - k\,p_{Yy}\ (= -t x + y)$（458）；
  解 2×2 线性方程：$x = (C_1 - tC_2)c^2$（460），$y = C_2 + t x$（461），$\theta = \arctan(t)\cdot180/\tilde\pi$（462）。
- 输出 $X_0=x,\ Y_0=-y,\ D_0=-\theta$。

#### 5.2 XY1Y2（`ConvertXY1Y2ToXYD` 585–685）

输入 $v_1,v_2$（Y1、Y2）、$X$ 乘 σ。令 $A = v_1-v_2+(q_{1y}-q_{2y}),\ B = q_{1x}-q_{2x},\ C = q_{1y}-q_{2y}$（602–604、644–646）。

**移动滑块**：$A = sB + cC$ ⇒ $(B^2+C^2)s^2 - 2AB\,s + (A^2-C^2)=0$。
$|C|>\varepsilon$ 时 $\delta = A^2B^2-(A^2-C^2)(B^2+C^2)$，δ<0 返回，$s_{1,2} = (AB\mp\sqrt\delta)/(B^2+C^2)$ 取小（607–616）；否则 $s = A/B$（620，缺省几何走这里）。
$x = X-(c-1)p_{Xx}+s\,p_{Xy}$（624），$y = v_1 - s\,q_{1x} - (c-1)q_{1y}$（625）。

**固定滑块**：$A = tB + C\sec\theta$ ⇒ $(B^2-C^2)t^2 - 2AB\,t + (A^2-C^2)=0$。
$\big||B|-|C|\big|<\varepsilon$：$t=(A^2-C^2)/(2AB)$（648–651）；否则仅 $|C|>\varepsilon$ 时算 $\delta = A^2B^2-(A^2-C^2)(B^2-C^2)$（655–658），δ<0 返回，$t_{1,2}=(AB\mp\sqrt\delta)/(B^2-C^2)$ 取小（663–665）；C=0 时等价 $t=A/B$。
$C_1 = X - k\,p_{Xx} + t\,p_{Xy}$（670），$C_2 = v_1 - t\,q_{1x} - k\,q_{1y}$（671），$x=(C_1-tC_2)c^2,\ y = C_2+tx$（673–674）。

#### 5.3 X1X2Y1Y2 逆解（829–935）

与 X1X2Y 逆解**逐字同构**，Y1 扮演 Y 的角色（845–847、868、891–893、921）。**dY2 参数完全不用**，其方向 σ 也不乘（836–838 只翻 X1、X2、Y1）。冗余轴既不参与最小二乘，也不做一致性校验。

### 6. X1X2Y1Y2 正解的第四轴：副本与现行版的唯一实质差异

- **副本（死代码，937–1040）**：X1、X2、Y1 照常算，Y2 不用 `m_Y2Pos`，而用「中心对称镜像」假设：
  - σ_Y1 = +1：$Y_2 = -2\,y - Y_1^{out}$（973–976、1018–1021）
  - 否则：$Y_2 = 2\,y - Y_1^{out}$（977–980、1022–1025）
  
  其中 y 是**已经翻成算法方向的** $-Y_0$，$Y_1^{out}$ 是已乘 σ 的 Y1。思路是：Y1、Y2 关于中心对称时 $w_1+w_2 = 2y$（移动滑块严格成立；固定滑块是 $2(y - t x)$，有误差）。但这里把本应用标准方向 $Y_0$ 的地方用了翻转后的 y，**纯平移时 Y2 结果错成 −3 倍**（$Y_0=1$：Y1=−1，Y2=+3；正确应为 −1）；纯转动时恰好正确。且条件判的是 Y1 的方向、完全不看 `m_nY2CoordType`。
- **现行 `vsUVW.cpp`**（diff 第 965–1013 行附近）：改为与 Y1 同式独立计算 $w_2$（移动滑块 $s\,q_{2x}+(c-1)q_{2y}+y$；固定滑块 $t\,q_{2x}+k\,q_{2y}-t\,x+y$），再乘 `m_nY2CoordType`。这是正确版本。
- 通讯层仍保留了镜像思路，但用的是**标准方向**偏移，因而是对的：`CommProtocolXYDFast.cpp:935-944`（`PackReAlignResultInfoFACO`，`m_bRelativeOffset==FALSE` 分支）里 $\Delta Y_2 = -2\,\Delta Y_0^{std} - \Delta Y_1$（σ_Y2=+1）或 $2\Delta Y_0^{std}-\Delta Y_1$；`RelativeOffset==TRUE` 分支（987–1002）则用运动学增量 $Y_2^{end}-Y_2^{start}$。

### 7. 数值验证（python 复算，脚本在 `_tmp/alignlib02_*.py`）

正逆往返在缺省几何、两种滑块、角度到 89° 都还原到 1e-9 以内；也测了 $|B|=|C|$ 的斜置几何（走 `(B²−A²)/(2AC)` 分支）和一般倾斜几何（走二次求根取小根分支），都能还原。

复刻验收用的测试向量（σ 全为 +1，缺省连接点，输入为标准方向 X0, Y0, D0[°]）：

| 构型 | 滑块 | 输入 (X0,Y0,D0) | 输出 |
|---|---|---|---|
| X1X2Y | 固定 | (1.2, −0.7, 0.3) | X1=0.898806, X2=1.495714, Y=1.005663 |
| X1X2Y | 固定 | (0, 0, 1.0) | X1=−0.984657, X2=1.005221, Y=1.005221 |
| X1X2Y | 固定/移动 | (0, 1.0, 0) | X1=0, X2=0, Y=−1.0 |
| X1X2Y | 移动 | (1.2, −0.7, 0.3) | X1=0.900625, X2=1.497525, Y=0.997525 |
| X1X2Y | 移动 | (0, 0, 1.0) | X1=−1.005068, X2=0.984507, Y=0.984507 |
| XY1Y2 | 固定 | (1.2, −0.7, 0.3) | Y1=1.118395, Y2=0.296337, X=0.786266 |
| XY1Y2 | 固定 | (0, 0, 1.0) | Y1=1.382257, Y2=−1.358189, X=−1.359560 |
| XY1Y2 | 移动 | (1.2, −0.7, 0.3) | Y1=1.109940, Y2=0.287894, X=0.788017 |
| XY1Y2 | 移动 | (0, 0, 1.0) | Y1=1.357982, Y2=−1.382046, X=−1.380675 |

### 8. 早期注释版本（13–56、205–255 等）——只记思路

- 第一代（13–56、205–255）：没有滑块类型，把 X1X2Y 看成「XY1Y2 右旋 90°」：连接点先做 $(p_x,p_y)\to(-p_y,p_x)$（25–30、219–224），XYD 也右旋 90°（35–38），套 XY1Y2 固定滑块公式；逆解用 `sqrt(fabs(delta))`（233–234），负判别式也照算不报错；结果再旋回（247–249）。
- 第二代（58–124、258–364、480–580、694–758）：挂在 `CPlatformX1X2YInfo/CPlatformXY1Y2Info` 上，用 `CCoordPos::m_dPosX` 和 `eDirectNegative`，按滑块类型分支，公式与现行一代相同。唯一差别：X1X2Y 移动滑块退化分支是 `sinTheta = A / C`（292），现行版改成了 `-A / C`（400）。按 $A = cB - sC$，B=0 时 $s=-A/C$，**旧版符号是错的**。
- 第三代（现行）：公式下沉到 `vsAlignTool10` 的 `CX1X2Y/CXY1Y2/CX1X2Y1Y2`，`vsAlignToolDef.cpp:24-167` 的 `CPlatform*Info::Convert*PltfmPos*` 只做参数搬运后调用。

## 接口与调用关系

- **本范围调用**：`cos/sin/tan/atan/asin/sqrt/fabs`（CRT）；`sc2Vector::GetX/GetY/SetX/SetY`（`svVector.h`）。不调用其他业务函数，无副作用，无日志、无返回码（全为 `void`）。
- **谁调用（现行版同名函数）**：
  - `vsAlignTool10/vsAlignToolDef.cpp:24-41,49-66,75-93,102-121,127-146,148-167`：`CPlatformX1X2YInfo / CPlatformXY1Y2Info / CPlatformX1X2Y1Y2Info` 的 `Convert…PltfmPosTo…PltfmPos` 包装函数，把 `PlatformAxisDirectType`、`CCoordPos`、`PlatformUVWSliderType` 强转成本文件的类型（枚举数值相同：−1/+1、0/1，`vsAlignToolDef.h:364-372`）后调用。
  - 包装函数的调用方：`VisionASM10/CommProtocolXYDFast.cpp`（358 处，例 `PackReAlignResultInfoFACO` 729 起，834–838、878–881、931–933）、`CommProtocolXYDFast_LianDe.cpp`（78 处）、`DlgCalibCheckByFixedTargetAligner.cpp:872,895,956,979,1375,1405`、`DlgCalibCheckBySize.cpp:1126,1149`；`vsBaseVisionAlign.cpp:52250-52376` 的调用已全部注释。
- **通讯层用法（复刻协议必须知道）**：通讯层不发绝对轴位，而是发**轴增量**：给定当前 XYD 位姿 $P_{cur}$（`pPlatformXYDAixisPos`）和对位偏移 `platOffset`（标准方向 XYD），起点 = $P_{cur} - \text{offset}$，终点 = $P_{cur}$，各自做一次正解，增量 = 终点轴值 − 起点轴值（`CommProtocolXYDFast.cpp:824-847`）。字段顺序：XY1Y2 为 [1]=X、[2]=Y1、[3]=Y2；X1X2Y 为 [1]=X1、[2]=X2、[3]=Y；X1X2Y1Y2 为 [1]=X1、[2]=X2、[3]=Y1、[4]=Y2。X 类轴用 `m_nCommXUnitExp` 打包，Y 类轴用 `m_nCommYUnitExp`（843–847、888–893）。（`PackParam` 的整数化细节属通讯分片。）

## 复刻要点

1. **方向翻转顺序**：正解 = 标准 → 算法（y、θ 取反）→ 公式 → 乘 σ；逆解 = 乘 σ → 公式 → 算法 → 标准。连接点坐标**不翻**，按算法方向（Y 上）解释；配置界面录入的 `X1PosX…` 必须按 Y 向上理解，否则转角方向会反。
2. **π 用 3.14159265**，正逆一致；要和 BetterVision 位级一致就别换成 `M_PI`（差异 1e-9 量级，现场看不出，但做回归比对会冒尾数）。
3. **两种滑块公式都要实现**，缺省（以及 `default:` 分支）是固定滑块；未知枚举值落到固定滑块（164–165、415–416、635–636、800–801、878–879、993–994）。
4. **逆解分支条件逐字照搬**：`fabs(fabs(B)-fabs(C)) < DBL_EPSILON` 的线性分支、`fabs(B) > DBL_EPSILON`（XY1Y2 是 `fabs(C)`）才算 δ、取**绝对值较小的根**、移动滑块退化分支 X1X2Y 用 `-A/C`、XY1Y2 用 `A/B`。
5. **δ<0 时什么都不写就返回**：输出变量保持调用方原值（调用方一般初始化为 0.0），不报错。要兼容就得保留「静默返回」，但 Quartz 应另加错误返回并记日志（见缺陷）。
6. 四轴平台的逆解只看 X1、X2、Y1；正解的 Y2 以现行版（独立运动学 + `m_nY2CoordType`）为准，**不要照抄副本的镜像公式**；通讯层 `RelativeOffset=FALSE` 时的镜像增量公式在通讯分片复刻。
7. 通讯层发的是「同一当前位姿下两次正解之差」，而不是对偏移量直接正解；UVW 是非线性的，二者在有转角时不等。

## 疑点与缺陷

1. **副本 Y2 镜像公式符号错误**（973–980、1018–1025）：用了翻转后的 y，纯平移时 Y2 = −3×正确值；还不看 `m_nY2CoordType`、不用 `m_Y2Pos`。现行版已修，这正是副本被弃用的原因。
2. **静默失败**：所有逆解 δ<0 直接 `return`（390–393、444–447、610–613、659–662、853–856、907–910），函数是 `void`，调用方无从得知；输出保持旧值，可能被当成「零位姿」继续发给 PLC。
3. **除零未防护**：固定滑块线性分支 $t=(B^2-A^2)/(2AC)$ 在 A=0 或 C=0 时除零（435、650、898）；移动滑块退化分支 $-A/C$、$A/B$ 在两个连接点重合时除零（400、620、863）；正解在 θ=±90° 时 tan/sec 发散。
4. **asin 越界未防护**：移动滑块若轴读数不自洽导致 $|s|>1$，`asin` 返回 NaN（402、406、622、626、865、869）。
5. **取小根的假设**：「绝对值小的根」默认转角在主值附近；验证到 89° 对缺省几何仍正确，但没有理论保证（另一根对应几何上的伪解）。
6. **冗余轴浪费**：四轴逆解丢弃 Y2，既不平均也不校验装配一致性。
7. **`ptOri` 死参数**：旋转中心恒为 (0,0)，`constUV/constW` 恒 0；注释掉的设计曾想支持偏心旋转中心。
8. **自赋值** `dX0 = dX0;`（134、168、771、804、944、997）无作用；局部变量用 `m_` 前缀（`m_dXmov` 等，404–406）易误读为成员。
9. **注释矛盾**：`vsUVW.h:161` `CXY1Y2::m_nXCoordType` 注释写「向左为正」，构造函数 111 行写「向右为正」；代码实际按 σ=+1 不翻转，即与算法 X（向右）同向。四轴构造注释 `vsUVW.h:183` 把 Y2 写成「Y1轴方向」。
10. **旧版 `A/C` 符号错误**（注释代码 292）：现行版已改 `-A/C`，复刻时以现行为准。
11. **现行 `vsUVW.cpp` 注释全部乱码**（UTF-8 被当 GBK 读后再存），阅读现行文件时应以本副本的注释为准。

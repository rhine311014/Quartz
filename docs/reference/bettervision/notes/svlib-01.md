# svlib-01 底层算法库 sv* 头文件（API 与数据结构，第 1 批）

> 范围：`Include/` 下 89 个头文件（sv1Xform.h … svGuiCaliper.h，按字母序第一批），共约 12 700 行，全部逐行读完。
> 行号一律为**原始文件**行号（`cat -n` 口径）。库本身闭源（只有头文件 + DLL），下文凡标"推断"的都是由命名/注释/调用方数据推出，复刻前需用实机数据核对。
> 总体判断：sv* 是 Cognex CVL 的国产仿制（类名 sc* ↔ cc*，`m_hPatMaxPattern`、`ccContourTree` 注释残留、`scBlobSceneDescription`、`scAffineRect` 单位正方形模型都与 CVL 一一对应）。BetterVision 实际只用了其中一小部分（见"接口与调用关系"统计）。

## 覆盖清单

说明："类::{…}"一行列出该类在头文件中**仅声明、实现在 DLL** 的全部成员；有内联函数体的逐个单列。

### 变换与基础类型

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| sv1Xform.h `sc1Xform` 类 | 15-60 | 一维线性变换 y = s·x + o，成员 m_dScale、m_dOffset |
| sc1Xform::sc1Xform() / sc1Xform(scale,offset) | 18 / 20 | 默认 s=1,o=0；指定 s,o |
| sc1Xform::GetScale/GetOffset/SetScale/SetOffset | 23-26 | 存取 |
| sc1Xform::Inverse | 30 声明, 62-73 | s==0 返回 HSingular；否则 s'=1/s, o'=-o/s |
| sc1Xform::operator*(sc1Xform) / Compose | 33,75-78 / 34 | 左乘组合：(s1·s2, s1·o2+o1) |
| sc1Xform::operator*(double) / MapPoint | 37 / 38 | s·x+o |
| sc1Xform::InvMapPoint | 39, 80-88 | 先求逆（assert 成功）再映射 |
| sc1Xform::MapVector / InvMapVector | 42 / 43, 90-95 | 只乘/除 s，不加偏移 |
| sc1Xform::operator== / operator!= | 45-46, 97-105 | 精确比较 |
| sc1Xform::I / IsIdentity / IsSingular | 49 / 52 / 55 | 单位元；s==1&&o==0；s==0 |
| sfRealEqual(sc1Xform,sc1Xform,eps=1e-15) | 107-110 | 分量容差比较 |
| sv2Point.h `smDerivedShapePtrhDecl(sc2Point)` | 15 | 图形句柄宏 |
| sc2Point::{sc2Point() 22, ~sc2Point 25, sc2Point(v) 28, sc2Point(x,y) 31, SetX 34, SetY 37, GetX 40, GetY 43, SetVect 46, GetVect 49, Map 52, operator!= 55-56, GetType 58} | 17-83 | 内联：二维点（派生 scShape），Map 用 sc2XformLinear 映射 |
| sc2Point::{operator==, Clone, IsOpenContour, IsRegion, IsFinite, IsEmpty, BoundingBox, NearestPoint, Perimeter, IsEqual} | 54-78 | 声明：开轮廓、非区域、外接矩形 0×0、最近点=自身、周长 0 |
| sv2XformBase.h typedef sc2XformBasePtrh / _const | 16-17 | 引用计数句柄 |
| sc2XformBase::{IsLinear, LinearXform, MapPoint, ComposeBase, InverseBase, Clone} | 29-46 | 纯虚接口 |
| sc2XformBase::operator*(sc2Vector) | 36, 53-56 | 转发 MapPoint |
| sc2XformBase::operator*(sc2XformBase) | 40, 58-61 | 转发 ComposeBase |
| sc2XformBase::operator= | 50, 63-71 | protected 空实现（禁止异类赋值） |
| sv2XformCalib2.h / sv2XformPerspective.h | 1-10 / 1-10 | 空壳（只有 include 与 pack），无任何声明 |
| sv2XformComposed.h sc2XformComposed::{sc2XformComposed() 23, (xfm,copy) 28, (x1,x2,c1,c2) 32, PreCompose 36, PostCompose 40, Invert 43, IsLinear 48, LinearXform 51, MapPoint 54, ComposeBase 57, InverseBase 60, Clone 63}; m_xformVector 66 | 19-67 | 组合变换链：this = x1·x2；Pre: other·this；Post: this·other；Invert 颠倒顺序 |
| sv2XformLinear.h sc2XformLinear 构造 ×5 | 22, 24, 26, 28-29, 31-32 | 默认 / (C,t) / 拷贝 / (t,xRot,yRot,xScale,yScale) / (t,scale,aspect,shear,rotation) |
| sc2XformLinear::GetMatrix/GetTrans/SetMatrix/SetTrans | 35-38 | 存取 C、t |
| sc2XformLinear::Inverse | 42, 121-135 | C⁻¹，t' = −C⁻¹t；奇异时 assert 并返回状态 |
| sc2XformLinear::operator*(Linear)/Compose/operator*(Base)/operator*(vec) | 45/46/49/52 | 组合 (C1C2, C1t2+t1)；映射点 |
| sc2XformLinear::GetXRot/GetYRot/GetXScale/GetYScale/GetScale/GetAspect/GetShear/GetRotation | 56-66 | 委托 sc2Matrix 分解 |
| sc2XformLinear::InvMapPoint / MapVector / InvMapVector | 137-145 / 147-150 / 152-160 | 逆映射点；C·v；C⁻¹·v |
| sc2XformLinear::MapAngle / InvMapAngle | 162-166 / 168-176 | 把单位向量 (1,∠ang) 映射后取 atan2 |
| sc2XformLinear::MapArea / InvMapArea | 178-181 / 183-188 | area·|det C|；area/|det C| |
| sc2XformLinear::operator==/!=/I/IsIdentity/IsSingular | 84/85/88/91/94 | 精确比较、单位元、奇异判定 |
| sc2XformLinear::IsLinear/LinearXform/MapPoint/ComposeBase/InverseBase/Clone | 192-242 | 虚函数实现：Cp+t；右侧为线性则直接相乘，否则包成 sc2XformComposed |
| sfRealEqual(sc2XformLinear…) | 244-247 | 容差比较 |
| sv2XformRigid.h sc2XformRigid 构造 ×2 | 22 / 24 | 默认（角 0）/（角 a、平移 t，缓存 sin/cos） |
| sc2XformRigid::GetAngle/GetTrans/SetAngle/SetTrans/GetCosAngle/GetSinAngle | 27-34 | 存取（SetAngle 同步重算 sin/cos） |
| sc2XformRigid::Linear | 37 | 转成 [c −s; s c] + t |
| sc2XformRigid::Inverse | 40, 107-111 | (−a, −Rᵀt) |
| sc2XformRigid::operator*(Rigid)/Compose | 43,113-117 / 44 | (a1+a2, R1t2+t1) |
| sc2XformRigid::operator*(Linear)/Compose | 47,119-122 / 48 | Linear()·x |
| sc2XformRigid::operator*(Base)/operator*(vec) | 51 / 54 | 转发基类 |
| sc2XformRigid::InvMapPoint/MapVector/InvMapVector/MapAngle/InvMapAngle | 124-147 | R v、Rᵀv、角 ±a |
| sc2XformRigid::operator==/!=/I/IsIdentity | 68/69/72/75 | 比较 t、sin、cos |
| operator*(sc2XformLinear, sc2XformRigid) | 78, 149-152 | x·r.Linear() |
| sc2XformRigid::IsLinear/LinearXform/MapPoint/ComposeBase/InverseBase/Clone | 156-201 | 虚函数实现 |
| sfRealEqual(sc2XformRigid…) | 203-208 | 比较 t、cos、sin |
| sv3Xform.h sc3Xform 构造 ×2；GetMatrix/GetTrans/SetMatrix/SetTrans | 20,22; 25-28 | 三维 C(3×3)+t |
| sc3Xform::Inverse / operator* / compose | 78-92 / 94-97 / 36 | 同二维 |
| sc3Xform::GetXScale/GetYScale/GetZScale | 40-42 | 委托 sc3Matrix |
| sc3Xform::operator*(vec)/mapPoint/invMapPoint/mapVector/invMapVector | 99-132 | 见缺陷：invMapVector 实为逆映射点 |
| sc3Xform::operator==/!=/I/IsIdentity/IsSingular | 134-142/65/68/71 | |
| sfRealEqual(sc3Xform…) | 144-147 | |
| svAngle.h `smMakeUnit(T,U)` 宏 | 21-60 | 强类型单位：± 、×÷标量、比较、ToDouble、Plain、复合赋值 |
| scRadian::{Norm, SignedNorm, SignedNorm(ref), NormMod180, SignedNormMod180, SignedNormMod180(ref)} | 63-78 | [0,2π)、[−π,π)、[ref−π,ref+π)、[0,π)、[−π/2,π/2)、[ref−π/2,ref+π/2) |
| scDegree::{同上 6 个} | 83-98 | 角度版 [0,360) 等 |
| scAngle8 / scAngle16 | 103-111 / 114-122 | 8 位（256/圈）、16 位（65536/圈）角 |
| scRadian(scDegree/scAngle8/scAngle16) | 125-138 | ×2π/360、/256、/65536 |
| scDegree(scRadian/scAngle8/scAngle16) | 140-153 | |
| scAngle8(scRadian/scDegree/scAngle16) | 155-168 | floor(x·256/2π+0.5)；16→8 用 (x+127)>>8 |
| scAngle16(scRadian/scDegree/scAngle8) | 170-183 | 见缺陷：被截成 unsigned char |
| arccos/arcsin/arctan/arctan(y,x)/sin/cos/tan/abs×2 | 186-196 | 强类型三角函数 |
| sfRealEqual(scRadian…)/(scDegree…) | 80 / 100 | eps 1e-15 |
| sfRadianAverage ×4 / sfRadianAverageMod180 ×4 / sfDegreeAverage ×4 / sfDegreeAverageMod180 ×4 | 200-221 | 角度平均，结果落在 [x1−π,x1+π)（Mod180 版 [x1−π/2,x1+π/2)）；2 参 inline 版只有声明无函数体 |
| svError.h `HStatus` / `IsSuccess` / 错误码宏 | 5-36 | 见"错误码"小节（八进制陷阱） |
| svDef.h 导出宏 ×9、`svStd`、枚举 Segmentation/MorphOp/Measure/SortOrder/CoordSortMethod/MultiFitSortMethod/EdgePolarity/FitMethod/OutLineMethod/NormalizationMode/ShapeType/CaliperSearchDirection/MorphStructType/MirrorType/RotateType/Accuracy/CoarseScale/InterpolationType/TransDirection；MAX3E…MIN5E；warning disable；JPEG_PRO | 1-335 | 公共枚举与宏（值见"公共枚举"小节） |

### 图形（scShape 派生）

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| svAffineRect.h scAffineRect::{scAffineRect()×6 构造 22-39, SetAffineRectFromUnitSq 41, SetCornersPoPxPy×2 43-49, SetCenterLengthsRotAndSkew×2 50-57, SetCornerPoLengthsRotAndSkew×2 59-66, SetCenter×2 68-69, SetCornerPo×2 70-71, SetXLength 73, SetYLength 74, SetXRotation 76, SetSkew 78, GetAffineRectFromUnitSq 81, GetCornerPo/Px/Py/Popp 83-86, GetCenter 88, GetXLength 90, GetYLength 91, GetXRotation 93, GetYRotation 94, GetSkew 95, Map 97, Degenerate 99, IsBadSkew(static) 101, operator== 103, Clone 108, IsOpenContour 109, IsRegion 110, IsFinite 111, IsEmpty 112, BoundingBox 114, NearestPoint 116, Within 118, Perimeter 120, GetImageMask 122, IsEqual 125, SetUnitSq 129} | 19-137 | 仿射矩形（单位正方形映射模型），见原理 §2 |
| scAffineRect::operator!= / GetType | 104-105 / 107 | 内联 |
| svAnnulus.h scAnnulus::{scAnnulus()×4 24-33, SetCenterRadiusRadialScale×2 36-39, Map 78, operator== 86, Clone 100, IsOpenContour 103, IsRegion 106, IsFinite 109, IsEmpty 112, BoundingBox 115, NearestPoint 118, Within 121, IsMultipleContours 123, GetImageMask 125, IsEqual 128} | 19-135 | 圆环（声明部分） |
| scAnnulus::SetCenter×2/SetRadius/SetRadialScale/GetRadius/GetRadialScale/GetCenter/GetInnerRadius/GetOuterRadius/GetInnerCircle/GetOuterCircle/Degenerate/operator!=/GetType | 42-97 | 内联：内外半径按 rs 是否 >1 选取；Degenerate: rs==1 或 r≤0 或 rs≤0 |
| svAnnulusSection.h scAnnulusSection::{构造×3 24-33, SetCenterRadiusStartPhiSpanPhiRadialScale 64, Map 95, GetCornerPo/Px/Py/Popp 100-103, Clone 116, IsOpenContour…IsEmpty 119-128, BoundingBox 131, NearestPoint 135, Within 138, GetImageMask 140, IsEqual 143} | 20-149 | 圆环段（声明） |
| scAnnulusSection::GetAnnulus…GetIsCentrifugal/Set*/GetInnerCircle/GetOuterCircle/Degenerate/GetType | 36-113 | 内联；SetStartPhi 规范到 [−π,π) |
| scAnnulusSection::operator== / operator!= | 153-158 / 161-164 | 内联 |
| svCircle.h scCircle::{构造×2 23-25, SetCenterRadius×2 27-28, SetCenter×2 30-31, SetRadius 32, Set3Points 37, Map 43, Intersect(line) 53, operator== 60, Clone 65, IsOpenContour…IsEmpty 66-69, BoundingBox 71, NearestPoint 72, Perimeter 73, Within 75, GetImageMask 77, IsEqual 80} | 20-86 | 圆 |
| scCircle::GetCenter/GetRadius/GetPoint/Degenerate/operator!=/GetType | 34/35/40-41/47/61-62/64 | 内联：GetPoint = c + r(cosφ, sinφ) |
| svCircularArc.h scCircularArc::{构造×4 27-39, Set3Points 49, Map 89, IsInSpan 101, Clone 110, IsOpenContour…IsEmpty 113-122, BoundingBox 125, NearestPoint 128, Perimeter 131, GetImageMask 133, IsEqual 136} | 22-141 | 圆弧（声明） |
| scCircularArc::SetCircle/SetStartPhi/SetSpanPhi/GetCircle/GetCircleCenter/GetCircleRadius/GetStartPhi/GetSpanPhi/GetEndPhi/GetStartPoint/GetMidPoint/GetEndPoint/GetType | 52-107 | 内联 |
| scCircularArc::SetCenterRadiusStartPhiSpanPhi ×2 | 143-149 / 151-155 | 起始角规范化，张角原样 |
| scCircularArc::operator== / operator!= | 158-163 / 168-171 | 内联 |
| svCircleArcArrayCircleRoi.h scCircleArcArrayCircleRoi::{构造×2 20-24, SetArrayCircleArc 26, GetArrayCircleArc 27, SetArrayCircleArcParam×2 30-33, SetArrayCircle 35, GetArrayCircle 36, SetArrayCircleArcCenter×2 38-39, GetArrayCircleArcCenter 40, SetArrayCircleArcRadius 42, GetArrayCircleArcRadius 43, SetArrayCircleArcStartPhi 45, Get… 46, SetArrayCircleArcSpanPhi 48, Get… 49, GetArrayCircleArcEndPhi 51, SetCircleRoiParam 55, GetCircleRoiParam 56, SetCircleRoiNum 58, GetCircleRoiNum 59, SetCircleRoiRadius 61, GetCircleRoiRadius 62, GetCircleRoi 64, Map 67, operator== 70, Clone 78, IsOpenContour…IsEmpty 80-83, BoundingBox 85, Within 87, NearestPoint 88, IsEqual 90, IsMultipleContours 91, GetImageMask 92}；operator!= 73-74；GetType 77 | 17-98 | 圆弧上等分 N 个圆形 ROI |
| svCircleArcArrayRectRoi.h scCircleArcArrayRectRoi::{同上 + SetRectRoiParam 55, GetRectRoiParam 56, SetRectRoiNum 58, GetRectRoiNum 59, SetRectRoiSize×2 61-62, GetRectRoiSize 64, GetRectRoiWidth 65, GetRectRoiHeight 66, SetRectRoiAngleChange 68, GetRectRoiAngleChange 69, GetRectRoi 71}；operator!= 80-81；GetType 84 | 17-107 | 圆弧上等分 N 个矩形 ROI（bChange=true 随径向转） |
| svCircleArrayCircleRoi.h scCircleArrayCircleRoi::{构造×2 19-23, SetArrayCircle 26, GetArrayCircle 27, SetArrayCircleCenterRadius×2 29-30, SetArrayCircleCenter×2 32-33, SetArrayCircleRadius 34, GetArrayCircleCenter 36, GetArrayCircleRadius 37, SetArrayCircleStartPhi 39, GetArrayCircleStartPhi 40, SetCircleRoiParam…GetCircleRoi 43-52, Map 55, operator== 58, 虚函数 78-92}；operator!= 61-62；GetType 65 | 16-87 | 整圆上等分 N 个圆形 ROI |
| svCircleArrayRectRoi.h scCircleArrayRectRoi::{同上 + 矩形 ROI 参数 43-59}；operator!= 68-69；GetType 72 | 17-96 | 整圆上等分 N 个矩形 ROI |
| svContourTree.h scContourTree::{scContourTree(bClosed) 33, IsClosed() 44, IsClosed(b) 47, operator== 49, InsertChild×2 61/68, InsertChildren 76, AddChild×2 83/89, AddChildren 95, ReplaceChild×2 102/109, ReplaceChildren 116, Clone 127, IsOpenContour 130, IsRegion 134, IsFinite 137, NearestPoint 140, IsEqual 145}；operator!= 50-51；GetType 124 | 27-151 | 由开轮廓首尾相接组成的轮廓树（Within 被注释） |
| svCrossPoint.h scCrossPoint::{构造×3 22-31, ~ 25, operator== 78, Clone 83, IsOpenContour…IsEmpty 84-87, BoundingBox 90, NearestPoint 93, Perimeter 96, IsEqual 102} | 17-108 | 十字标记点（声明） |
| scCrossPoint::SetCenterX/Y, GetCenterX/Y, SetLengthX/Y, GetLengthX/Y, SetRotation, GetRotation, SetCenter, GetCenter, SetLength, GetLength, Map, operator!=, GetType | 34-82 | 内联；Map 只映射中心 |
| svDiagonalShape.h scDiagonalArc::{构造/析构 13-14, SetDiagonalArc×2 17-18, SetFirstArc 21, SetCenter 23, SetRadius 24, SetFirstStartPhi 25, SetSpanPhi 26, GetCenter 28, GetRadius 29, GetFirstStartPhi 30, GetSecondStartPhi 31, GetSpanPhi 32, GetFirstArc 34, GetSecondArc 35} | 10-43 | 一对关于圆心对称（相差 π）的同张角圆弧 |
| scDiagonalAnnulusSection::{构造/析构 50-51, SetDiagonalAnnulusSection×2 54-55, SetFirstAnnulusSection 58, SetCenter 60, SetRadius 61, SetFirstStartPhi 62, SetSpanPhi 63, SetRadialScale 64, GetCenter 66, GetRadius 67, GetFirstStartPhi 68, GetSecondStartPhi 69, GetSpanPhi 70, GetRadialScale 71, GetFirstAnnulusSection 73, GetSecondAnnulusSection 74} | 47-83 | 对角圆环段对 |
| svEllipse.h scEllipse::{构造×4 23-35, SetCenterRadiiRotation×2 39-40, SetRadii×2 45-46, SetCenter×2 49-50, SetRotation 53, GetEllFromUnitCirc 57, SetEllFromUnitCirc 58, Map 61, Translate 63, Rotate 65, Scale 67, GetPoint 70, GetTangent 72, GetPhi 74, Degenerate 76, operator== 78, Clone 85, IsOpenContour…IsEmpty 86-89, BoundingBox 91, NearestPoint 92, Within 93, GetImageMask 97, IsEqual 100}；GetRadii 47；GetCenter 51；GetRotation 54；operator!= 80-81；GetType 84 | 19-109 | 椭圆（单位圆仿射模型） |
| svEllipseAnnulus.h scEllipseAnnulus::{构造×4 26-35, SetCenterRadiiAngleRotationRadialScale×2 38-41, SetEllipseRadialScale 44, SetEllipse 47, SetCenter×2 50-51, SetRadii×2 54-55, SetRotation 58, SetRadialScale 61, Map 97, Clone 117, 虚函数 120-142, IsEqual 145}；GetCenter/GetRadii/GetRotation/GetRadialScale/GetInnerRadii/GetOuterRadii/GetEllipse/GetInnerEllipse/GetOuterEllipse/Degenerate/operator!=/GetType 65-114；operator== 154-158 | 21-158 | 椭圆环 |
| svEllipseAnnulusSection.h scEllipseAnnulusSection::{构造×3 26-34, SetCenterRaddiiRotationStartPhiSpanPhiRadialScale 39, SetEllipseAnnulusRadialScale 44, GetCornerPo/Px/Py/Popp 108-111, Clone 120, 虚函数 121-126, IsEqual 132, NormalizePhi2 134}；内联 Set*/Get* 48-106、GetType 119；operator== 145-150；operator!= 153-156 | 22-156 | 椭圆环段（NearestPoint/Within 被注释） |
| svEllipseArc.h scEllipseArc::{构造×2 25-29, Translate 69, Rotate 72, Scale 76, IsInSpan 90, Clone 100, 虚函数 103-115, IsEqual 124}；内联 GetEllipse…GetRotation 33-62、GetType 97；operator== 135-140；operator!= 145-148 | 20-130 | 椭圆弧（Map/NearestPoint/Perimeter 被注释） |
| svGenRect.h scGenRect::{构造×4 26-34, SetCenterLengthsRotationRound×2 36-41, GetCenterLengthsRotationRound 43, SetCornerPoLengthsRotationRound×2 46-51, GetCornerPoLengthsRotationRound 53, SetAffineRect 56, GetAffineRect 57, SetCenter×2 59-60, SetCornerPo×2 61-62, SetXLength 64, SetYLength 65, SetRotation 67, SetRound 69, GetCircularArcPo/Px/Py/Popp 71-74, GetLineSegOY/YOPP/OPPX/XO 75-78, GetCornerPo/Px/Py/Popp 80-83, GetCenter 85, GetXLength 87, GetYLength 88, GetRotation 90, GetRound 92, Degenerate 94, operator== 96, Clone 101, IsOpenContour…IsEmpty 102-105, BoundingBox 107, NearestPoint 109, Within 111, Perimeter 113, GetImageMask 115, IsEqual 118, SetUnitSq 122}；operator!= 97-98；GetType 100 | 23-131 | 圆角矩形（4 边 + 4 角弧，无切变） |
| svGenShapeTree.h scGenShapeTree::{scGenShapeTree 26, Clone 43, IsOpenContour 47, IsRegion 51, IsFinite 55, NearestPoint 58, IsEqual 60, IsMultipleContours 62}；GetType 40；Connect 被注释 34 | 21-63 | 无限制的一般图形树（浅拷贝共享子图形） |
| svEntitiesData.h `eEntitiesAll`、enum EntitiesType、CEntitiesBase/Arc/Circle/Ellipse/EllipseArc/Line/Point/Contour/Ray/Xline/Insert/LWPolyline/Polyline/Spline/3DFace/Vertex/MText/Text（各自构造 + GetEntitiesType） | 8-310 | DXF 图元数据结构 |
| CreateEntities / DeleteEntities / CloneEntities / CreateAndCloneEntities | 312-315 | 图元工厂（无导出宏） |

### 测量 / 定位 / 检测工具

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| svAffsampl.h scAffineSamplingParams::{构造×3 16-20, operator= 22, SetxNumSamples 28, SetyNumSamples 30, WillClip 32, SetClipValue 34, GetClipValue 35, SetInterpolationType 37, GetInterpolationType 38}；GetAffineRectangle 24；SetAffineRectangle 25；GetxNumSamples 27；GetyNumSamples 29 | 13-47 | 仿射矩形重采样参数 |
| sfAffineSampling ×4 | svAffsampl.h 49-53 | 把仿射矩形区域采样成 x×y 的正交图（可输出权重/是否越界） |
| sfProjectImage ×2 | svAffProj.h 13-15 | 仿射区域投影到 32 位图（卡尺投影用） |
| sfRotateShift ×2 / sfRotateShift2 ×2 / sfRotateShiftScale2 ×2 / sfRotate ×4 / sfMirror ×2 / sfRotateMirror ×4 / sfRotateMirror3D | svAfftrans.h 19-63 | 绕点旋转+平移(+缩放)、任意角旋转（自动扩图）、90° 倍数旋转、镜像 |
| scBlobTool::{scBlobTool/~ 15-16, SetSegmentationNone 19, SetSegmentationMap 20, SetSegmentationHardThresh 21, SetSegmentationSoftThresh 22, SetSegmentationThreshImage×2 23-24, Mask×2 27-28, SetMaskOffset 29, ClearMask 30, Morph 33, ConnectivityType 36, ConnectivityCleanup 37, ConnectivityMinPels 38, EnableComputeInertia 41, EnableComputeContour 42, EnableClientTransform 45, Execute×3 48-50, GetBSD 53} | svBlob.h 12-57 | 连通域分析工具 |
| scBlob::{scBlob/~ 21-22, operator=(scBlob*) 24, isFiltered 25, GetBlobFeaturelet 78, GetAngleBoundRect 79, GetEncloseCircle 80, GetBlobMaskImage×2 83-84, GetBlobGrayImage×2 85-86, AddChild 97, addEncloseObject 107, deleteEncloseObject 108, reflashEnclose 109, GetMaxEnclose 110} + 公开字段 27-77 | svBlobSceneDescription.h 18-111 | 单个 blob 结果（树结构 + 特征） |
| scBlobSceneDescription::{构造/析构 116-117, firstTop 143, lastTop 145, getBlob 147, numBlobs 149, allBlobs 151, allBlobsContour 153, filter 155, clearFilters 157, sort 159, clearSort 161, GetRoiSegmentImage×2 164-165, GetFullSegmentImage×2 166-167, connectComponentsWholeImageGreyScale 170, connectComponentsGreyScale 172, connectComponentsLabelled 174, enableClientTransform 220, cleanupNone 222, cleanupPrune 223, cleanupFill_GreyScale 224, cleanupFill_Label 225, createFillStack 227, fillBlob 228}；enum Analysis 121-126、ConnectCleanup 128-133；内联 connectivityKind 135、scaleVal 137、cleanupKind 139、minPels 141、isDegenerate 214、enableComputeInertia 216、enableComputeContour 218 | 113-229 | blob 场景（过滤、排序、分割图） |
| scCalibrateResult::{构造 22, ~ 23, 拷贝 25, operator= 26, GetCalibrateMode 28, GetNonlinearProjectResult 30, GetLinearProjectResult 31, GetEasyDistortionResult 32, SetNonlinearProjectResult 34, SetLinearProjectResult 35, SetEasyDistortionResult 36, GetCoefficientXX/XY/XC/YX/YY/YC/DX/DY/K 38-46, GetTranslationX/Y 47-48, GetScalingX/Y 49-50, GetSkew 51, GetRotate 52, SetRMS 54, GetRMS 55}；enum CalibrateMode 14-19 | svCalibrate.h 11-61 | 畸变/投影标定结果 |
| scFiducialCoord（字段）/ enum TargetMode / scFiducialParam（构造 86-98） | 63-114 | 基准标记点与标定靶参数 |
| sfCalibtare ×5（117, 120, 134, 138, 161）/ sfCalibtareQuad ×4（122,123,141,143）/ sfCalibtareDotTarget ×4（125,126,146,148）/ sfCalibtareGridLine ×8（128-132, 151-159）/ sfFindChessboardCorners ×2（163,167）/ sfFindChessboardCornersQuad ×3（170-175）/ sfFindDotTargetCenters ×2（177-180）/ sfFindGridLineCorners ×4（182-190）/ sfFindCornerSubPixel ×2（192-193）/ sfCalculateRadio 195 / sfGetFiducialMark 198 / sfFindCornerFiducialMark 201 / sfInverseProject 204 | 117-204 | 棋盘格/点阵/网格线靶标的角点提取与二维非线性标定 |
| scCaliperOneEdge::{构造/析构 15-16, EnableSortByScore 18, EnableSortReverse 19, EnablePeakDetect 20, EnableJudgeGrayLightSide 21, EnableJudgeGrayDarkSide 22, EnableJudgeGrayForward 23, EnableJudgeGrayBackward 24, Set/GetEdgePolarity 28-29, Set/GetContrastThreshold 32-33, Set/GetFilterHalfSize 36-37, SetSampleAffineRect×2 40-41, GetSampleAffineRect 42, Set/GetMaxResultNum 45-46, Enable/Set/Is/GetFunctionContrast 49-52, …CenterDistance 55-58, …CenterOffset 61-64, …Polarity 67-70, …LightPolarity 73-76, …DarkPolarity 79-82, Execute×2 85-86, GetResultNum 89, GetCaliperResult 92, ClearResult 100}；内联 GetProjectLength/GetProjectValues/GetFilterValues 95-97 | svCaliper.h 12-110 | 单边缘卡尺 |
| scCaliperTwoEdge::{构造/析构 115-116, EnableJudgeGrayInward 120, SetEdgePolarity 123, GetEdge1Polarity 124, GetEdge2Polarity 125, Set/GetEdgePairWidth 128-129, Contrast/FilterHalfSize/SampleAffineRect/MaxResultNum 132-146, 评分函数 Contrast 149-152, CenterDistance 155-158, CenterOffset 161-164, CenterDistanceNorm 167-170, CenterOffsetNorm 173-176, WidthNorm 179-182, WidthDiffNorm 185-190, WidthDiffNormAbs 193-196, Straddle 199-200, AverageGray 203-206, Execute×2 209-210, GetResultNum 213, GetCaliperResult 216, ClearResult 224}；内联投影 getter 219-221 | 112-234 | 双边缘（边缘对）卡尺 |
| scCaliperOneEdgeResult / scCaliperTwoEdgeResult（构造 + 字段） | svCaliperResult.h 7-41 | 卡尺结果 |
| scFindLine::{构造/析构 17-18, SetStartXYEndXY×2 21-34, GetStartXYEndXY×2 27-38, SetLineSeg 40, GetLineSeg 41, SetCaliperParams 43, SetCaliperNum 48, SetCaliperSearchDirection 49, SetCaliperSearchLength 50, SetCaliperProjectionLength 51, GetCaliperNum 53, GetCaliperSearchDirection 54, GetCaliperSearchLength 55, GetCaliperProjectionLength 56, SetCaliperMasked×2 58-59, ClearCaliperMasked 60, GetCaliper×2 63-70, SetCaliperProperty×2 73-79, EnableCaliperSortByScore 80, EnableCaliperSortReverse 81, EnableCaliperPeakDetect 82, EnableLineConstraint 83, EnableJudgeGrayLightSide 86, EnableJudgeGrayDarkSide 87, EnableJudgeGrayForward 90, EnableJudgeGrayBackward 91, EnableJudgeGrayInward 94, GetCaliperProperty×2 97-98, SetOutLineNum 101, SetOutLinePrecent 102, SetAngleConstrain 105, Set/GetMaxFitPointNum 108-109, Set/GetFitPointIndex 112-113, Set/GetFitLineIndex 116-117, Set/GetFit2SegmentEnable 120-121, Execute×4 124-127, GetResult×2 130-131, GetAllFitData 134, GetAllFitLine 137, GetAllFitLineSeg 139, GetFitData 143, GetEdgeCenterData 144, GetEdge1Data 145, GetEdge2Data 146, GetUsed×2 147-148, GetCaliperToolOneEdge 151, GetCaliperToolTwoEdge 152, GetCaliperResultOneEdge 155, GetCaliperResultTwoEdge 156, SetDefaults 162, UpdateCaliper 163} | svFind.h 14-238 | 卡尺找线 |
| scFindCircle::{构造/析构 243-244, SetCenterRadiusAngleStartAngleSpan×2 247/260, GetCenterRadiusAngleStartAngleSpan×2 253/265, SetCircularArc 270, GetCircularArc 271, SetCaliperParams 273, SetCaliperNum…GetCaliperProjectionLength 278-285, SetCaliperMasked×2 287-288, ClearCaliperMasked 289, GetCaliper×2 292-299, SetCaliperProperty×2 302-308, EnableCaliperSortByScore 309, EnableCaliperSortReverse 310, GetCaliperProperty×2 313-314, SetFitMethod 317, GetFitMethod 320, SetOutLineNum 323, SetOutLinePrecent 324, Set/GetMaxFitPointNum 327-328, Set/GetFitPointIndex 331-332, Set/GetFitCircleIndex 335-336, Execute×4 339-342, GetResult×2 345-346, GetAllFitData 349, GetAllFitCircle 352, GetAllFitCircularArc 354, GetFitData 359, GetEdgeCenterData 360, GetEdge1Data 361, GetEdge2Data 362, GetUsed×2 363-364, GetCaliperToolOneEdge/TwoEdge 367-368, GetCaliperResultOneEdge/TwoEdge 371-372, SetDefaults 378, UpdateCaliper 379} | 240-418 | 卡尺找圆/圆弧 |
| scFindEllipse::{构造/析构 15-16, SetCenterRadiiAngleStartAngleEnd×2 19/35, GetCenterRadiiAngleStartAngleEnd×2 27/41, SetEllipseArc 47, GetEllipseArc 48, SetCaliperParams 50, SetCaliperNum…GetCaliperProjectionLength 55-63, SetCaliperMasked×2 65-66, ClearCaliperMasked 67, GetCaliper×2 70-78, SetCaliperProperty×2 81-87, EnableCaliperSortByScore 88, EnableCaliperSortReverse 89, GetCaliperProperty×2 92-93, SetFitMethod 96, GetFitMethod 99, SetOutLineNum 102, SetOutLinePrecent 103, Execute×4 106-109, GetFitData 112, GetUsed×2 113-114, GetCaliperToolOneEdge/TwoEdge 117-118, SetDefaults 124, UpdateCaliper 125} | svFindEllipse.h 12-154 | 卡尺找椭圆 |
| scFindGenRect::{构造/析构 40-41, SetCenterLengthsRotationRound×2 43-49, GetCenterLengthsRotationRound 51, SetCornerPoLengthsRotationRound×2 54-60, GetCornerPoLengthsRotationRound 62, SetGenRect 65, GetGenRect 66, SetCaliperParams/Num/SearchDirection/SearchLength/ProjectionLength 69-77, …LineX ×9 81-93, …LineY ×9 96-108, …Circle ×9 111-123, GetCaliper×2 127-135, SetCaliperProperty×2 138-144, EnableCaliperSortByScore 145, EnableCaliperSortReverse 146, GetCaliperProperty×2 149-150, SetFitMethod 153, GetFitMethod 156, SetOutLineNum 159, SetOutLinePrecent 160, Execute×2 163-164, GetFitData 167, GetUsed 168, GetCaliperToolOneEdge/TwoEdge 171-172, GetLineOY/YOPP/OPPX/XO 175-178, GetCirclePo/Px/Py/Popp 181-184, SetDefaults 190, UpdateCaliper 191, UpdateCaliperLineX/LineY/Circle 192-194, FindLineX/FindLineY/FindCircle 196-198}；enum GenRectSeg 19-30、FindMethod 33-37 | svFindGenRect.h 14-273 | 找圆角矩形 |
| scFindObround::{构造/析构 29-30, SetCenterLengthsRotation×2 32-37, GetCenterLengthsRotation 39, SetCornerPoLengthsRotation×2 42-47, GetCornerPoLengthsRotation 49, SetObround 52, GetObround 53, SetCaliperParams…GetCaliperProjectionLength 55-67, GetCaliper×2 70-78, SetCaliperProperty×2 81-87, EnableCaliperSortByScore/Reverse 88-89, GetCaliperProperty×2 92-93, SetFitMethod 96, GetFitMethod 99, SetOutLineNum 102, SetOutLinePrecent 103, Execute×2 106-107, GetFitData 110, GetUsed 111, GetCaliperToolOneEdge/TwoEdge 114-115, SetDefaults 121, UpdateCaliper 122}；enum ObroundSeg 19-26 | svFindObround.h 14-158 | 找长圆（跑道形） |
| FindEdgeToolPointResult（构造 24-33）/ FindEdgeToolFitResult（构造 45-51, ConverToLineSeg 53-58, ConvertToCircleArc 59-101, ConvertToCircle 102-109） | svFindEdgeTool.h 13-110 | 沿多段线卡尺链的点/拟合结果 |
| scFindEdgeTool::{构造/析构 121-122, SetPolylineArc 124, GetPolylineArc 125, SetCaliperParams 127, SetCaliperSpacing 132, SetCaliperSearchDirection 133, SetCaliperSearchLength 134, SetCaliperProjectionLength 135, SetSegmentCaliperSpacing 136, GetCaliperSpacing 138, GetCaliperSearchDirection 139, GetCaliperSearchLength 140, GetCaliperProjectionLength 141, GetSegmentCaliperSpacing 142, SetIsConvertToCircle 144, GetIsConvertToCircle 145, SetCaliperMasked 147, ClearCaliperMasked 148, SetCaliperProperty×2 150-158, EnableCaliperSortByScore 160, IsEnableTwoPolarity 162, SetOutLineWay 164, SetOutLineNum 165, SetOutLinePrecent 166, Execute 168, GetFindEdgeToolExecuPointResult 170, EnableFit 172, SetOutLineMethod 173, GetFitResult 174, GetTwoEdgeCaliperFitResult_Edge1 175, _Edge2 176, SetFitType 178, GetFitUsed 180, GetTwoEdgeCaliperUsed_Edge1 181, _Edge2 182, GetCaliperToolOneEdge 184, GetCaliperToolTwoEdge 185, UpdataCaliperAffineRect 188, UpdataCaliperAffineRect_Circle 189, GetAllSegScaffineRect 190, ExecuteFit 191, ExecuteFit_Circle 192}；enum eFitType 115-119 | 112-239 | 多段线（直线+圆弧）卡尺链 |
| sfFitLine 13 / sfFitLineOutLine 14 / sfFitLineOutLine2 15 / sfFitCircle 18 / sfFitCircleOutLine 19 / sfFitEllipse 22 / sfFitEllipseOutLine 23 / sfFitConcentricCircle 26-27 / sfFitMultiLine 30 / sfFitMultiCircle 33 | svFit.h 13-33 | 拟合函数 |
| scFineSearchResult::{构造 16}；内联 GetScore 18, GetContrast 20, MatchRect 22, MatchRegion 23；字段 26-29 | svFineSearch.h 13-30 | 精定位结果 |
| scFineSearchTool::{构造/析构 35-36, Set/GetGranularity 40-41, Set/GetNoiseThre 44-45, Set/GetTotalGradMagThre 48-49, Train 52, GetModelOrigin 55, GetTrainResultImage 58, GetTrainModelImage 61, GetTrainRectRegion 64, GetTrainAffineRectRegion 65, SaveTrainModelToFile 68, LoadTrainModelFromFile 69, SetDofNominalRotate 73, SetDofZoneRotate 74, SetDofNominalSize 77, SetDofZoneSize 78, Set/GetAcceptThreshold 81-82, Set/GetContrastThreshold 85-86, Set/GetOverlapThreshold 89-90, SetNumToFind 93, GetNumToFind 94, Execute 97, GetResultNum 100, GetResult 103} | 32-109 | 精定位工具 |
| scGeomSearchResult 构造 16 + 内联 getter ×18（GetSizeX 18 … GetAuxiliaryModelOrigin2 37） | svGeomSearch.h 13-67 | 几何定位结果 |
| scGeomSearchResultSet::{构造×3 72-74, operator= 75, ~ 77, Reset 81, GetResultsNum 84, GetResults 87, GetResult 90, ReOrderByScore 93, …Clutter 94, …Coverage 95, …FitError 96, …WeightedScore 97, …Contrast 98, …PositonX 99, …PositonY 100, copy 106} | 69-109 | 结果集 |
| scGeomSearchDof::{构造/拷贝/=/~ 114-117, SetNominalRotate×2 120-121, SetZoneRotate×2 122-123, SetNominalSize 126, SetZoneSize 127, SetNominalSizeX 130, SetZoneSizeX 131, SetNominalSizeY 134, SetZoneSizeY 135, GetRotate×2 138-139, GetSize 142, GetSizeX 145, GetSizeY 148, GetIsFixedRotate 151, GetIsFixedSize 154, copy 161, clean 162} | 111-163 | 广义自由度（角度/尺度区间） |
| scGeomSearchDofSet::{构造×3/=/~ 168-172, Reset 176, InsertDof 179, AdddDof 182, DeleteDof 185, GetDofsNum 188, GetDofs 191, GetDof 194, copy 199} | 165-202 | 自由度集合 |
| scGeomSearchPattern::{构造/拷贝/=/~ 207-210, Set/GetGranularity 215-216, Set/GetGranularityFine 217-218, SetNoiseThre 221, GetNoiseThre 222, Set/GetTotalGradMagThre 225-226, Set/GetAuxiliaryModelOrigin 229-230, Train×4 233-236, UnTrain 239, IsTrained 242, TrainFeaturesEditable 245, GetTrainFeaturesLow/High/Quick 248-250, SetEditedFeaturesQuick/Low/High 252-254, GetModelOrigin 257, GetTrainSrcImage 260, GetTrainResultImage 263, GetTrainModelImage 266, GetTrainRectRegion 269, GetTrainAffineRectRegion 270, SavePatternToBinaryFile 273, LoadPatternFromBinaryFile 274, SavePatternToXML 275, LoadPatternFromXML 276, GetMirrorPattern 279, copy 290, clean 291} | 204-295 | 几何模板 |
| scGeomSearchPatternSet::{构造×3/=/~ 300-304, Reset 308, InsertPattern 311, AddPattern 314, DeletePattern 317, GetPatternsNum 320, GetPatterns 323, GetPattern 326, SaveToBinaryFile 329, LoadFromBinaryFile 330, SaveToXML 331, LoadFromXML 332, copy 337} | 297-339 | 多模板集合 |
| scGeomSearchRuntime::{构造/析构 344-345, Set/GetAcceptThreshold 349-350, Set/GetContrastThreshold 353-354, Set/GetOverlapThreshold 357-358, SetNumToFind 361, GetNumToFind 362, SetIgnorePolarity 365, GetIgnorePolarity 366, EnableFullImage 369, GetIsFullImage 370, EnableAlgoAccu 373, GetIsAlgoAccu 374, SetAttractTimes 377, GetAttractTimesLow 378, GetAttractTimesHigh 379, Set/GetClutterThld 382-383, Set/GetFitErrorThld 386-387, EnableDeleteCoarseOverlap 391, GetIsDeleteCoarseOverlap 392, SetPattern 395, SetPatternSet 396, GetPatternSet 399, ResetPatternSet 402, GetPatternNum 405, SetDof 408, SetDofSet 409, GetDofSet 412, ResetDofSet 415, GetDofNum 418, Execute 421, GetResultNum 424, GetResultSet 427, GetResultSetOrderByClutter 428, …ByCoverage 429, …ByFitError 430, …ByWeightedScore 431, GetResultSetCoarseStage 432, SaveSearchParamToFile 435, LoadSearchParamFromFile 436, GetSearchRect 439} | 341-452 | 几何定位运行期 |
| scEdgeInspect::{构造/析构 35-36, Set/GetMax/MinDefectDistanceToBasisLine 38-41, Set/GetIsEnableMaxDefectDisToBasisLine 42-43, EnableDefectWidthFilter 45, SetMax/MinDefectWidth 46-47, GetMax/MinDefectWidth 48-49, IsEnableDefectWidthFilter 50, EnableDefectAreaFilter 52, SetMax/MinDefectArea 53-54, GetMax/MinDefectArea 55-56, IsEnableDefectAreaFilter 57, Set/GetInspectDefectType 59-60, EnableInspectGap 62, Set/GetIsGapWidthFilter 63-64, SetMax/MinThreGapWidth 65-66, GetMax/MinThreGapWidth 67-68, IsEnableInspectGap 69, EnableIgnoreTerminalGap 71, IsEnableIgnoreTerminalGap 72, Execute×3 74-76, GetInspectDefectResultNum 78, GetInspectDefect×2 79-80, GetInspectGapNum 82, GetInspectGap×2 83-84, IsConvexCorrect 87, CaculateWidth×3 88-90, CaculateArea×2 92-93, CaculateAreaOverFlow×2 94-95}；EdgeInspectDefectResult 12-19；EdgeInspectGapResult 21-25；enum DefectType 30-34 | svEdgeInspect.h 12-122 | 单边缘缺陷（凸/凹/间隙）判定 |
| scEdgeInspectTool::{构造/析构 34-35, SetPolylineArc 37, GetPolylineArc 38, SetCaliperParams 40, SetCaliperSpacing 45, SetCaliperSearchDirection 46, SetCaliperSearchLength 47, SetCaliperProjectionLength 48, SetSegmentCaliperSpacing 49, GetCaliperSpacing 51, GetCaliperSearchDirection 52, GetCaliperSearchLength 53, GetCaliperProjectionLength 54, GetSegmentCaliperSpacing 55, Set/GetIsConvertToCircle 57-58, SetCaliperMasked 60, ClearCaliperMasked 61, SetCaliperProperty 63, EnableCaliperSortByScore 67, SetOutLineWay 69, SetOutLineNum 70, SetOutLinePercent 71, SetOutLineMethod 73, 缺陷/间隙参数透传 75-109, GetIsLostSomeBasisLine 111, Execute 113, GetFindEdgeToolExecuPointResult 115, GetFitResult 116, GetDefectResult 118, GetGapResult 119}；结果结构 7-29 | svEdgeInspectTool.h 7-127 | 卡尺链 + 单边缘缺陷 |
| scEdgePairInspect::{同 scEdgeInspect 参数 41-80, Set/GetDefectDirType 65-66, Execute×3 82-84, GetInspectDefectResultNumEdge1 86, GetInspectDefectEdge1×2 87-88, …Edge2 89-91, GetInspectGapNumEdge1 93, GetInspectGapEdge1×2 94-95}；结果结构 11-24；enum DefectType 29-33、DefectDirtype 34-39 | svEdgePairInspect.h 11-128 | 双边缘缺陷 |
| scEdgePairInspectTool::{同 EdgeInspectTool 34-114, SetCaliperProperty(双极性) 63-68, SetDefectDirType 101, GetInspectDefectDirType 102, GetIsLostSomeBasisLine 116, Execute 118, GetFindEdgeToolExecuPointResult 120, GetFitResult 121, GetDefectResult 123, GetGapResult 124, GetEdge1DefectResult 125, GetEdge1GapResult 126, GetEdge2DefectResult 127}；结果结构 5-29 | svEdgePairInspectTool.h 5-139 | 卡尺链 + 双边缘缺陷 |
| scEdgeWidthInspect::{同参数 41-80, Execute×3 82-89（输出中线/偏移/上下限线）, GetInspectDefectResultNumEdge 91, GetInspectDefectEdge×2 92-93, GetInspectGapNumEdge 95, GetInspectGapEdge×2 96-97}；结果结构 11-24；枚举 29-39 | svEdgeWidthInspect.h 11-125 | 宽度（胶线宽）缺陷 |
| scEdgeWidthInspectTool::{同 PairTool 49-133（无 Set/GetIsEnableMaxDefectDisToBasisLine，已注释 97-98）, GetDefectResult 138, GetGapResult 139, GetBasisOffsetLine 140}；结果结构 6-44 | svEdgeWidthInspectTool.h 6-151 | 卡尺链 + 宽度缺陷 |

### 轮廓 / 读码 / 颜色 / 频域 / 形态学 / 文件 / GUI

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| CConcaveSortType 12-18；CConcaveDefect（构造 26-31, SetConcaveContour 32-35） | svContourAnalysis.h | 凹缺陷结构 |
| scContourAnalysis::{构造×4 41-44, ~ 45, SetContour×3 48-50, GetContour 51, IsConvex 54, BoundingRect 56, MinEncloseRect 57, MinEncloseCircle 58, MaxInscribedRect 59, MaxInscribedCircle 60, EnableFilterWidth/IsEnabledFilterWidth/SetFilterWidthThre/GetFilterWidthThre 63-66, …Deepth 68-71, …Area 73-76, …Length 78-81, EnableSort 84, Execute 87, ConvexHull 90, GetConvexHullFeacturelet 91, GetConvexHullIndex 92, GetConcaveDefect 95, CalConcaveAreaAndDeepth 96, CalRotateParam 97, CalConcaveArea 98, SplitConcaveContour 99} | 38-120 | 凸包、最小外接/最大内接、凹缺陷 |
| CConComparisonSortType 8-13；ConHomographyDOF 16-21；CConComparisonPtPair 23-27；CConComparisonDefect（构造 36-42, SetContour 43-46）；CContourAlignType 49-53 | svContourComparison.h | 轮廓比对结构 |
| scContourComparison::{构造×2 58-59, ~ 60, SetContourSrc 64, GetContourSrc 65, SetShapeDst×2 68/70, GetShapeDst 69, Set/GetAlignMethodType 74-75, SetAlingPointAndAngle 78, GetAlignAngle 79, GetAlignPointSrc 80, GetAlignPointDst 81, SetAlingNPointsAndHomographyDOF 84, GetAlignNPoints 85, GetHomographyDOF 86, GetHomography 89, EnableContourFilter 93, IsEnableContourFilter 94, Set/GetFilterSmoothPara 96-97, Set/GetFilterDistanceThre 99-100, Set/GetDistanceThre 104-105, EnableDistinguishGroup 108, IsEnableDistinguishGroup 109, 缺陷过滤 113-126, EnableSort 129, Execute 133, GetScrFilterFeatureletChainSet 136, GetScrAlignedFeatureletChainSet 137} | 55-177 | 图像轮廓 vs CAD 图元偏差检测 |
| scContourDetect::{构造×2 20-21, ~ 22, Set/GetNoiseThre 24-25, Set/GetLengthThre 27-28, Execute×6 30-35, GetContour 37, GetContourCount 39, GetContourImage×2 41-42, Enable/IsEnable/Set/GetXGradientMagThre 44-47, …YGradientMagThre 49-52, …GradientAngleThre 54-57, Release 83, SobelEdegDetect×2 85-86, PeakDetect×4 88-92, SubPixelInterp 94, CreateContourList 95, ExecuteMask×2 97-98, ReMapAgreeUpDownLimit 100, JudgeIsInLimit 101}；OCTLUT_LEN/DIRLUT_LEN 10-11 | svContourDetect.h 17-102 | 亚像素边缘轮廓提取 |
| scContourFilterTool::{构造/析构 12-13, Set/GetSmoothPara 16-17, Set/GetDistanceThre 20-21, Execute×4 24-29, GetResultVertices 32, GetResultPolyline 33, GetResultFeatureletVector 34, GetResultFeatureletChainSet 37, GetResultVerticesIndex 40, GetResultVerticesIndexAll 43, GetSmoothResultPolyline 46, GetSmoothResultFeatureletVector 47, GetSmoothResultVertices 48, GetSmoothResultFeatureletChainSet 51}；sfContourSmooth×3 63-65；sfContourFilter×6 68-73 | svContourFilterTool.h 9-73 | 轮廓平滑 + 多边形抽稀 |
| scContourOffsetTool::{构造/析构 13-14, Set/GetOffsetType 23-24, Set/GetOffsetPos 27-28, Set/GetOffsetDistance 31-32, Set/GetProcSelfintersect 35-36, Execute 41, GetContourResultNum 44, GetContourResult 47, GetContourResultAll 50, GetArcFromEndpointAndConvex(static) 53, IsValidContour 57, IsClockWise 60, ComputeConcavity 63, IsAllFlat 66, ComputeVerticesOffsetDir 69, ExpandDirToFlatPoint 72}；enum ContourOffsetType 16-20 | svContourOffsetTool.h 10-81 | 多段线内缩/外扩（等距线） |
| scContourSegmentTool::{构造/析构 14-15, Execute×8 18-27, GetSegmentResult 30, GetSegmentResultAll 33, GetContourFilterTool 36, IsContourValid 40, CircleArcFitConstraint×2 43-44, ThreePointsTransToArc 47} | svContourSegmentTool.h 11-52 | 轮廓分段为直线/圆弧 |
| scCurvedLineDetect::{构造/析构 14-15, Set/GetLineWidth 24-25, Set/GetLinePointThreHigh 26-27, Set/GetLinePointThreLow 28-29, Set/GetLinePolarity 30-31, Set/GetLineLengthThre 32-33, Execute×3 35-37, GetResultCurvedLine 39, GetResultCurvedLinePoints 40, GenerateGaussKernel 43, GenerateFirstDeriGaussKernel 44, GenerateSecondDeriGaussKernel 45, CalculaeteConvolve 46, CalculaeteConvolve_YFirst 47, SeekLinePoints 48, LinkLinePoints 49, LinkFromStartPointRight 50, LinkFromStartPointLeft 51, FindNextIndex×2 52/55, ClearMemory 53, Execute_Do 54, PeakDetect 56}；enum LinePoliraty 18-22 | svCurvedLineDetect.h 11-71 | Steger 型曲线（线条）检测 |
| svCodeCalibrateDef.h SVCODE_API 宏 3-7；枚举 CodeType1D/CodeType2D/DecodeMethod/AppMode/DiscreteFlag/DistortionFlag/MirrorMode/PolarityMode/RectangleFlag/SegmentationMethod/BoxDisplayMode/SymbolType/BitsPerCell/EdacLevel/CompressionMode/ProcessingPlatformType/CodeType/VerifyStandard/VerifyLabel/VerifyProcessType/CodeTypeDM/CodeTypeQR 9-188；ProLoadCodeReaderDll/ProLoadCodeCNNDll/ProLoadCodeVCRDll 190-194 | 1-194 | 读码公共枚举 |
| Find1DCodePara（构造 62-102）/ Code1DResult（构造 118-126, operator= 128-147）/ sc1DCodeTool::{构造/析构 154-155, Set/GetFind1DCodePara 157-158, Set/Get1DCodeVerifyEnable 160-161, Set/Get1DCodeVerifyPara 163-164, Execute×2 166-167, SortByCoordXY 170}；MAX_CODE_LENGTH 13 | svCode1D.h 13-180 | 一维码 |
| FindCornerPara（构造 25-30）/ Code2DResult（构造 41-45）/ scDMCodeCalibrate::{构造/析构 53-54, 拷贝 56, operator= 57, SetFindCornerPara×2 60/64, SetFindCodePara 61, GetFindCornerPara 65, Set/GetFindDMCodePara 67-68, EnableReDecode 70, IsEnableReDecode 71, Execute×2 73-74}；sfGetHomography 85-88；sfGetHomographyOutLine 91-94 | svCodeCalibrate.h 16-94 | DM 码棋盘格标定板 |
| FindDMCodePara（构造 52-80）/ DecodeMatrixResult（构造 94-104, operator= 106-123）/ scDMCodeTool::{构造/析构 131-132, Set/GetFindDMCodePara 134-135, Set/GetSampleLevelGlobal 137-138, SetDMCodeType 140, GetCodeType 141, Set/GetDecodeMethod 143-144, Set/GetAppMode 146-147, Set/GetDiscreteFlag 149-150, Set/GetDistortionFlag 152-153, Set/GetMirrorMode 155-156, Set/GetPolarityMode 158-159, Set/GetRectangleFlag 161-162, Set/GetMaxCodeNum 164-165, Set/GetBarSize 167-168, Set/GetSampleLevel 170-171, Set/GetWaitingTime 173-174, Set/GetDebugFlag 176-177, Set/GetAdvanceParam 179-180, Set/GetAdvanceParam2 182-183, Set/GetElemMinWidth 185-186, Set/GetElemMaxWidth 188-189, Set/GetDMCodeVerifyEnable 191-192, Set/GetDMCodeVerifyPara 194-195, Execute×2 197-198, SortByCoordXY 201} | svCodeDM.h 16-239 | DM 码 |
| FindQRCodePara（构造 46-72）/ DecodeQRResult（构造 86-96, operator= 98-115）/ scQRCodeTool::{同 DM 的 setter/getter 集（SetQRCodeType 129, GetCodeType 130 …）123-187, Execute×2 189-190, SortByCoordXY 193} | svCodeQR.h 16-227 | QR 码 |
| FindCodePara（构造 51-85）/ CodeResult（构造 103-111, operator= 113-133）/ scCodeReaderTool::{构造/析构 141-142, Set/GetFindCodePara 144-145, Set/Get1DCodeVerifyEnable 147-148, Set/Get1DCodeVerifyPara 150-151, Set/Get2DCodeVerifyEnable 153-154, Set/Get2DCodeVerifyPara 156-157, Execute×2 159-160, SortByCoordXY 163} | svCodeReader.h 14-174 | 统一读码器（仅 x64） |
| FindVCRCodePara（构造 57-95）/ DecodeVCRResult（构造 106-114, operator= 116-129）/ scVCRCodeTool::{构造/析构 136-137, Set/GetFindVCRCodePara 139-140, …SampleLevelGlobal/DecodeMethod/CPUFreq/SymbolType/AutoParam/ContrastIndex/SampleWidth/BitsPerCell/EdacLevel/CompressionMode/Prefiltering/ExtendLen/TotalTimeOut 142-179, Set/GetLocCodeSizeModule 181-182, Set/GetLocEdgeContrast 184-185, Set/GetNormalLocRadio 187-188, Set/GetNormalLocFineEdgeMode 190-191, Set/GetDiscreteFlag 193-194, Set/GetPolarityMode 196-197, Set/GetDecoderCapacity 199-200, Set/GetMaxCodeNum 202-203, Set/GetBarSize 205-206, Execute×2 208-209, SortByCoordXY 212} | svCodeVCR.h 15-259 | VeriCode 类码 |
| Code1DVerifyPara（构造 44-81）/ Code1DVerifyResult（构造 107-128）/ Code2DVerifyPara（构造 147-161）/ Code2DVerifyResult（构造 189-212） | svCodeVerifyDef.h 6-213 | ISO 15415/15416/29158 码质评级 |
| svColor.h | 1-10 | 汇总 include，空 |
| scColorCalibrationResult::{构造/析构 17-18, Clear 20, SaveToFile 21, LoadFromFile 22}；scColorCalibration::{构造/析构 31-32, Clear 34, LoadTargetDataFromFile 36, GetRGBDataFromImage×2 38-39, Execute 41, GetCalibrationResult 43, GetMaxDE 44, GetMeanDE 45, GetStDevDE 46, GetArrayDE 47} | svColorCalibration.h 10-51 | 色卡颜色校正 |
| scColorDifference::{构造/析构 13-14, SetCalibrateResult 16, SetFastCTLut 18, ColorTrain×2 20-21, CalculateColorDifference×3 23-25, GetModelL/A/B/C/H 27-31, GetProductL/A/B/C/H 33-37, GetDL/DA/DB/DC/DH 39-43} | svColorDifference.h 10-47 | 色差 ΔE |
| scColorIdentify::{构造/析构 21-22, Reset 24, SetSaturationThre 26, SetIdentifyPrecicion 28, AddSample×2 30-31, ExcuteIdentify×2 33-34, GetSampleNums 36, GetSampleBinNums 37, GetSampleSpectrum 38, GetProductSpectrum 39}；enum Precision 13-18 | svColorIdentify.h 10-43 | 颜色识别（色谱比对） |
| enum ImagePlane 13-21 / ImageColorSpace 23-27；scPlaneRange::{构造×4 32-35, ~ 37, Update 45, UpdateWithClipping 47}+内联 Get* 39-43；scColorRange::{构造×3 60-62, ~ 63, UpdateUsingColorFromImagePoint×4 96-100, UpdateUsingMeanColorFromImageRegion×4 102-106, operator= 108}+内联 SetName 65-81, GetName 82, Set/GetPlaneRange0/1/2 84-91, Set/GetColorSpace 93-94；scColorRangeItem::{构造×2 120-121, ~ 123, operator= 124}+SetSelected/GetSelected 127-128；scColorRangeCollection::{构造×2 136-137, operator= 139}+内联 ~ 140, Add 143, Clear 144, SetItem 146-151, GetItem 153-163, RemoveAt 165-170, Insert 173-178, GetCount 180, GetSelectedCount 182-192；scColorSegmenterTool::{构造/析构 200-201, SetColorRangeCollection 204, GetColorRangeCollection 205, Execute×3 207-209, GetResult×2 210-211} | svColorSegmenterTool.h 13-216 | 颜色分割（每通道标称±容差+柔化） |
| scColorTransform::{构造/析构 10-11, RGB2LAB 13, RGB2LCH 14, SetODLut 16, RGB2OD 17, SetHueLut 19, RGB2HSI 20, RGB2HSL 21} | svColorTransform.h 7-25 | 颜色空间转换 |
| svFreqImageProccess.h 枚举 FourierFactor/FourierExponent/FourierDC/GenFreqFilterMode/FreqFilterMode/FreqBandFilterMode/FreqFilterType 6-63；sfConvertData×4 66-69；sfChannelCompose 72；sfChannelDecompose 73；sfMoveData×2 76-77；sfFastFourierTransform 92；sfInvFastFourierTransform 113；sfRealFourierTransform 127；sfInvRealFourierTransform 142；sfConvol 153；sfGenIdealFilter 165；sfGenIdealBandFilter 178；sfGenGaussFilter 192；sfGenGaussBandFilter 210；sfGenMeanRectFilter 225；sfGenMeanRectBandFilter 241；sfGenMeanEllipseFilter 256；sfGenMeanEllipseBandFilter 272；sfGenSinBandFilter 284；sfConvertComplexToImage×2 287-288；sfConvertConvolToImage×2 291-292 | 1-292 | 频域变换与滤波器生成 |
| scFreqImagePreProccessTool::{构造/析构 10-11, Set/GetFreqTransformMode 15-16, Set/GetFreqIdealParam 22-23, Set/GetFreqIdealBandParam 30-31, Set/GetFreqGaussParam 39-40, Set/GetFreqGaussBandParam 51-52, Set/GetFreqMeanRectParam 60-61, Set/GetFreqMeanRectBandParam 70-71, Set/GetFreqMeanEllipseParam 79-80, Set/GetFreqMeanEllipseBandParam 89-90, Set/GetFreqSinBandParam 96-97, GetFreqFilterType 100, GetFreqFilterMode 103, GetFreqBandFilterMode 106, GetFreqFilterParam 109, Execute 112, GetResultImageWidth 115, GetResultImageHeight 118, GetResultImageFloat 121, GetResultImage 124, GetStretchResultImage 127} | 7-140 | 频域预处理 |
| scFreqBandPassDefectEnhanceTool::{构造/析构 10-11, Set/GetFreqTransformMode 15-16, Set/GetFreqIdealBandParam 22-23, Set/GetFreqGaussBandParam 34-35, Set/GetFreqMeanRectBandParam 43-44, Set/GetFreqMeanEllipseBandParam 52-53, SetFreqSinBandParam 59, GetFreqSinBandParam 60, GetFreqFilterType 64, GetFreqFilterParam 67, Set/GetDiffFilterHalfWidth 70-71, Execute 74, GetResultImageWidth 77, GetResultImageHeight 80, GetFreqPreProcResultImageFloat 83, GetFreqPreProcResultImage 86, GetDiffProcResultImageFloat 89, GetDiffProcResultImage 92, GetDiffProcStretchResultImage 95, Free 98} | 7-112 | 带通 + 差值缺陷增强 |
| scFreqLowPassDefectEnhanceTool::{构造/析构 11-12, Set/GetFreqTransformMode 16-17, Set/GetFreqIdealParam 21-22, Set/GetFreqGaussParam 29-30, Set/GetFreqMeanRectParam 37-38, Set/GetFreqMeanEllipseParam 45-46, GetFreqFilterType 49, GetFreqFilterParam 52, EnableMedianFilter 55, IsEnableMedianFilter 56, Set/GetMedianFilterHalfWidth 59-60, Execute 63, GetResultImageWidth 66, GetResultImageHeight 69, GetFreqPreProcResultImageFloat 72, GetFreqPreProcResultImage 75, GetDiffProcResultImageFloat 78, GetDiffProcResultImage 81, GetDiffProcStretchResultImage 84, Free 87} | 8-102 | 低通背景差缺陷增强 |
| sfGrayDilate×2 12-13 / sfGrayErode×2 15-16 / sfMorphGrad×2 18-19 / sfGrayOpen×2 21-22 / sfGrayClose×2 24-25 / sfWhTophat×2 27-28 / sfBlkTophat×2 30-31 / sfMedian×2 33-34 / enum MorphType 36-45 / sfFilterMorph 47 | svGrayMorph.h | 灰度形态学 |
| SCRGBQUAD/SCBITMAPFILEHEADER/SCBITMAPINFOHEADER/SCBITMAPINFO 25-60；smDIB_HEADER_MARKER 20；smWIDTHBYTES 21；scDIB::{构造/析构 68-71, Init×10 74-99, Write×3 102-108, GetImage×6 111-124, Set/GetXPelsPerMeter 139-142, Set/GetYPelsPerMeter 145-148, Set/GetBFHReserved1 151-152, Set/GetBFHReserved2 155-156, Free 159, PaletteSize 160, NumColors 161}+内联 IsValid 127, Width 130, Height 133, BitCount 136 | svDIB.h 20-169 | BMP 读写 |
| SVDXFFILE_API | svDxfFileDef.h 3-7 | DXF 库导出宏 |
| CDXFEntitiesAttrib 13-35 / CDXFLayerAttrib 37-54 / CDXFGroupAttrib 56-67 / CDXFBlockAttrib 69-86 / CDXFLineTypeAttrib 88-105 / enum DxfVersion 107-114；scDxfFile::{构造/析构 120-121, Init×4 124-127, ConnectEnable 138, GetModel×2 142-143, GetGuiGraphicData×2 146-147, GetShapeData×2 148-149, ModelToGuiGraphic 152, GuiGraphicToModel 153, Clear 156, GetGroups 159, GetLayers 162, GetBlocks 165, GetModelFromGroup×2 168-169, GetAttribFromGroup×2 170-171, GetModelFromLayer×2 174-175, GetAttribFromLayer×2 176-177, GetModelFromBlock×2 180-181, GetAttribFromBlock×2 182-183, GetEntitiesNum×2 187-188, GetGroupNum 191, GetLayerNum 194, GetBlockNum 197, GetVersion 200, GetGroupAttrib×2 203-204, GetLayerAttrib×2 207-208, GetEntitiesAttrib×4 211-215, GetBlockAttrib×2 218-219, GetGraphicMinValue 222, GetGraphicMaxValue 223, TransformEntitiesAttrib 230, TransformGuiGraphic 233, Write 237, Connect 240, SampleToLWPolyline 243, ReadDxfGroupsCode 246, ProcessDXFGroupsCode 249, GetStrippedLine 253, StripWhiteSpace 254, DeleteModelFromBlock 257, AddVersion 260, AddLayerAtrrib 263, AddEntitiesAttrib 266, AddBlock 269, AddBlockEntitiesAttrib 270, AddGroup 273, AddLineTypeAttrib 276, HandleLineTypeAttrib 277, AddEntitiesArc 280, AddEntitiesCircle 282, AddEntitiesEllipse 284, AddEntitiesEllipseArc 286, AddEntitiesLine 288, AddEntitiesPoint 290, AddEntitiesContour 292, AddEntitiesRay 294, AddEntitiesXline 296, AddEntitiesInsert 298, AddEntitiesLWPolyline 300, HandleLWPolylineData 302, AddEntitiesSpline 304, HandleSplineData 306, AddEntities3DFace 309, AddText 312, AddMText 315, HandleMTextData 316, AddEntitiesVertexAttrib 319, AddEntitiesVertex 320, EndEntitiesVertex 321, GetIntValue 323, GetInt16Value 324, GetRealValue 325, GetStringValue 326, LoadConfigFromFile 329, CreateDirectoryPro 330, DxfString×2 333-334, DxfReal 335, DxfInt 336, DxfHex 337, StrReplace 338, ResetHandle 340, GetHandle 341, WriteHeader 343, WriteSection 344, WriteCoord 345, WritePoint…WriteEntities 348-364, WriteTable 366, WriteTableEntry 367, WriteTableVPort 368, WriteTableLinetype×2 369-370, WriteTableLayer 371, WriteTableStyle 372, WriteTableAppid 373, WriteTableDimStyle 374, WriteTableBlockRecord×2 375-376, WriteBlock 377, WriteEndBlock 378, WriteBlockSpace 379, WriteGroup 380, WriteObject 381, CalculateGraphicMaxMinValue 384, AddLWPolyline 387}+内联 Set/GetConnectTolerance 130-131, Set/GetConnectSampleInterval 134-135, IsConnectEnable 139, Set/GetEnableReadEntities 226-227 | svDxfFile.h 13-418 | DXF 读写 |
| sfGraphicRotate×13 8-20 / sfGraphicMirror×13 23-35 / sfGraphicRotateMirror×13 38-50 / sfModelRotate 52 / sfModelMirror 53 / sfModelMirrorRotate 56 / sfGraphicNormalRotate×13 60-72 / sfModelNormalRotate 74 / sfGraphicShift×13 77-89 / sfModelShift 91 | svGraphicTrans.h | DXF 图元几何变换 |
| scGuiAffineRect::{构造/析构 18-19, EnableGuiDOF 66, Set/GetCenterLengthsRotationSkew×4 69-94, SetAffineRect 97, GetAffineRect 99, SetCenterCrossExtent 102, GetetCenterCrossExtent 103, BoundingRect 105, GetTipText×3 107-109, Transform 111, Draw 113, DrawLabel 114, HitTest 115, SetCursor 116, DragStart 118, DragAnimate 119, DragStop 120, DragCancel 121, SetFillEnabled 123, IsFillEnabled 124, SetFillColor 126, GetFillColor 127, DrawNormal 131, DrawSelected 132, DrawAnimate 133, LoadCursor 135, InitTipText 136, GetBoundRect 137, HitTestHandles 138, GetHandleRect 139, GetAffineRectDrag 142}+GetType 21；TrackerHit 37-50；GuiAffineRectDOF 53-61 | svGuiAffineRect.h 15-158 | 仿射矩形交互控件（MFC） |
| scGuiAnnulus::{同类成员 18-117}+GetType 21；TrackerHit 38-53；GuiAnnulusDOF 56-62 | svGuiAnnulus.h 15-132 | 圆环交互控件 |
| scGuiAnnulusSection::{同类成员 18-161, SetDirectionAdornment 122}+GetType 21, GetDirectionAdornment 123-124；TrackerHit 43-57；DiectionAdorment 60-65；DOF 68-80 | svGuiAnnulusSection.h 15-182 | 圆环段交互控件 |
| scGuiCalibration3D::{构造/析构 18-19, EnableGuiDOF 52, SetAffineRectTop/Bevel/Bottom 55-57, GetAffineRectTop/Bevel/Bottom 59-61, SetCenterCrossExtent 64, GetetCenterCrossExtent 65, BoundingRect 67, GetTipText×3 69-71, Transform 73, Draw 75, DrawLabel 76, HitTest 77, SetCursor 78, Drag×4 80-83, DrawNormal/Selected/Animate 86-88, LoadCursor 90, InitTipText 91, HitTestHandles 92, GetHandleRect 93}+GetType 21；TrackerHit 24-38；DOF 41-48 | svGuiCalibration3D.h 15-105 | 三面标定块交互控件 |
| scGuiCaliper::{同 scGuiAffineRect（无 GetAffineRectDrag/hitRegion）18-136}+GetType 22；TrackerHit 38-49；GuiCaliperDOF 52-60 | svGuiCaliper.h 16-152 | 卡尺交互控件 |

## 工作原理

### 1. 公共约定与错误码

- **角度**：所有几何 API 用 `scRadian`（弧度）或 `scDegree`（度）强类型（svAngle.h:21-122），构造时不自动规范化；图形类的"起始角"在 Set 时一律 `SignedNorm()` 到 [−π,π)（svCircularArc.h:55,147；svAnnulusSection.h:78；svEllipseArc.h:45），张角（span）保持原值且带符号：span≥0 表示角度递增方向（svAnnulusSection.h:57）。`IsInSpan`：span≥0 判 φ∈[start,end)，span<0 判 φ∈(end,start]（svCircularArc.h:98-101）。找圆张角允许 [−4π,4π)（svFind.h:251）。
- **坐标系**：图像坐标 x 向右、y 向下；`sc2Vector(x,y)`。角度按数学定义 atan2(y,x)，因 y 向下，正角在屏幕上表现为顺时针。
- **HStatus**（svError.h:5-36）：`typedef long`，`HSuccess=0`。**所有非零错误码都写成前导 0 的字面量，在 C/C++ 里是八进制**：HSingular=001001₈=513，HNullVector=514，HDivisionByZero=515，HInvalidImage=1025，HInvalidImageFormat=HInvalidImageSize=1026（两个宏同值），HNoData=1537，HBadFile=1538，HBadFormat=1539，HBadParam=1540，HMemErr=1541，HUnsupport=1542，HInvalidRegion=2049，HInvalidHistogramSize=2561，HBadNumSamples=3073。若复刻需要与日志/配置中出现的数值对上，必须用这些十进制值。
- **公共枚举**（svDef.h）：`EdgePolarity` eDarkToLight=0 / eLightToDark=1 / eDontCare=2（沿搜索方向由暗到亮为 0）；`CaliperSearchDirection` eInward=0（指向圆心）/ eOutward=1；`OutLineMethod` eCombination=0 全组合 / eRansac=1 / eRobust=2 加权 / eRansacRobust=3；`FitMethod` 代数距离=0 / 几何距离=1；`SortOrder` eDescending=0 / eAscending=1；`CoordSortMethod` XOnly0 YOnly1 XFirst2 YFirst3；`MultiFitSortMethod` 点数=0 / RMS=1；`MirrorType` 无0 水平1 垂直2 水平垂直3；`RotateType` 0/90/180/270 → 0..3；`Accuracy` VeryFine=1 Fine=2 Coarse=4；`CoarseScale` 1..6 对应 1、1/2…1/32（注意 CoarseScale4 的枚举值是 3）；`InterpolationType` Nearest1 Linear2 Cubic3；`MorphStructType` 1×3 横/竖/45°/135° 线=0..3、3×3 菱形=4、3×3 方形=5；`Segmentation` None/Map/HardThresh/SoftThresh/ThreshImage=0..4；`MorphOp` Dilate/Erode/Open/Close × H/V/S = 0..11；`ShapeType` 0..43（ePoint=1 … eAffineRect=5、eCircle=6 … eLabelPen=43）；`Measure`（blob 特征）eLabel=0、eArea=1、eNumChildren=2、eCenterMassX/Y=3/4、惯性 5-10、图像外接框 11-19、主轴外接框 20-28、边界长度 29、周长 30、非圆度 31-33（svDef.h:88-133）。

### 2. 变换类

- `sc1Xform`：y = s·x + o；组合 (s1,o1)∘(s2,o2) = (s1s2, s1o2+o1)（sv1Xform.h:75-78）；逆 (1/s, −o/s)，s=0 → HSingular（62-73）。
- `sc2XformLinear`：p' = C·p + t（sv2XformLinear.h:202-205），从左到右组合 (C1C2, C1t2+t1)（45）。逆 (C⁻¹, −C⁻¹t)（121-135）。MapVector 只乘 C；MapAngle(θ) = atan2(C·(cosθ,sinθ))（162-166）；MapArea = A·|det C|（178-181）。ComposeBase：右侧若 IsLinear 则取其 LinearXform 直接相乘，否则包成 `sc2XformComposed`（207-223）。C 的分解（xRot/yRot/xScale/yScale 或 scale/aspect/shear/rotation）在 sc2Matrix 中（不在本分片）。
- `sc2XformRigid`：角 a + 平移 t，缓存 sin/cos（sv2XformRigid.h:22-30）；p' = R(a)p + t；组合 (a1+a2, R(a1)t2+t1)（113-117）；逆 (−a, −Rᵀt)（107-111）；MapAngle = θ+a。
- `sc3Xform`：三维 C(3×3)+t，同二维公式（sv3Xform.h:78-132）。
- `sc2XformComposed`：变换指针链，`<this> = <xfm1> * <xfm2>`，Pre/PostCompose 在头/尾插入，Invert 颠倒顺序（sv2XformComposed.h:23-43）。BetterVision 只在 vsAlignTool10 的 vsAlignToolDef.h 引用 2 次 sc2XformLinear，其余变换类零调用。

### 3. 仿射矩形与图形约定（scAffineRect 等）

- 模型：单位正方形 → 仿射矩形的线性变换 `m_xAffineRectFromUS`（svAffineRect.h:136），(0,0)→Po、(1,0)→Px、(0,1)→Py、(1,1)→Popp；字段：中心 m_vPc、边长 m_dXLen/m_dYLen、x 边相对 X 轴的转角 m_rXRot、y 边相对 Y 轴的转角 m_rYRot（131-134）。
- 推断公式（Cognex ccAffineRectangle 约定，已由调用方数据印证 skew=π 使 y 边反向，见 vsBaseAlignTool.cpp:18548-18553）：
  u_x = (cos θx, sin θx)，θy = θx + skew，u_y = (−sin θy, cos θy)；
  Px = Po + Lx·u_x，Py = Po + Ly·u_y，Popp = Po + Lx·u_x + Ly·u_y，center = Po + (Lx·u_x + Ly·u_y)/2。
  skew=0 时为普通旋转矩形（y 边在 x 边逆时针 90° 的数学方向，图像中表现为"向下"）。
- `scAnnulus`：基准半径 r + 径向比例 rs（默认 0.5）；内径 = rs>1 ? r : r·rs，外径 = rs>1 ? r·rs : r（svAnnulus.h:64-69）；rs>1 称"离心"（卡尺由内向外，svAnnulusSection.h:60）。退化：rs==1 或 r≤0 或 rs≤0（81-82）。椭圆环同理按半轴向量缩放（svEllipseAnnulus.h:77-82,101）。
- `scGenRect`：无切变旋转矩形 + 圆角半径 m_dRound（svGenRect.h:124-130）；四边命名 OY=Po→Py、YOPP=Py→Popp、OPPX=Popp→Px、XO=Px→Po，四角弧分别在 Po/Px/Py/Popp（71-78）。`scFindGenRect` 的位标志顺序与此一致（svFindGenRect.h:19-30）。
- 阵列 ROI（4 个类）：在圆/圆弧上等分 N 个小圆或小矩形，矩形可选是否随径向旋转（bChange，默认 false 不转）（svCircleArcArrayRectRoi.h:24,68）；等分方式（是否含端点）闭源未知。
- `scCrossPoint`：中心 + 两臂长度 + 旋转；Map 只映射中心，不改长度与角度（svCrossPoint.h:76）。
- `scFeaturelet`：位置、梯度方向角、幅值（≥0，svFeature.h:43）、权重（默认 1）、是否模 180°。映射特征角时先转切线（θ−90°）映射再加回 90°（53-58）。`scFeatureletChainSet` 把所有特征平铺在一个数组，链用 (起始索引, 长度, 是否闭合) 描述（84-94）；IsRightHanded = 闭合链有向面积 ≥0（172-175）；ProportionPositiveCrossProduct 公式见 203-222。

### 4. 卡尺与找线/找圆（BetterVision 实际在用的核心）

- **单卡尺** `scCaliperOneEdge`（svCaliper.h:12-110）：在仿射矩形内沿 x 边（搜索方向）投影、做半宽 `FilterHalfSize` 的差分滤波，取对比度 ≥ `ContrastThreshold` 且符合极性的峰作为边缘；可开分数排序/反序/峰值检测，以及"边缘某侧灰度在 [low,high] 内"的四种灰度校验（亮侧/暗侧/前/后，`nJudgeRangeStart/Length` 指判定区间在边缘外的起点与长度）。投影与滤波数组可直接取出（95-97）。多评分函数（对比度、到中心距离、中心偏移、极性灰度…）每个由 (X0,X1,XC,Y0,Y1) 五元组定义，推断为 Cognex 风格分段线性函数，确切形状闭源。结果字段：分数、边缘点 XY、相对中心偏移、对比度（svCaliperResult.h:13-17）。
- **双卡尺** `scCaliperTwoEdge`：期望边缘对宽度 `EdgePairWidth`，两边缘各有极性；结果含中心点、宽度、两边缘点/偏移/对比度（svCaliperResult.h:26-40）；评分函数多出归一化宽度、宽度差（高低两套参数）、跨中心分布、中间平均灰度（svCaliper.h:166-206）。
- **scFindLine**（svFind.h:14-238）：在线段 start→end 上放 N 个卡尺，卡尺搜索方向 = 线方向 + `SearchDirection`（scRadian），搜索长度、投影长度可调；每个卡尺取第 `FitPointIndex` 个候选点参与拟合（`MaxFitPointNum` 控制每卡尺输出点数），双边缘时 `FitLineIndex` 选中心线/边 1/边 2；剔除局外点：`SetOutLineNum(n, method)` 为绝对个数，`SetOutLinePrecent(p)` 为百分比 0~100（m_bNumOrPrecent 区分，228-231）；可加角度约束、直线约束（距离阈值默认 1.5 px）、`Fit2SegmentEnable`（两端都必须有点参与，对应 sfFitLineOutLine2）。`Execute` 返回 scLine 或 scLineSeg 与 RMS。
- **BetterVision 调用模式**（BaseRoughLineSearchTool.cpp:3166-3209，供复刻参考）：SetCaliperNum → SetCaliperMasked → SetCaliperParams(N, 搜索角, 搜索长, 投影长) → SetStartXYEndXY → `SetOutLineNum(n, eRansacRobust)` → SetFitPointIndex → EnableCaliperSortByScore → 双边缘模式下第二极性取第一极性的反向（DarkToLight↔LightToDark，DontCare 保持）→ Execute；失败错误号 −31−j。缺省值（BaseRoughLineSearchTool.h:66-68,124-131）：卡尺数 20、投影长 20、搜索长 100、搜索角 π/2、局外点 10、对比度阈值 10、滤波半宽 1。找圆缺省（BaseRoughCircleSearchTool.h:61-66,123-131）：圆心 (200,200)、半径 100、起始 0、张角 2π、eInward、20 卡尺、投影 20、搜索 100、局外点 10、对比度 10、半宽 1、eDontCare、单边缘、按分数排序。
- **scFindCircle**：圆弧上等分 N 个卡尺，方向 eInward/eOutward，`FitMethod` 代数/几何距离，局外点同上；**无**灰度校验、峰值检测、角度/直线约束（svFind.h:240-418）。scFindEllipse 局外点缺省方法为 eRansacRobust（svFindEllipse.h:102-103），找线/找圆/找圆角矩形/找长圆缺省 eRobust。
- **scFindGenRect**：三组卡尺参数（x 向边、y 向边、圆角）各自独立，数组下标 0/1/2（svFindGenRect.h:237-240）；`eFind4Line` 只找 4 条边，`eFind4Circle` 找 4 个角圆（33-37）。
- **scFindEdgeTool**（沿 scPolylineArc 的卡尺链）：按"间距"而非个数布卡尺，可逐段自定义间距；每段形状 0 直线 / 1 圆弧 / 2 整圆（svFindEdgeTool.h:205）；结果 `FindEdgeToolFitResult` 用两端点 + "凸度"描述线段或圆弧，其中 `m_dConvex` 实为**圆弧张角 θ（弧度，带符号）**：b = tan(θ/4)，k = ½(1/b − b) = cot(θ/2)，圆心 c = ½[(P1+P2) + k·(−(y2−y1), x2−x1)]，r = |c−P1|，起始角 = atan2(P1−c)，张角 = θ（59-101）；整圆时 P1、P2 为直径两端（102-109）。

### 5. 拟合（svFit.h，BetterVision 未直接调用，经 scFind* 间接使用）

直线（可加角度约束）、带局外点直线（outcount 个点剔除 + used 标志）、两组点共线拟合、圆（可加半径约束，缺省 10）、椭圆（可加角度约束）、同心圆（各环点数 nums）、多直线/多圆（距离阈值、最少点数、最多条数、排序方式）（13-33）。

### 6. 几何定位 scGeomSearch（PatMax 仿制）与 scFineSearch

- 训练：模板图 + 训练区域（仿射矩形或任意 scShape，可带掩模）+ 模板原点（svGeomSearch.h:233-236）；粒度（粗/细）、噪声阈值（缺省 10）、总梯度幅值阈值控制特征提取；低/高/快速三套特征链可读出并编辑（248-254）；可存二进制或 XML（是否带训练源图）；可生成镜像模板（279）；两个辅助标记点随结果变换输出（229-230,36-37）。
- 运行：接受阈值、对比度阈值（缺省 10）、重叠阈值、目标数、忽略极性、全图搜索、高精度、attract 次数（低/高缺省 2）、clutter/fitError 阈值（−1=不限）、删除粗定位重叠（缺省 true）（349-392）；自由度 = 角度区间 [low,high] + 去重范围 dupRange，尺度 / X 尺度 / Y 尺度区间（120-135）；支持多模板 × 多自由度。结果：分数、X/Y 尺度、对比度、匹配外接矩形与仿射区域、模板序号、自由度序号、训练→运行的 2D 线性变换、eval/clutter/coverage/fitError、是否接受、是否精阶段（39-61）。
- `scFineSearchTool` 是只含单模板、单自由度的精简版（svFineSearch.h:32-109）。
- **BetterVision 两者调用次数均为 0**（定位实际走 QuickSearch/PatternSearch，见其他分片）。

### 7. Blob（scBlobTool / scBlobSceneDescription）

- 流程：分割（无/查表/硬阈值/软阈值/阈值图）→ 可选掩模与形态学 → 连通（eWholeImageGreyScale / eGreyScale / eLabelled）→ 清理（eNone / ePrune 删小于 minPels 的 / eFill 把小块并入外围）→ 计算特征（惯性、轮廓可开关）→ 可选客户坐标变换（原点、平移、角度）（svBlob.h:19-50，svBlobSceneDescription.h:121-133）。
- 单 blob 字段语义（svBlobSceneDescription.h:27-77）：面积、质心、图像外接框（中心/极值/宽高/宽高比）、二阶矩 inertiaX/Y/Min/Max、主轴角 angle、伸长率 elongation、主轴对齐外接框、边界像素数、周长、三种非圆度、轮廓点列；树结构（父、兄弟、首末子、子数）表示孔洞嵌套。
- BetterVision 用法（BaseRoughBlobInspectTool.cpp:2895-2980）：`SetSegmentationHardThresh(阈值, invert=缺陷类型)`、eGreyScale、eFill、MinPels=最小接受面积、开惯性与轮廓、Execute(图, ROI 仿射矩形) → `filter(eArea, min, max, 0)` → `numBlobs()`<1 判失败（错误号 −26；Execute 失败 −24、GetBSD 空 −25）→ `sort(eArea, eAscending)` 后 `getBlob(1)` 取最小面积、`sort(eArea, eDescending)` 后 `getBlob(1)` 取最大面积。由此推断 **getBlob 下标从 1 开始**（Cognex CVL 约定）。软阈值另有 2 处调用。

### 8. 标定（svCalibrate.h / svCodeCalibrate.h）

- `scCalibrateResult`：三种模式 eNonlinearProject=1（15 参）、eLinearProject=2（6 参）、eEasyDistortion=4（单参 k）（svCalibrate.h:14-19）。15 参的含义由 getter 顺序推断为：PXX、PXY、PXC、PYX、PYY、PYC、PDX、PDY（8 参射影 H，h33=1）、K（径向畸变）、Tx、Ty、Sx、Sy、skew、rot（射影线性部分的分解）（38-52）。推断映射：x' = (PXX·x+PXY·y+PXC)/(PDX·x+PDY·y+1)，y' 同理，再叠加径向畸变 k；精确公式闭源。RMS 单独存取（54-55）。
- 持久化（调用方，vsBaseVisionAlign.cpp:19847-19858、20691-20698）：XML 元素 `DistorCorrResult` 下 `p0`…`p14` 与 `RMS`。
- 靶标：棋盘格 eChessboard=1、点阵 eDotTarget=2、网格线 eGridLine=4（76-81）；dXTitle/dYTitle 为格子物理尺寸；Quad 版的阈值缺省 16、可输出外围点（122）；网格线版噪声阈值+长度阈值（131）；手动 ROI 版需给列×行、黑角点、形态学、亚像素窗口 7（117-118）。`scFiducialParam` 缺省：不找基准标记、噪声 16、轮廓长度 [16, DBL_MAX]、拟合 RMS 阈值 0.5、非圆环、X 轴为长轴、拟合圆、棋盘格、标记不在中心（86-98）。BetterVision 只用 Quad/DotTarget/GridLine 的带角点输出版（DlgDistorCorrImage.cpp:331-354）。
- `scDMCodeCalibrate`：棋盘格角点 + 板上 DM 码（码内容给出绝对格坐标）联合求"图像角点 ↔ 板坐标"。参数 FindCornerPara 缺省：格子尺寸 1、强度阈值 16、不输出外围点（svCodeCalibrate.h:25-30）；Execute 返回 bool + nErrorCode，调用方解释（DmCodeCalibrate.cpp:225-297）：−1 图像无效、−2 棋盘格大小≤0、−3 取子图失败、−4 角点检测失败、−5 角点 <5、−6 读码失败、−7 码数 0、−8 重读失败、−9 重读码数 0、−10 重读码数错误、−11 多码 XY 坐标系不一致、−12 X 方向不一致、−13 Y 方向不一致、−14 偏移不一致。
- `sfGetHomography`（8 参版，svCodeCalibrate.h:85-88）：两个视野各自的"图像角点 + 板标签"，按共同板坐标配对求两视野图像间的 3×3 H（h[9]），并输出配对后的点列；`sfGetHomographyOutLine` 带局外点个数与 used 标志，不支持 eAuto（91-94）。BetterVision 用于两码"关联"（DmCodeCalibrate.cpp:463-469）；vsAlignTool10 中大量调用的 4 参 `sfGetHomography(src,dst,h,dof)` 来自 svHomography.h（不在本分片）。

### 9. 读码

- 1D（svCode1D.h:16-102）、DM（svCodeDM.h:16-80）、QR（svCodeQR.h:16-72）、统一读码器（svCodeReader.h:14-85，仅 x64）、VCR（svCodeVCR.h:15-95）各有参数结构，缺省值已在覆盖清单行号处；要点：DM 缺省解码方法 Default，QR 缺省 Vsb；码尺寸范围 20~500 px；DM/QR 等待 1000 ms，统一读码器 5000 ms、各类码最多 5 个、线程 1；1D 缺省全部码制开启、宽 30~2400、高 10~2000、扫描线 20（3~50）。
- 结果均含 4 角点（缺省单位正方形）+ 最长 512 字节字符串 + 可选质量评级（svCodeVerifyDef.h：1D 按 ISO 15416，阈值 A/B/C/D 如 Dcd 62/50/37/25、Mod 70/60/50/40、Sc 70/55/40/20；2D 缺省 ISO 15415、16×16、孔径 10、StdAperture/SysMag 400）。
- BetterVision 持久化 DM 参数的 XML 键（BaseRoughDMCodeReadTool.cpp:52-80，元素 `FindDMCodePara`）：methodDecode、SampleLevelGlobal、modeApp、flagDistortion、modeMirror、flagDiscrete、modePolarity、flagRectangle、MaxCodeNum、MinBarSize、MaxBarSize、SampleLevel、WaitingTime（枚举按整数写）。

### 10. 边缘缺陷检测（EdgeInspect / EdgePair / EdgeWidth，BetterVision 未调用）

以 scFindEdgeTool 的拟合线/圆/弧为基准，逐卡尺计算边缘点到基准的距离；距离超出 [Min,Max] 判缺陷卡尺，相邻缺陷卡尺合并为一个缺陷：尺寸≈卡尺数×间距（圆/弧按弧长），面积≈Σ距离×间距，"溢出面积"另算；无边缘的连续卡尺记为间隙，可忽略端点间隙、按宽度过滤（svEdgeInspect.h:12-121）。双边缘版本按 DefectDirtype 决定凹凸判定方向（svEdgePairInspect.h:34-39）；宽度版输出中线、中线偏移及两边各自的上下限线（svEdgeWidthInspect.h:82-89）——属点胶胶线宽度检测，复刻点胶检测时可参考。上述为由字段推断的原理。

### 11. 轮廓、颜色、频域、形态学、图像变换、文件

- `scContourDetect`：Sobel 梯度 → 非极大值抑制 → 亚像素插值 → 链接成轮廓，噪声阈值（梯度幅值，uchar）+ 最短长度；可按 X/Y 梯度幅值区间与梯度方向区间筛选（svContourDetect.h:24-101）。
- `scContourFilterTool`：先 N 点平滑（<1 不平滑）再按距离阈值抽稀（阈值越大点越少，Douglas-Peucker 类），可返回保留点在原轮廓中的索引（svContourFilterTool.h:15-43）；`scContourSegmentTool` 用这些索引做端点约束的圆弧拟合，得到多段线（svContourSegmentTool.h:17-47）；`scContourOffsetTool` 做多段线内缩/外扩，凸度→圆弧见 `GetArcFromEndpointAndConvex`（svContourOffsetTool.h:16-53）。
- `scContourAnalysis`：凸包、外接矩形、最小外接旋转矩形/圆、最大内接矩形/圆（线性规划）、凹缺陷（面积/深度/宽度/长度过滤与排序）（svContourAnalysis.h:54-99）。`scContourComparison`：图像轮廓经"点+角度"或"N 点+自由度"对准到 CAD 图元后按距离阈值找偏差缺陷（svContourComparison.h:74-133）。`scCurvedLineDetect`：高斯一/二阶导 + Hessian 找线中心点、高低阈值、极性、长度过滤、链接（svCurvedLineDetect.h:18-56）。
- 颜色：色卡校正（ΔE 统计）、ΔE 色差（可选 CMC）、颜色识别（色谱直方图比对）、颜色分割（每通道 标称±容差+柔化，RGB 或 HSI）、颜色空间转换（Lab/LCh/OD/HSI/HSL）。BetterVision 全部零调用。
- 频域：FFT/RFT（归一化 none/sqrt/N，正逆必须配对，见 svFreqImageProccess.h:104-111）、九类滤波器生成、频域卷积；两个"缺陷增强"工具 = 频域滤波后与原图/局部均值做差（推断）。零调用。
- 灰度形态学（svGrayMorph.h）：BetterVision 只在显示预处理里用（vsDisplayModule.cpp:208-264）：类型 0 腐蚀、1 膨胀、2 开、3 闭、4 白顶帽、5 黑顶帽、6 形态梯度、7 中值；结构元类型 0~5 = MorphStructType，6 = 自定义 W×H 全 255 核（只对腐蚀/膨胀走 `sfFilterMorph`），其余类型若选 6 则退回横线 1×3。
- 图像变换（svAfftrans.h）：旋转平移、任意角旋转（输出尺寸随角度变化并返回平移量）、90° 倍数旋转、镜像；BetterVision 显示模块调用 sfMirror（vsDisplayModule.cpp:523），旋转走 sfRotateMirror2（不在本分片）。
- `scDIB`：只读写 8/24/32 位非压缩 BMP（注释 svDIB.h:16-17），另支持 16 位灰度；BetterVision 的 BMP 读写全走它（vsBaseVisionAlign.cpp:128-178，82 处引用）。
- DXF（svDxfFile.h / svEntitiesData.h / svGraphicTrans.h）：完整的 DXF 读写（图层/组/块/线型、按位选读图元种类 eEntitiesAll=2¹⁸−1、近邻图元连接容差与采样间隔、版本 AC1015~AC1032）与图元平移/旋转/镜像；零调用。

### 12. GUI 控件（MFC，scGuiGraphic 派生）

仿射矩形、圆环、圆环段、三面标定块、卡尺交互控件：句柄命中码、自由度位掩码（尺寸/位置/旋转/切变…）、中心十字尺寸（缺省 16×16）、拖拽四步（Start/Animate/Stop/Cancel）、填充色。BetterVision 只用 `scGuiAffineRect`（80 处 / 34 文件），其余零调用。

## 接口与调用关系

本分片头文件依赖（不在本分片）：svShape.h、svVector.h、svMatrix.h、svMath.h、svHandle.h、svLine.h、svLineSeg.h、svRect.h、svPolyline.h、svPolylineArc.h、svObround.h、svPose.h、svImage.h、vpImage.h、vpRotateMirror.h、svHomography.h、svXMLConfigurator.h、svShapeTree.h、svGuiGraphic.h、svModelData.h、svShapeData.h、svMeasure.h。

调用统计（标识符整词计数，VisionASM10 = ASM，vsAlignTool10 = ALIGN；"文件"为出现的文件数）及 HALCON 对应：

| 类 / 函数 | ASM 次(文件) | ALIGN 次(文件) | 主要调用点 | 判断的 HALCON 等价 |
|---|---|---|---|---|
| scRadian / scDegree | 467(45) / 820(38) | 207(5) / 815(8) | vsBaseAlignTool.cpp、BaseRough*SearchTool.cpp | 直接用 double + rad()/deg()；需自写 SignedNorm/NormMod180 |
| SignedNorm / NormMod180 / SignedNormMod180 / Norm | 123 / 177 / 183 / 56 | 49 / 59 / 107 / 1 | 同上 | tuple_fmod 自写规范化 |
| scAffineRect | 152(32) | 34(1) | BaseRough*Tool.cpp、vsBaseAlignTool.cpp:18511 | gen_rectangle2（无切变）；有切变需 hom_mat2d + gen_region_polygon |
| scGuiAffineRect | 80(34) | 0 | 各工具 .h | draw_rectangle2 / Qt 交互 ROI |
| scFindLine | 7(7) | 0 | BaseRoughLine/Corner/Rect/Combine/GrayRect/CornerCircle/SpeciPick | gen_measure_rectangle2 + measure_pos（每卡尺）+ 自写剔点拟合；或 add_metrology_object_line_measure + apply_metrology_model |
| scFindCircle | 2(2) | 0 | BaseRoughCircle/CornerCircle | add_metrology_object_circle_measure；或 measure_pos 环形布卡尺 + fit_circle_contour_xld |
| SetCaliperParams / SetCaliperProperty / SetOutLineNum / SetFitPointIndex / EnableCaliperSortByScore / SetStartXYEndXY / SetCaliperMasked | 79 / 104 / 50 / 40 / 52 / 109 / 52 | 0 | 同上（含其他同名接口） | measure_length1/2、measure_threshold、measure_transition、num_measures |
| eRansacRobust | 41(7) | 0 | 找线/找圆调用 | fit_line_contour_xld 'tukey'/'drop' + 自写"剔除 n 个最大残差点" |
| scBlobTool / scBlob / scBlobSceneDescription | 5 / 13 / 17 | 0 | BaseRoughBlobInspectTool.cpp、DlgPatternCenterSet.cpp | threshold → connection → fill_up → select_shape('area') → area_center / smallest_rectangle1/2 / orientation_region / moments_region_2nd |
| scCalibrateResult | 5(2) | 29(3) | DlgDistorCorrImage.cpp、vsBaseAlignTool.cpp | 自写 15 参模型；或 vector_to_proj_hom_mat2d + 径向除法模型 |
| sfCalibtareQuad / DotTarget / GridLine | 3 / 3 / 3 | 0 | DlgDistorCorrImage.cpp:331-354 | saddle_points_sub_pix（棋盘格）/ 点阵：threshold+fit_ellipse / 网格线：lines_gauss 求交 |
| scDMCodeCalibrate / Code2DResult | 2 / 9 | 0 | DmCodeCalibrate.cpp | find_data_code_2d + saddle_points_sub_pix |
| sfGetHomography(8 参) / OutLine | 1 / 0 | (4 参版 45 / 6) | DmCodeCalibrate.cpp:463；vsBaseAlignTool.cpp | vector_to_proj_hom_mat2d / hom_vector_to_proj_hom_mat2d（'normalized_dlt'/'gold_standard'） |
| scDMCodeTool / scQRCodeTool + FindDMCodePara / FindQRCodePara | 1 / 1 + 8 / 8 | 0 / 1 | BaseRoughDMCodeReadTool、BaseRoughQRCodeReadTool | create_data_code_2d_model('Data Matrix ECC 200' / 'QR Code' / 'Micro QR Code') + find_data_code_2d |
| sc1DCodeTool / scCodeReaderTool / scVCRCodeTool | 0 | 0 | — | find_bar_code（1D）；ECC140 与 VeriCode 无 HALCON 对应 |
| scDIB | 82(27) | 0 | vsBaseVisionAlign.cpp:128-178 等 | read_image / write_image 'bmp' |
| HStatus / IsSuccess / HSuccess | 88 / 207 / 26 | 0 / 0 / 5 | 图像读写返回值判断 | — |
| sfMirror / sfRotate | 2 / 1(注释) | 0 | vsDisplayModule.cpp | mirror_image / rotate_image |
| sfGray* / sfMedian / sfFilterMorph | 各 1 | 0 | vsDisplayModule.cpp:223-260 | gray_erosion_shape / gray_dilation_shape / gray_opening_shape / gray_closing_shape / gray_tophat / gray_bothat / gray_range_rect / median_image / gray_erosion_rect |
| scFeatureletChainSet | 36(15) | 0 | 定位工具显示轮廓 | XLD 轮廓 |
| scCircle / scCircularArc / scGenRect | 23 / 5 / 2 | 0 | 找圆工具、vsVisionAlignDef、VisionAlignGui | gen_circle_contour_xld 等 |
| scGeomSearch* / scFineSearch* | 0 | 0 | — | create_shape_model / find_scaled_shape_model / find_aniso_shape_model / find_shape_models |
| sfFit* | 0 | 0 | — | fit_line_contour_xld / fit_circle_contour_xld / fit_ellipse_contour_xld |
| scFindEllipse / scFindGenRect / scFindObround / scFindEdgeTool / scEdge*Inspect* | 0 | 0 | — | metrology ellipse/rectangle2；measure 链 |
| scContour* / scCurvedLineDetect | 0 | 0 | — | edges_sub_pix / smooth_contours_xld / gen_polygons_xld('ramer') / segment_contours_xld / gen_parallel_contour_xld / shape_trans_xld('convex') / smallest_circle_xld / inner_circle / lines_gauss |
| scColor* / scFreq* / sfFFT 系 | 0 | 0 | — | trans_from_rgb、class_ndim_norm；fft_generic / rft_generic / gen_* filters / convol_fft |
| scDxfFile / sfGraphic* / CEntities* | 0 | 0 | — | read_contour_xld_dxf / write_contour_xld_dxf（层/组/块属性需自写） |
| 其余变换类、阵列 ROI、椭圆族、scContourTree、scCrossPoint、scDiagonal*、scGui{Annulus,AnnulusSection,Calibration3D,Caliper} | 0 | 0 | — | — |

谁调用本范围：上表"主要调用点"；本范围内部互相调用：scFind* 内含 scCaliperOneEdge/TwoEdge（svFind.h:159-160）；scEdge*InspectTool 内含 scFindEdgeTool + scEdge*Inspect（svEdgeInspectTool.h:122-123）；scContourSegmentTool 内含 scContourFilterTool（svContourSegmentTool.h:50）；scDMCodeCalibrate 内含 scDMCodeDefaultTool（svCodeCalibrate.h:81，不在本分片）。

## 复刻要点

1. **角度规范化**必须逐字复刻：SignedNorm→[−π,π)、NormMod180→[0,π)、SignedNormMod180→[−π/2,π/2)，半开区间端点归属不能错（svAngle.h:72-77,92-97）；vsAlignTool10 里旋转量大量经过这些函数后再换算成 PLC 整数，端点处理影响 ±180° 附近的符号。
2. **仿射矩形角点**按 §3 公式（u_y = (−sin(θx+skew), cos(θx+skew))），vsBaseAlignTool.cpp:18511/18548 用 skew=0/π 构造虚拟目标 5678 点，复刻时数值要逐点核对日志 "目标5678坐标(虚拟)"。
3. **找线/找圆**：参数集、缺省值、"第二极性取反"、`SetOutLineNum(n, eRansacRobust)` 为"剔除 n 个点"语义、`FitPointIndex` 选第几个候选点、掩模卡尺不参与、失败错误号 −31−j。卡尺沿线等分的位置公式、差分滤波核形状、对比度定义闭源，建议自写投影+差分（对外暴露 GetProjectValues/GetFilterValues 可对拍），不要直接套 HALCON metrology 的 RANSAC，否则剔点集合不同、结果有亚像素差。
4. **Blob**：getBlob 按 1 起始；eGreyScale+eFill+MinPels；面积用像素计数（硬阈值）；filter 后 numBlobs(true) 计过滤后数量；错误号 −24/−25/−26 与结果字符串 "Blob Execute Error" 等原样保留。
5. **标定结果持久化**：`DistorCorrResult/p0..p14/RMS` 键名与顺序原样；DM 码标定 14 个错误码与中文提示原样。
6. **HStatus 数值**按八进制换算后的十进制使用。
7. **DM 码参数 XML 键**（13 个）与枚举整数值（DecodeMethod Default0/Vsb1/Vsc2、MirrorMode Close0/Open1/Both2、PolarityMode BlackOnWhite0/WhiteOnBlack1/Both2 等）原样。
8. **显示预处理**的形态学类型 0~7 与结构元 0~6 编号原样（vsDisplayModule.cpp:217-262）。
9. 凸度/张角→圆弧换算（svFindEdgeTool.h:59-101）是 cot(θ/2) 形式，若复刻 DXF/胶路多段线需用同一公式。

## 疑点与缺陷

1. svError.h:12-36 错误码前导 0 = 八进制；HInvalidImageFormat 与 HInvalidImageSize 同为 002002（1026），无法区分。`IsSuccess(status)` 宏参数未加括号（7）。
2. sv2XformLinear.h:185 `InvMapArea` 断言写成 `assert(IsSingular())`，逻辑反了（Debug 下正常变换必断言）。
3. sv3Xform.h:124-132 `invMapVector` 用逆变换整体映射（含平移），与注释 "c⁻¹·vect" 不符。
4. svAngle.h:170-178 `scAngle16(scRadian/scDegree)` 结果被强转 `unsigned char`，16 位角只剩低 8 位；165-168 `scAngle8(scAngle16)` 用 +127 而非 +128 舍入。svAngle.h:200 二参 `sfRadianAverage` 声明为 inline 却无函数体。
5. sv2XformLinear.h:17 注释写"刚体变换"（复制错误）。sv2XformCalib2.h、sv2XformPerspective.h 是空文件。
6. svCodeReader.h 末尾缺 `#pragma pack(pop)`（push(8) 泄漏到包含者）；svFreqImageProccess.h / svFreqImagePreProccessTool.h / svFreqBandPassDefectEnhanceTool.h / svFreqLowPassDefectEnhanceTool.h 完全没有 pack；svEdgeInspectTool.h、svEdgePairInspectTool.h、svDxfFileDef.h 缺 `#pragma once`。
7. svDef.h:324-331 全局 `#pragma warning(disable …)` 且不恢复，波及所有包含者；所有 *_API 宏都挂在 SVCORE_EXPORTS 上（5-57）；svColorSegmenterTool.h:9 头文件里 `using namespace std;`。
8. svGenRect.h:53-54 `GetCornerPoLengthsRotationRound` 的 xLen/yLen 按值传递，无法输出；svGuiAnnulusSection.h:109-113 Get 版 dRadius/dRadialScale 按值传递且非 const。
9. svFindEdgeTool.h:53-58 `ConverToLineSeg` 以 (P2,P1) 反序构造线段；214 行注释称 m_lFitType 为 0/1/2 与 115-119 的位标志 1/2/4 矛盾；72-73 `1.f` 浮点字面量混入 double 计算。
10. svColorSegmenterTool.h:173-178 `Insert` 仅在 index<size 时插入，无法追加到末尾；`GetSelectedCount` 有符号/无符号比较。
11. svEntitiesData.h:38-41 `CEntitiesBase` 有虚函数但无虚析构，DeleteEntities 若经基类指针 delete 属未定义行为；工厂函数无导出宏。
12. svFeature.h:193-197 `AnyFeatureletIsMod180` 注释说"全部"，名字说"任一"。
13. svCaliper.h 注释 "GetCaliperResult 默认第一个即评价分数最高"——但还有 EnableSortByScore 开关，未开时顺序不保证（推断）。
14. svEdgePairInspect.h:37-38 DefectDirtype 2/3 的名字（CenterToSide / SiteToCenter）与注释（两边到中间 / 中间到两边）相反；svEdgeWidthInspectTool.h:144 成员名 m_EdgePairInspect 实为 scEdgeWidthInspect。
15. svGeomSearch.h:42 m_dSizeY 注释写"X方向缩放"；AdddDof 拼写错误（182）。svFindEllipse.h 函数名 ...AngleEnd 实参为张角。svCalibrate.h 函数名 sfCalibtare（Calibrate 拼错）、sfCalculateRadio（Ratio）。svCalibrate.h:136 等以非 const 引用作临时对象缺省实参（`scFiducialParam &param = scFiducialParam()`），只有 MSVC 扩展才能编译。
16. 调用方 BaseRoughBlobInspectTool.cpp:2943 取 `allBlobs(false)` 但未使用；`filter(…, 0)` 第四参 invert 以 int 传 bool。
17. svCode1D.h:39 `bool m_nImageMorph` 命名与类型不符；52 注释"最小单元尺寸 >1"而缺省值为 1（94）；Code1DResult 构造未初始化 m_typeCode/m_dAngle（118-126）。

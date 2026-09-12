// 20260909 ZJH T2 P1 Task 1：基准系点变换口径判定——下游 ROI 中心必须和 HALCON 变换图元（轮廓/区域）落在同一处。
// 本文件不测 Quartz 的业务逻辑，测的是「用哪一套坐标口径」这个前提，两条判据互为独立佐证：
//   判据 1：单点 XLD 轮廓经 AffineTransContourXld 的落点 == transformBasePoint（叠加轮廓怎么走，ROI 就得怎么走——
//           形状匹配算子叠加实例轮廓的那处 AffineTransContourXld 用的就是同一个 hom_mat_2d，与 base 同源）；
//   判据 2：地面真值——把 base 作用到参考图亮块质心上，必须落到搜索图里**同一个物理特征**的质心。
// 两条判据都特意选了旋转 180°：这是两套口径差得最开的姿态（整整 1 px），纯平移下两者恒等、分辨不出对错。
#include <doctest/doctest.h>
#include "BaseTransform.h"
#include <HalconCpp.h>
#include <cmath>

using namespace quartz::abi;
using namespace HalconCpp;

namespace {
constexpr double kPi = 3.14159265358979323846;
}

TEST_CASE("BaseTransform: 与 AffineTransContourXld 同口径，旋转 180° 时与 AffineTransPoint2d 差 1 px") {
    // 20260909 ZJH 绕 (100,100) 旋转 180°：HALCON 的 hom_mat_2d 用 (Px,Py)=(Row,Col) 喂图像坐标，
    // 旋转心取对称点是为了让 Row/Col 写反也不影响本用例结论——受考验的只有口径，不是坐标序
    HHomMat2D hoRot;
    hoRot.HomMat2dIdentity();
    hoRot = hoRot.HomMat2dRotate(kPi, 100.0, 100.0);

    // 20260909 ZJH 判据 1：拿单点 XLD 当探针。轮廓是 HALCON 自己变换的，落到哪就是「图元口径」的定义，
    // 不靠我推 0.5 px 该加还是该减
    HXLDCont hoProbe;
    hoProbe.GenContourPolygonXld(HTuple(10.0), HTuple(20.0));
    HTuple htRow, htCol;
    hoProbe.AffineTransContourXld(hoRot).GetContourXld(&htRow, &htCol);
    REQUIRE(htRow.Length() == 1);

    const BasePoint pt = transformBasePoint(hoRot, 10.0, 20.0);
    double dColOld = 0.0;
    const double dRowOld = hoRot.AffineTransPoint2d(10.0, 20.0, &dColOld);
    INFO("轮廓落点=(" << htRow[0].D() << "," << htCol[0].D() << ") transformBasePoint=(" << pt.dRow << "," << pt.dCol
         << ") AffineTransPoint2d=(" << dRowOld << "," << dColOld << ")");
    CHECK(pt.dRow == doctest::Approx(htRow[0].D()).epsilon(1e-6));
    CHECK(pt.dCol == doctest::Approx(htCol[0].D()).epsilon(1e-6));
    // 20260909 ZJH 旧口径整整差 1 px：这就是本任务修的东西。这两条同时也证明本用例真能分辨两套口径——
    // 若差值是 0，说明这个姿态下两套口径重合，判据 1 的前两条就成了空断言
    CHECK(std::fabs(dRowOld - pt.dRow) == doctest::Approx(1.0).epsilon(1e-6));
    CHECK(std::fabs(dColOld - pt.dCol) == doctest::Approx(1.0).epsilon(1e-6));

    // 20260909 ZJH 纯平移下两套口径恒等（线性部分是单位阵，±0.5 的来回抵消）：
    // 现有八个算子的用例全是纯平移基准，换口径后它们一条都不该变色——这条钉住这个兼容性
    HHomMat2D hoShift;
    hoShift.HomMat2dIdentity();
    hoShift = hoShift.HomMat2dTranslate(5.0, 7.0);
    const BasePoint ptShift = transformBasePoint(hoShift, 1.0, 2.0);
    CHECK(ptShift.dRow == doctest::Approx(6.0));
    CHECK(ptShift.dCol == doctest::Approx(9.0));
    CHECK(rotationOfBase(hoShift) == doctest::Approx(0.0));
    CHECK(std::fabs(rotationOfBase(hoRot)) == doctest::Approx(kPi).epsilon(1e-6));

    // 20260909 ZJH T2 P1 修复轮 1（M3）：带尺度的基准系也必须同口径。上面两个矩阵都是刚体的，
    // 而 ±0.5 的来回搬运只在**线性部分是单位阵**时才互相抵消，一旦带上缩放，两套口径的差值就不再是
    // 旋转决定的那个常量——所以缩放这一路要单独钉一次，否则将来支持 scaleMode=iso/aniso 的基准系时
    // 这条等价关系是否还成立，没有任何用例说得出来。绕 (100,100) 转 30° 再以同一点为心放大 2 倍
    const double dPhi30 = kPi / 6.0;
    HHomMat2D hoRotScale;
    hoRotScale.HomMat2dIdentity();
    hoRotScale = hoRotScale.HomMat2dRotate(dPhi30, 100.0, 100.0);
    hoRotScale = hoRotScale.HomMat2dScale(2.0, 2.0, 100.0, 100.0);
    HXLDCont hoProbeScale;
    hoProbeScale.GenContourPolygonXld(HTuple(10.0), HTuple(20.0));
    HTuple htRowScale, htColScale;
    hoProbeScale.AffineTransContourXld(hoRotScale).GetContourXld(&htRowScale, &htColScale);
    REQUIRE(htRowScale.Length() == 1);
    const BasePoint ptScale = transformBasePoint(hoRotScale, 10.0, 20.0);
    INFO("带尺度：轮廓落点=(" << htRowScale[0].D() << "," << htColScale[0].D()
         << ") transformBasePoint=(" << ptScale.dRow << "," << ptScale.dCol << ")");
    CHECK(ptScale.dRow == doctest::Approx(htRowScale[0].D()).epsilon(1e-6));
    CHECK(ptScale.dCol == doctest::Approx(htColScale[0].D()).epsilon(1e-6));
    // 20260909 ZJH 旋转分量与缩放无关：HomMat2dToAffinePar 拆出的 Phi 仍应是 30°
    CHECK(rotationOfBase(hoRotScale) == doctest::Approx(dPhi30).epsilon(1e-6));
}

// 20260909 ZJH 判据 2（地面真值形式，裁定 Ruling 3）：断言锚在**图像内容**上，不锚在 HALCON 的报值上。
// 原先这条是拿「hom_mat_2d 变换模型原点 == 结果 row/column」当判据的，实测发现前提就是错的：
// HALCON 报的 row/column 是它自己 hom_mat_2d 的 **point_2d 口径**值（find_shape_model 文档所说的
// 「为构造变换矩阵而略作修改的值」），180° 位姿下与模型原点的**物理落点**差整 1 px——
// 拿它当判据，等于把「HALCON 用哪套口径报数」当成了「哪套口径对」，两回事。
// 这里改成：合成一张参考图，搜索图 = 参考图绕图心转 180°，于是真值映射精确已知（(r,c) → (255−r, 255−c)）；
// 用亮块质心作为「同一个物理特征」的锚点，看 base 把参考图质心送到哪里。落到搜索图质心上的那套口径才是对的
TEST_CASE("BaseTransform: base 把参考图上的点映到当前图的同一物理特征（旋转 180° 地面真值）") {
    // 20260909 ZJH 合成参考图：暗底 + 一个不对称的 L 形亮块。不对称是必须的——旋转对称的图形在 ±180° 上
    // 有两个等价解，角度和原点都不唯一，判据就失去分辨力
    HImage hoRef;
    hoRef.GenImageConst("byte", 256, 256);
    HRegion hoBarV;
    hoBarV.GenRectangle1(60.0, 60.0, 160.0, 90.0);    // 竖杠
    HRegion hoBarH;
    hoBarH.GenRectangle1(130.0, 60.0, 160.0, 180.0);  // 横杠：与竖杠拼成 L
    const HRegion hoPart = hoBarV.Union2(hoBarH);
    hoRef = hoRef.PaintRegion(hoPart, 200.0, "fill");
    // 20260909 ZJH 搜索图 = 参考图绕图心旋转 180°（rotate_image 的角度是「度」，不是弧度）。
    // 256×256 偶数边长绕图心转 180° 是整像素重映射（(r,c)→(255−r,255−c)），没有插值误差污染落点测量
    const HImage hoSearch = hoRef.RotateImage(180.0, "constant");

    // 20260909 ZJH 通用形状模型 API 形态照抄 TestShapeMatchGenericApi.cpp（只读参考）：
    // FindGenericShapeModel 是成员函数、出参是 Hlong* 计数 + HGenericShapeModelResult 句柄，结果按 0 起下标取
    const HRegion hoDomain = hoPart.DilationCircle(6.0);
    HShapeModel model;
    model.CreateGenericShapeModel();
    model.SetGenericShapeModelParam(HTuple("metric"), HTuple("use_polarity"));
    // 20260909 ZJH 角度范围必须在 Train 之前设：默认只覆盖 ±0.39 rad，找不到转了 180° 的实例
    model.SetGenericShapeModelParam(HTuple("angle_start"), HTuple(-kPi));
    model.SetGenericShapeModelParam(HTuple("angle_end"), HTuple(kPi));
    model.TrainGenericShapeModel(hoRef.ReduceDomain(hoDomain));
    model.SetGenericShapeModelParam(HTuple("min_score"), HTuple(0.7));

    // 20260909 ZJH 模型原点在参考图里的位置：照形状匹配算子训练时的定义——取训练域的 area_center，
    // 再加上用户设的原点偏移（本用例没设偏移，取 0）。读那个文件的定义，不改它
    double dRefRow = 0.0, dRefCol = 0.0;
    REQUIRE(hoDomain.AreaCenter(&dRefRow, &dRefCol) > 0);

    Hlong nCount = 0;
    const HGenericShapeModelResult res = model.FindGenericShapeModel(hoSearch, &nCount);
    REQUIRE(nCount >= 1);
    const HTuple htFirst(static_cast<Hlong>(0));   // 裁定 R7：结果下标 0 起
    const double dAngle = res.GetGenericShapeModelResult(htFirst, "angle")[0].D();
    const HHomMat2D hoHom(res.GetGenericShapeModelResult(htFirst, "hom_mat_2d"));

    // 20260909 ZJH base 的组成与形状匹配算子里发 base 的那处 HomMat2dCompose 完全一致：先把参考图点平移到模型坐标系
    // （原点在 dRefRow/dRefCol），再套 HALCON 的 hom_mat_2d。下游算子收到的就是这个矩阵
    HHomMat2D hoToModel;
    hoToModel.HomMat2dIdentity();
    hoToModel = hoToModel.HomMat2dTranslate(-dRefRow, -dRefCol);
    const HHomMat2D hoBase = hoHom.HomMat2dCompose(hoToModel);

    // 20260909 ZJH 地面真值锚点：两张图里亮块自己的质心。它们是同一个物理特征，
    // 与 HALCON 怎么报数、用哪套口径完全无关
    double dRefCr = 0.0, dRefCc = 0.0, dSchCr = 0.0, dSchCc = 0.0;
    REQUIRE(hoRef.Threshold(100.0, 255.0).AreaCenter(&dRefCr, &dRefCc) > 0);
    REQUIRE(hoSearch.Threshold(100.0, 255.0).AreaCenter(&dSchCr, &dSchCc) > 0);
    // 20260909 ZJH 自证：搜索图质心确实是参考图质心绕图心转 180° 的像。这条不成立说明合成图或
    // rotate_image 的旋转心与我假设的不一样，后面的真值比对就没有意义了，先在这里炸掉
    CHECK(dSchCr == doctest::Approx(255.0 - dRefCr).epsilon(1e-6));
    CHECK(dSchCc == doctest::Approx(255.0 - dRefCc).epsilon(1e-6));

    const BasePoint ptNew = transformBasePoint(hoBase, dRefCr, dRefCc);
    double dOldCol = 0.0;
    const double dOldRow = hoBase.AffineTransPoint2d(dRefCr, dRefCc, &dOldCol);
    // 20260909 ZJH 用绝对偏差比，不用 Approx 的相对 epsilon：质心量级在 130 上下，
    // 相对 1e-2 的容差就有 1.3 px，比要分辨的 1 px 还宽，那样两套口径都能「通过」，白测
    const double dDevNewRow = std::fabs(ptNew.dRow - dSchCr);
    const double dDevNewCol = std::fabs(ptNew.dCol - dSchCc);
    const double dDevOldRow = std::fabs(dOldRow - dSchCr);
    const double dDevOldCol = std::fabs(dOldCol - dSchCc);
    INFO("参考图质心=(" << dRefCr << "," << dRefCc << ") 搜索图质心=(" << dSchCr << "," << dSchCc << ") angle=" << dAngle
         << " 像素口径=(" << ptNew.dRow << "," << ptNew.dCol << ") 偏差=(" << dDevNewRow << "," << dDevNewCol
         << ") point_2d 口径=(" << dOldRow << "," << dOldCol << ") 偏差=(" << dDevOldRow << "," << dDevOldCol << ")");
    CHECK(dDevNewRow <= 0.05);
    CHECK(dDevNewCol <= 0.05);
    // 20260909 ZJH 同判据 1 的自证：旧口径确实偏了约 1 px，本用例才真的在分辨口径而不是恒真
    CHECK(dDevOldRow >= 0.9);
    CHECK(dDevOldRow <= 1.1);
    CHECK(dDevOldCol >= 0.9);
    CHECK(dDevOldCol <= 1.1);
    CHECK(std::fabs(dAngle) == doctest::Approx(kPi).epsilon(0.02));
}

// 20260912 ZJH A1-T4：基准系的**长度**缩放。此前八个带 ROI 的算子只把中心过了基准系、方向角加了基准系旋转，
// 半长/半径原样不动——基准系一旦带尺度（形状匹配 scaleMode=iso/aniso 时 hom_mat_2d 里就有），现场表现是
// 「零件大了一圈，框还是原来那么大」。本用例钉的是两个助手的取值口径，判据全是解析预测值不是实测抄回来的数：
//   · 纯刚体（无尺度）：两个方向都必须精确等于 1，且**与方向角无关**——这条保证既有的纯平移/纯旋转方案
//     一个数都不变（八个算子的既有用例全在这一档上）
//   · 各向同性放大 s：两个方向都等于 s，radiusScale 也等于 s
//   · 各向异性 (sRow, sCol) + ROI 自带方向角：长轴方向的缩放是 |M·u1|，按 u1=(−sinφ, cosφ) 手算，
//     刻意选 φ=30°、sRow=3、sCol=1.5 这组「主轴与 ROI 轴都不对齐」的姿态——若实现偷懒直接取
//     HomMat2dToAffinePar 的 Sx/Sy，这一条就会对不上（那是矩阵主轴的尺度，不是 ROI 两个方向的）
TEST_CASE("BaseTransform A1: 长度缩放助手（刚体恒 1、各向同性、各向异性按方向取）") {
    // ---- ① 刚体：恒 1，且与查询方向无关 ----
    HHomMat2D hoRigid;
    hoRigid.HomMat2dIdentity();
    hoRigid = hoRigid.HomMat2dTranslate(37.0, -12.0);
    hoRigid = hoRigid.HomMat2dRotate(kPi / 5.0, 50.0, 60.0);
    for (double dPhi : {0.0, 0.3, kPi / 4.0, -1.1}) {
        const BaseLengthScale sc = lengthScaleOfBase(hoRigid, dPhi);
        CHECK(sc.dAlongLen1 == doctest::Approx(1.0).epsilon(1e-9));
        CHECK(sc.dAlongLen2 == doctest::Approx(1.0).epsilon(1e-9));
    }
    CHECK(radiusScaleOfBase(hoRigid) == doctest::Approx(1.0).epsilon(1e-9));

    // ---- ② 各向同性放大 2.5 倍（顺带带上旋转，证明尺度与旋转分得开）----
    HHomMat2D hoIso;
    hoIso.HomMat2dIdentity();
    hoIso = hoIso.HomMat2dRotate(kPi / 6.0, 100.0, 100.0);
    hoIso = hoIso.HomMat2dScale(2.5, 2.5, 100.0, 100.0);
    for (double dPhi : {0.0, 0.7, -2.0}) {
        const BaseLengthScale sc = lengthScaleOfBase(hoIso, dPhi);
        CHECK(sc.dAlongLen1 == doctest::Approx(2.5).epsilon(1e-9));
        CHECK(sc.dAlongLen2 == doctest::Approx(2.5).epsilon(1e-9));
    }
    CHECK(radiusScaleOfBase(hoIso) == doctest::Approx(2.5).epsilon(1e-9));
    // 旋转分量不受缩放影响（既有口径，这里顺带复核）
    CHECK(rotationOfBase(hoIso) == doctest::Approx(kPi / 6.0).epsilon(1e-6));

    // ---- ③ 各向异性：行向 3.0、列向 1.5，ROI 自带 30° 方向角 ----
    // HomMat2dScale(Sx, Sy, ...) 的 Sx 作用在 HALCON 内部坐标的第一分量（图像 row），Sy 作用在第二分量（col）。
    // 于是线性部分 M = diag(3.0, 1.5)（作用在 (row, col) 上）。
    // ROI 长轴单位向量 u1 = (−sin30°, cos30°) = (−0.5, 0.866025…)
    //   M·u1 = (3.0×(−0.5), 1.5×0.866025…) = (−1.5, 1.299038…)，模 = hypot(1.5, 1.299038…) = 1.984313…
    // ROI 短轴单位向量 u2 = (cos30°, sin30°) = (0.866025…, 0.5)
    //   M·u2 = (2.598076…, 0.75)，模 = hypot(2.598076…, 0.75) = 2.704163…
    // 两个值明显不等，且都不等于 3.0 或 1.5 中的任何一个——这正是「按 ROI 自己的方向取」与
    // 「直接抄 HomMat2dToAffinePar 的 Sx/Sy」的分水岭
    HHomMat2D hoAniso;
    hoAniso.HomMat2dIdentity();
    hoAniso = hoAniso.HomMat2dScale(3.0, 1.5, 0.0, 0.0);
    const double dPhi30 = kPi / 6.0;
    const double dCos30 = std::cos(dPhi30), dSin30 = std::sin(dPhi30);
    const double dExpect1 = std::hypot(3.0 * (-dSin30), 1.5 * dCos30);
    const double dExpect2 = std::hypot(3.0 * dCos30, 1.5 * dSin30);
    const BaseLengthScale scAniso = lengthScaleOfBase(hoAniso, dPhi30);
    INFO("各向异性 30°：len1=" << scAniso.dAlongLen1 << "（预期 " << dExpect1 << "） len2=" << scAniso.dAlongLen2
         << "（预期 " << dExpect2 << "）");
    CHECK(scAniso.dAlongLen1 == doctest::Approx(dExpect1).epsilon(1e-9));
    CHECK(scAniso.dAlongLen2 == doctest::Approx(dExpect2).epsilon(1e-9));
    // 自证：两个方向的缩放确实不同，且都不等于 3.0/1.5——否则本用例对「按方向取」这件事没有分辨力
    CHECK(std::fabs(scAniso.dAlongLen1 - scAniso.dAlongLen2) > 0.5);
    CHECK(std::fabs(scAniso.dAlongLen1 - 3.0) > 0.5);
    CHECK(std::fabs(scAniso.dAlongLen1 - 1.5) > 0.4);
    // 圆的等效半径缩放取 sqrt(|det M|) = sqrt(3.0×1.5) = 2.1213…（面积守恒），落在两个轴向尺度之间
    CHECK(radiusScaleOfBase(hoAniso) == doctest::Approx(std::sqrt(4.5)).epsilon(1e-9));

    // ---- ④ 轴对齐矩形按 phi=0 查询：长轴沿列、短轴沿行 ----
    // 同一个各向异性矩阵下，u1=(0,1)（沿 col）→ 1.5，u2=(1,0)（沿 row）→ 3.0。
    // 这条钉的是「rect1 折成 rect2 时 Len1 配列差、Len2 配行差」那条既有约定（见各算子 placeRoi 的注释）
    const BaseLengthScale scAxis = lengthScaleOfBase(hoAniso, 0.0);
    CHECK(scAxis.dAlongLen1 == doctest::Approx(1.5).epsilon(1e-9));
    CHECK(scAxis.dAlongLen2 == doctest::Approx(3.0).epsilon(1e-9));
}

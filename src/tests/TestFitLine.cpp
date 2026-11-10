// 20260905 ZJH 拟合直线：上暗下亮的水平阶跃边（行 100）→ 拟合出 row≈100、phi≈0；
// 角度判定；随基准系平移；平坦图拟合失败判 NG；无输入图 BadInput；load(save()) 恒等
// 20260905 ZJH 追加覆盖（继承斑点/浓淡两轮评审定下的标准，brief 给的 Step2 用例未覆盖）：
// ①基准系带旋转的用例（全项目第三条，前两条见 TestBlob.cpp 修复轮 3 / TestGray.cpp）——placeLine()
// 与前两个任务的 placeRoi() 是两份独立代码（本工具 ROI 只有 rect2 一种形状，不复用 C4），这条覆盖不能省；
// ②ROI 出图预检（centerOutsideImage）分支，brief 的 run() 骨架里写了这段但给的用例没测到
// 20260905 ZJH 评审修复轮 1：角度判据从 angleMin/angleMax（线性区间）换成 angleRef/angleTol（参考角+
// 容差，见 FitLineParams.h/FitLineTool.cpp 的 angularDiffDeg），补一条跨归一化环绕点（±90°）的用例——
// 这是修复轮 1 的 Important 项，旧线性判据在环绕点必然留盲区，本文件所有既有 angleMin/angleMax 用法
// 同步改写成等价的 angleRef/angleTol；NG 分支（出图/拟合失败）补齐四端点+length 的 NaN 断言（Minor 项）
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <QVariantMap>
#include <HalconCpp.h>
#include <algorithm>   // 20261012 ZJH Q6-T5：std::clamp
#include <cmath>
#include <vector>      // 20261012 ZJH Q6-T5：合成图的像素缓冲
using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;
namespace {
std::unique_ptr<ITool> loadFitLine(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("FitLine"));
}
// 20260905 ZJH 底 40，从 dEdgeRow 行往下整片涂 220：一条干净的水平阶跃边。
// 拟合结果的行坐标应当就是 dEdgeRow，与量测点数、阈值都无关，判据不含浮点巧合
HImage edgeImage(double dEdgeRow) {
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 40.0);
    HRegion lower; lower.GenRectangle1(dEdgeRow, 0.0, 199.0, 199.0);
    return img.PaintRegion(lower, 220.0, "fill");
}
// 20261012 ZJH Q6-T5：解析生成的水平边——边所在行随列按正弦起伏 e(c) = 100 + A·sin(2πc/λ)。
// 边是 2 px 宽的线性斜坡（关于 e(c) 对称，σ=1 平滑后梯度峰值仍落在 e(c)），上暗 40 下亮 220。
// A = 0 就是一条笔直的亚像素边。返回 200×200 的 byte 图
HImage waveEdgeImage(double dAmp, double dPeriod) {
    constexpr int kW = 200, kH = 200;                     // 图幅
    constexpr double kTwoPi = 6.283185307179586;          // 2π
    std::vector<unsigned char> buf(static_cast<size_t>(kW) * kH);   // 行优先的像素缓冲
    for (int c = 0; c < kW; ++c) {
        const double dEdge = 100.0 + dAmp * std::sin(kTwoPi * c / dPeriod);   // 这一列的边所在行
        for (int r = 0; r < kH; ++r) {
            const double t = std::clamp((r - dEdge) / 2.0 + 0.5, 0.0, 1.0);   // 在斜坡里走到哪了：上 0 下 1
            buf[static_cast<size_t>(r) * kW + c] = static_cast<unsigned char>(std::lround(40.0 + 180.0 * t));
        }
    }
    HImage img; img.GenImage1("byte", kW, kH, buf.data());   // 拷贝缓冲
    return img;
}
}
TEST_CASE("拟合直线: 水平边行坐标与角度、参考角+容差判定、随基准系平移、基准系旋转、跨环绕点判定、拟合失败判 NG、无输入图 BadInput、load(save()) 恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadFitLine(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "FitLine");
    CHECK(pTool->category() == "测量");
    ParamSet ps;
    // 20260905 ZJH ROI 骑在边上：中心行 100 就是边所在行，phi=0 让长轴沿列方向铺开 ±60 列，
    // 垂直搜索半宽 20 行足够跨过阶跃
    ps.set("lineRoi", QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 60.0}, {"len2", 20.0}});
    ps.set("angleRef", 0.0); ps.set("angleTol", 1.0);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;
    table.setImage("图像源", "image", edgeImage(100.0));
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "拟合线";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("拟合线.row1")[0].toDouble() == doctest::Approx(100.0).epsilon(0.02));
    CHECK(table.scalar("拟合线.row2")[0].toDouble() == doctest::Approx(100.0).epsilon(0.02));
    CHECK(table.scalar("拟合线.phi")[0].toDouble() == doctest::Approx(0.0).scale(1.0));
    CHECK(table.scalar("拟合线.length")[0].toDouble() > 100.0);
    CHECK(table.scalar("拟合线.ok")[0].toBool());
    const QVector<CheckItem> items = checkItemsFromList(table.scalar("拟合线.items"));
    // 20260913 ZJH M6b / A-18：多了「直线度」一行。它**恒定挂出来**（不判时上限显示"不限"），
    // 不做成"设了才有"——检查项的行数在配方之间保持稳定，操作员与看板才不会因为换配方就少一行
    REQUIRE(items.size() == 2);
    CHECK(items[0].strName == "角度");
    CHECK(items[1].strName == "直线度");
    CHECK(items[1].bOk);                                       // 缺省不判 ⇒ 恒放行
    CHECK(CheckItem::unlimited(items[1].dMax));
    // 合成的是一条笔直的边，直线度应当只剩亚像素级的抖动
    const double dStraightness = table.scalar("拟合线.straightness")[0].toDouble();   // 20261103 ZJH 先拷出来：INFO 是惰性的，下面同一张表还要重跑多次（含 ROI 出图、空图、BadInput），再有断言失败时会回头读重跑后的表（缺键就是空表取 [0]、Debug 断言弹框挂住整个进程）
    INFO("直线度 " << dStraightness << " px");
    CHECK(table.scalar("拟合线.straightness")[0].toDouble() < 1.0);
    const QVector<OverlayItem> ov = overlaysFromList(table.scalar("拟合线.overlay"));
    REQUIRE(ov.size() >= 2);                                   // 拟合线段 + 量测点折线
    // 20260905 ZJH 参考角挪到 45°、容差 10°：水平边的 0° 与 45° 相差 45°，远超容差，判不合格
    ps.set("angleRef", 45.0); ps.set("angleTol", 10.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar("拟合线.ok")[0].toBool());
    // 20260905 ZJH 基准系平移 (+30,0)：边挪到行 130，ROI 跟着走，仍应拟合到边上
    ps.set("angleRef", 0.0); ps.set("angleTol", 1.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    table.setImage("图像源", "image", edgeImage(130.0));
    ctx.hoBase.HomMat2dIdentity();
    ctx.hoBase = ctx.hoBase.HomMat2dTranslate(30.0, 0.0);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("拟合线.row1")[0].toDouble() == doctest::Approx(130.0).epsilon(0.02));
    CHECK(table.scalar("拟合线.ok")[0].toBool());
    // 20260905 ZJH ROI 被推出图外：业务 NG（状态仍 Ok）、数值 NaN、ROI 框照画——brief 的 run() 骨架里
    // 显式要求了 centerOutsideImage 出图预检（与斑点/浓淡同款 C3 helper），但 brief 给的 Step2 用例
    // 没有覆盖这条分支，照 TestBlob.cpp/TestGray.cpp 同款用法补上，不能让这段代码零覆盖
    ctx.hoBase.HomMat2dIdentity();
    ctx.hoBase = ctx.hoBase.HomMat2dTranslate(9000.0, 9000.0);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    // 20260905 ZJH 评审修复轮 1（Minor）：Global Constraint 8「拟合失败时四个端点、phi、length 全 NaN」
    // 原来只验了 phi 一项（六分之一），照约束把四端点+length 一起补上
    CHECK(std::isnan(table.scalar("拟合线.phi")[0].toDouble()));
    CHECK(std::isnan(table.scalar("拟合线.row1")[0].toDouble()));
    CHECK(std::isnan(table.scalar("拟合线.col1")[0].toDouble()));
    CHECK(std::isnan(table.scalar("拟合线.row2")[0].toDouble()));
    CHECK(std::isnan(table.scalar("拟合线.col2")[0].toDouble()));
    CHECK(std::isnan(table.scalar("拟合线.length")[0].toDouble()));
    CHECK_FALSE(table.scalar("拟合线.ok")[0].toBool());
    CHECK(overlaysFromList(table.scalar("拟合线.overlay")).size() >= 1);
    // 20260905 ZJH 平坦图无边可拟合：端点与角度全 NaN、不通过、状态仍是 Ok（业务 NG 不是设备故障）
    HImage flat; flat.GenImageConst("byte", 200, 200);
    table.setImage("图像源", "image", flat);
    ctx.hoBase.HomMat2dIdentity();
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    // 20260905 ZJH 评审修复轮 1（Minor）：同上，四端点+length 一起补
    CHECK(std::isnan(table.scalar("拟合线.phi")[0].toDouble()));
    CHECK(std::isnan(table.scalar("拟合线.row1")[0].toDouble()));
    CHECK(std::isnan(table.scalar("拟合线.col1")[0].toDouble()));
    CHECK(std::isnan(table.scalar("拟合线.row2")[0].toDouble()));
    CHECK(std::isnan(table.scalar("拟合线.col2")[0].toDouble()));
    CHECK(std::isnan(table.scalar("拟合线.length")[0].toDouble()));
    CHECK_FALSE(table.scalar("拟合线.ok")[0].toBool());
    // 20260905 ZJH 无输入图：BadInput 且 strError 指名缺哪个键
    ResultTable empty;
    RunContext rc2; rc2.pTable = &empty;
    ToolContext ctx2(rc2); ctx2.strNode = "拟合线";
    CHECK(pTool->run(ctx2) == ToolStatus::BadInput);
    CHECK(ctx2.strError.contains("图像源.image"));
    // 20260905 ZJH 基准系带旋转（全项目第三条）：placeLine() 里 p.dPhi = roi.dPhi + rotationOf(hoBase)
    // 的符号专门守住（该函数现名 abi::rotationOfBase）。判据是解析预测值，不是抄的实测值——推导：
    // ① ROI 中心 (100,100) 取作旋转轴心。20260909 ZJH T2 P1 修复轮 1：算子现在走 abi::transformBasePoint
    //    （像素口径，映射是 M·(p+0.5)−0.5），旋转轴心**不再**是严格不动点，30° 时中心挪约 0.37 px；
    //    但这条用例判的是角度，0.37 px 相对搜索半宽 len2=20 可忽略，物理边缘仍稳稳落在搜索带内。
    //    nominal roi.dPhi=0，故 p.dPhi 理论上精确等于 abi::rotationOfBase(hoRot)。
    // ② 物理边缘不用平移/旋转现成图片来凑，而是直接用 HRegion::GenRectangle2(centerRow,centerCol,
    //    dTheta,300,300) 在图像坐标系里画一个方向角为 dTheta、近边恰好经过 (100,100) 的超大半平面矩形：
    //    中心沿垂直方向 (cosθ,sinθ) 偏移半宽 300，近边 = 中心 − 300·(cosθ,sinθ) = (100,100)；
    //    远边 600 开外，切向半长 300 覆盖 200×200 图像的全部范围。
    //    这里的 (cosθ,sinθ) 是与 FitLineTool.cpp 里 dAx=Len1·cosφ, dAy=−Len1·sinφ 代数一致推出的
    //    垂直单位向量（见任务报告推导），不是另起炉灶的假设。
    // ③ gen_rectangle2 的 Phi 与 hom_mat2d_rotate 的 Phi 用的是同一套 HALCON 全局坐标约定（官方文档
    //    《2D Transformations》: row 对应内部坐标系的 x、column 对应 y，两个算子都按这套约定定义旋转
    //    方向），所以只要 ROI 真的对准了这条物理边缘（即 placeLine() 符号正确），拟合出的 phi 就该
    //    精确等于 dTheta——不依赖猜 HomMat2dRotate 内部符号，只依赖 HALCON 内部自洽这一基本事实。
    // ④ FitLineTool.cpp 内 atan2(-(dR2-dR1), dC2-dC1) 对由 p.dPhi 生成的两个端点（dRowBegin/dColBegin/
    //    dRowEnd/dColEnd）回代，代数化简后精确等于 p.dPhi（dR2-dR1=-2·Len1·sinφ, dC2-dC1=2·Len1·cosφ，
    //    atan2(2·Len1·sinφ, 2·Len1·cosφ)=φ），所以拟合出的 phi 应精确等于 dTheta（度），不是近似套用。
    // 符号写反时（roi.dPhi − abi::rotationOfBase(hoBase)）：ROI 方向偏离物理边缘方向 2×dTheta=60°，
    // len1=60 处垂直偏差 ≈60·sin60°≈51.96 px，远超搜索半宽 len2=20，绝大多数量测点找不到边——RED 见任务报告
    const double dTheta = std::acos(-1.0) / 6.0;   // 30°，非对称角度，与斑点/浓淡两条旋转用例同一约定
    HHomMat2D hoRot; hoRot.HomMat2dIdentity();
    hoRot = hoRot.HomMat2dRotate(dTheta, 100.0, 100.0);
    const double dThetaDeg = dTheta * 180.0 / std::acos(-1.0);
    const double dHalfC = 300.0;
    const double dCenterRow = 100.0 + dHalfC * std::cos(dTheta);
    const double dCenterCol = 100.0 + dHalfC * std::sin(dTheta);
    HImage imgRot; imgRot.GenImageConst("byte", 200, 200); imgRot = imgRot.ScaleImage(0.0, 40.0);
    HRegion halfPlane; halfPlane.GenRectangle2(dCenterRow, dCenterCol, dTheta, 300.0, dHalfC);
    table.setImage("图像源", "image", imgRot.PaintRegion(halfPlane, 220.0, "fill"));
    ps.set("lineRoi", QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 60.0}, {"len2", 20.0}});
    // 20260905 ZJH ref=dThetaDeg,tol=10 与旧版 [dThetaDeg-10,dThetaDeg+10] 等价——原窗口本就对称，直译过来
    ps.set("angleRef", dThetaDeg); ps.set("angleTol", 10.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ctx.hoBase = hoRot;
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("拟合线.phi")[0].toDouble() == doctest::Approx(dThetaDeg).epsilon(0.02));
    CHECK(table.scalar("拟合线.length")[0].toDouble() > 100.0);
    CHECK(table.scalar("拟合线.ok")[0].toBool());
    // 20260905 ZJH 评审修复轮 1（Important）——跨环绕点用例：既有旋转用例只跑过 0° 与 30°，恰好离
    // phi 归一化的环绕点（±90°）最远，测不出线性区间在环绕点留的盲区。这里把物理边缘的方向角设到
    // dThetaWrap=95°：FitLineTool.cpp 内 atan2 拟合出的原始角度就是 95°（同上面 30° 用例的代数推导，
    // atan2 对由 p.dPhi=95° 生成的端点回代精确还原 95°），随后 `if (dPhiDeg>90) dPhiDeg-=180` 把它
    // 折成 -85°——这正是评审指出的场景的放大版（90.3°→-89.7° 那种折算方向，用 95°→-85° 复现同一种病理，
    // 折算幅度更大更抗噪）。第一次实现用 90.3°（只比 90° 多 0.3°）时，180×0.3°/π≈0.63px 的横向像素位移
    // 在 200×200 图上被光栅化直接吃掉——实测拟合出 phi=90.0（不是预期的 90.3° 折算值），证明 0.3° 级别
    // 的偏转在这个分辨率下不可分辨；换成 95°（横向位移 ≈120·sin5°≈10.5px，远超光栅化噪声）后能稳定拟合出
    // 非平凡角度，见下方 GREEN 验证。参考角设 angleRef=90（真实垂直方向），折叠后的 -85° 与 90° 的
    // 模 180° 角差 = 180-|(-85)-90|=180-175=5°，容差 10° 宽松纳入，但仍能与旧版线性 inRange(dPhiDeg,85,95)
    // 的必然失败（-85 不在 [85,95] 里）区分开——RED 见下方验证
    const double dThetaWrap = 95.0 * std::acos(-1.0) / 180.0;   // 95°（弧度）
    HHomMat2D hoRotWrap; hoRotWrap.HomMat2dIdentity();
    hoRotWrap = hoRotWrap.HomMat2dRotate(dThetaWrap, 100.0, 100.0);
    const double dCenterRowWrap = 100.0 + dHalfC * std::cos(dThetaWrap);
    const double dCenterColWrap = 100.0 + dHalfC * std::sin(dThetaWrap);
    HImage imgWrap; imgWrap.GenImageConst("byte", 200, 200); imgWrap = imgWrap.ScaleImage(0.0, 40.0);
    HRegion halfPlaneWrap; halfPlaneWrap.GenRectangle2(dCenterRowWrap, dCenterColWrap, dThetaWrap, 300.0, dHalfC);
    table.setImage("图像源", "image", imgWrap.PaintRegion(halfPlaneWrap, 220.0, "fill"));
    ps.set("angleRef", 90.0); ps.set("angleTol", 10.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ctx.hoBase = hoRotWrap;
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    // 20260905 ZJH 95° 折成 -85°：解析预测值，见上方推导，不是抄的实测数
    CHECK(table.scalar("拟合线.phi")[0].toDouble() == doctest::Approx(-85.0).epsilon(0.02));
    CHECK(table.scalar("拟合线.ok")[0].toBool());   // 关键断言：跨环绕点仍应判合格，旧版线性判据在这里会失败
    // 20260905 ZJH 评审修复轮 2：angleTol 哨兵值回归——FlowEngine::instantiate() 先对刚组装的 ParamSet
    // 跑一次 validate()（angleTol 键缺省，原样填入哨兵 1e9，不裁剪，走 ParamSet::validate 的缺省分支），
    // 随后 applyParams()→fromSet() 内部又跑第二次 validate()（此时键已存在，若 varMax<1e9 会被钳到
    // varMax）——两级 validate 级联，任何「varDefault 与 varMax 不相等」的哨兵参数都会在这条路径上被
    // 静默改写成 varMax 而不是哨兵，界面就会把「不限」显示成一个看似真实的具体限值，持久化快照（1e9）
    // 与运行期生效值（90）也会不一致。这里直接模拟第一级 validate() 之后的状态（angleTol 键已存在、
    // 值是未裁剪的 1e9）喂给 applyParams()，验证第二级 validate() 不会把它钳掉——items[0].dMax
    // 读回来仍应满足 CheckItem::unlimited（不是被静默改写成 90）
    ctx.hoBase.HomMat2dIdentity();
    table.setImage("图像源", "image", edgeImage(100.0));
    ps.set("lineRoi", QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 60.0}, {"len2", 20.0}});
    ps.set("angleRef", 0.0); ps.set("angleTol", 1e9);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    const QVector<CheckItem> itemsSentinel = checkItemsFromList(table.scalar("拟合线.items"));
    REQUIRE(itemsSentinel.size() == 2);   // 20260913 ZJH A-18：角度 + 直线度
    CHECK(CheckItem::unlimited(itemsSentinel[0].dMax));
    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create("FitLine");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
}
// 20260910 ZJH T2 P1 Task4：sigma/distanceThreshold/randSeed 缺省值、applyParams 生效、
// sigma>0.5×半长校验拒绝、固定 randSeed 两次 run() 逐位可复现、JSON 往返。
// 本算子「半长」不是 measureWidth——FitLineTool.cpp 的 AddMetrologyObjectLineMeasure 调用里
// MeasureLength1（真正与 Sigma 的 0.5× 约束挂钩的那个位置参数）传的是 lineRoi.len2（垂直搜索半宽），
// measureWidth 传的是 MeasureLength2（沿线切向半宽，与 Sigma 约束无关）；已用 HALCON 官方文档核实
// （add_metrology_object_line_measure.html："perpendicular and tangential to the line are set in
// MeasureLength1 and MeasureLength2"），校验必须对齐真正喂给 HALCON 的那个键，不能套字面上更像
// "半长"的 measureWidth
TEST_CASE("拟合直线 P1: sigma/distanceThreshold/randSeed 缺省与生效、sigma 校验、同 seed 逐位可复现、往返") {
    ToolRegistry registry; std::unique_ptr<ITool> pTool = loadFitLine(registry); REQUIRE(pTool);
    const QVector<ParamSpec>& specs = pTool->paramSpecs();
    auto find = [&](const char* k) { for (const ParamSpec& s : specs) if (s.strKey == QLatin1String(k)) return &s; return static_cast<const ParamSpec*>(nullptr); };
    REQUIRE(find("sigma")); CHECK(find("sigma")->varDefault.toDouble() == doctest::Approx(1.0));
    REQUIRE(find("distanceThreshold")); CHECK(find("distanceThreshold")->varDefault.toDouble() == doctest::Approx(3.5));
    REQUIRE(find("randSeed")); CHECK(find("randSeed")->varDefault.toInt() == 42);
    ParamSet ps;
    // 20260910 ZJH ROI 与本文件第一条用例同一取值：中心骑在边行 100 上，len2=20 是下面 sigma 校验
    // 用例里"半长 20"的真正出处
    ps.set("lineRoi", QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 60.0}, {"len2", 20.0}});
    ps.set("angleRef", 0.0); ps.set("angleTol", 1.0);
    ps.set("sigma", 2.0); ps.set("distanceThreshold", 2.0); ps.set("randSeed", 7);
    QString strErr; REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table; table.setImage("图像源", "image", edgeImage(100.0));
    RunContext rc; rc.pTable = &table; ToolContext ctx(rc); ctx.strNode = "拟合线";
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    const double dR1 = table.scalar("拟合线.row1")[0].toDouble(), dC1 = table.scalar("拟合线.col1")[0].toDouble();
    REQUIRE(!std::isnan(dR1));   // 20260910 ZJH 复现性断言的前提是真拟合成功：NaN==NaN 恒假
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("拟合线.row1")[0].toDouble() == dR1); CHECK(table.scalar("拟合线.col1")[0].toDouble() == dC1);   // 固定 seed：逐位一致
    // 20260910 ZJH sigma 必须落在 spec 范围 [0.4,20] 内才有意义（同 TestFindCircle.cpp 的同款用例注释）：
    // 15 在范围内不会被 ParamSet::validate 的通用钳制改写，且 15 > 0.5×20=10，干净触发半长校验
    ps.set("sigma", 15.0);
    CHECK_FALSE(pTool->applyParams(ps, &strErr)); CHECK(strErr.contains("sigma"));
    ps.set("sigma", 2.0); REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o; pTool->save(o); CHECK(o.value("randSeed").toInt() == 7); CHECK(o.value("distanceThreshold").toDouble() == doctest::Approx(2.0));
    std::unique_ptr<ITool> pOther = registry.create("FitLine"); pOther->load(o); QJsonObject o2; pOther->save(o2); CHECK(o2 == o);
}

// 20260922 ZJH **幅值曲线输出**（用户 09-22：「找线工具要像康耐视基恩士一样显示找线的曲线图」）。
// 这一条真跑算子，验的是数据本身对不对——界面那一半（ProfileChart 叠画）是 QWidget，测不了，
// 但只要数据的形状与口径钉住了，那边就只是照着画。
TEST_CASE("拟合直线 09-22: 幅值曲线——缺省不输出，打开后 N 条等长剖面 + 边候选按剖面下标") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadFitLine(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("lineRoi", QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 60.0}, {"len2", 20.0}});
    ps.set("angleRef", 0.0); ps.set("angleTol", 1.0);

    SUBCASE("缺省不输出——产线上没人看这张图，而它是与一次量测同量级的开销") {
        QString strErr;
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable table;
        table.setImage("图像源", "image", edgeImage(100.0));
        RunContext rc; rc.pTable = &table;
        ToolContext ctx(rc); ctx.strNode = "拟合线";
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("拟合线.profile").isEmpty());
        CHECK(table.scalar("拟合线.edgePos").isEmpty());
    }

    SUBCASE("打开后：N 条等长剖面，条数 = 量测点数") {
        const int kMeasures = 12;   // 用 12 而不是缺省 30，跑得快一点，判据一样硬
        ps.set("outputProfile", true);
        ps.set("numMeasures", kMeasures);
        QString strErr;
        REQUIRE(pTool->applyParams(ps, &strErr));
        ResultTable table;
        table.setImage("图像源", "image", edgeImage(100.0));
        RunContext rc; rc.pTable = &table;
        ToolContext ctx(rc); ctx.strNode = "拟合线";
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);

        const QVariantList lstProfile = table.scalar("拟合线.profile");
        const QVariantList lstLen     = table.scalar("拟合线.profileLen");
        REQUIRE(!lstProfile.isEmpty());
        REQUIRE(!lstLen.isEmpty());
        const int nLen = lstLen.first().toInt();
        CHECK(nLen > 1);                               // 一个点画不成曲线
        // ① **必须整除**——界面靠这一条把扁平数组切开叠画；除不尽那边会整个退化成一条，
        //    用户就看不到"哪几个量测点没测到边"了，而那正是他要这张图的目的
        CHECK(lstProfile.size() % nLen == 0);
        // ② 条数 = 量测点数（每个量测区一条）
        CHECK(lstProfile.size() / nLen == kMeasures);

        // ③ 剖面确实横跨那条阶跃边：这张图是底 40 / 上 220，所以一条穿过边的剖面
        //    最小值应当贴近 40、最大值贴近 220。不验具体形状，只验"它真的采到了图像"
        double dMin = 1e9, dMax = -1e9;
        for (int i = 0; i < nLen; ++i) {
            const double v = lstProfile.at(i).toDouble();
            dMin = std::min(dMin, v); dMax = std::max(dMax, v);
        }
        CHECK(dMin < 80.0);
        CHECK(dMax > 180.0);

        // ④ 边候选的位置是**剖面下标**，与曲线共用一根 x 轴——
        //    口径一分岔，界面就会把阈值线、曲线、候选点画在对不齐的三套坐标上
        const QVariantList lstPos = table.scalar("拟合线.edgePos");
        const QVariantList lstAmp = table.scalar("拟合线.edgeAmp");
        REQUIRE(!lstPos.isEmpty());
        CHECK(lstPos.size() == lstAmp.size());
        for (const QVariant& v : lstPos) {
            CHECK(v.toDouble() >= -0.5);
            CHECK(v.toDouble() <= nLen - 0.5);
        }
    }
}

// 20260922 ZJH **用户实机复现**：勾了「输出幅值曲线」、试跑成功，但图没出来（用户 09-22「还是没有」）。
// 用他那份方案 `aa_corner.json` 里 `上边` 节点的**精确几何**复现：
//   图 5472×3648（实测他那张 bmp）、lineRoi{row:898, col:4700, phi:0, len1:500, len2:150}、numMeasures 60。
// 量测框跨列 4195..5205、行 748..1048，都在图内，理论上不该有一个框建不起来。
TEST_CASE("拟合直线 09-22 复现: 用户那份 上边 的几何必须真的吐出曲线") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadFitLine(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("lineRoi", QVariantMap{{"row", 898.0}, {"col", 4700.0}, {"phi", 0.0},
                                  {"len1", 500.0}, {"len2", 150.0}});
    ps.set("numMeasures", 60);
    ps.set("measureWidth", 5.0);
    ps.set("threshold", 40.0);
    ps.set("outputProfile", true);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());

    // 5472×3648，行 898 处一条水平阶跃边（上暗下亮），与他那张图的上边同一形态
    HImage img; img.GenImageConst("byte", 5472, 3648); img = img.ScaleImage(0.0, 40.0);
    HRegion lower; lower.GenRectangle1(898.0, 0.0, 3647.0, 5471.0);
    img = img.PaintRegion(lower, 220.0, "fill");

    ResultTable table;
    table.setImage("图像源", "image", img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "上边";
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);

    const QVariantList lstProfile = table.scalar("上边.profile");
    const QVariantList lstLen     = table.scalar("上边.profileLen");
    // ① 这一条就是用户报的现象：空表 ⇒ 界面 hide ⇒ 「还是没有」
    CHECK_MESSAGE(!lstProfile.isEmpty(), "profile 为空——界面会把整张图藏起来，正是用户报的现象");
    REQUIRE(!lstLen.isEmpty());
    const int nLen = lstLen.first().toInt();
    CHECK(nLen > 1);
    CHECK(lstProfile.size() % nLen == 0);
    // ② 60 个量测点应当**全部**建得起来（框都在图内）。少于一半说明几何算错了
    CHECK(lstProfile.size() / nLen > 30);
}

// 20260922 ZJH **参数往返**：specs() 里声明的每个键都必须能 save→load 原样回来。
// 由来：今天加 `outputProfile` 时只改了 specs() 与 fromSet()，**漏了 toJson()**——
// 界面上勾得上、当场也生效，一存盘再打开就没了。这种"加新键漏一处"靠人记不住，
// 所以这条用例**遍历 specs()**逐个键比对，将来再加键也自动被覆盖。
TEST_CASE("拟合直线 09-22: 每个声明过的参数键都必须能存盘再读回来") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadFitLine(registry);
    REQUIRE(pTool);
    const QVector<ParamSpec> vecSpecs = pTool->paramSpecs();
    REQUIRE(!vecSpecs.isEmpty());

    // 造一份"每个键都不等于缺省"的参数：与缺省相同的话，即使 toJson 漏写，
    // 读回来也会因为 validate 填缺省而"碰巧相等"，用例就照不出问题
    ParamSet ps;
    ps.set("lineRoi", QVariantMap{{"row", 111.0}, {"col", 222.0}, {"phi", 0.25},
                                  {"len1", 77.0}, {"len2", 33.0}});
    ps.set("measureWidth", 9.0);
    ps.set("numMeasures", 17);
    ps.set("threshold", 55.0);
    ps.set("minScore", 0.77);
    ps.set("angleRef", 12.0);
    ps.set("angleTol", 3.5);
    ps.set("sigma", 2.5);
    ps.set("distanceThreshold", 4.5);
    ps.set("randSeed", 7);
    ps.set("straightnessMax", 88.0);
    ps.set("outputProfile", true);          // ← 今天漏掉的那个
    ps.set("imageFrom", QStringLiteral("甲.image"));
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());

    // save → 新实例 load → 逐键比对
    QJsonObject saved;
    pTool->save(saved);
    std::unique_ptr<ITool> pBack = registry.create(QStringLiteral("FitLine"));
    REQUIRE(pBack);
    pBack->load(saved);
    QJsonObject again;
    pBack->save(again);

    for (const ParamSpec& spec : vecSpecs) {
        if (spec.type == ParamType::Button) continue;   // 按钮不是值，不落盘
        CAPTURE(spec.strKey.toStdString());
        // ① 键必须出现在存盘结果里——漏写 toJson 的表现就是这一条红
        CHECK_MESSAGE(saved.contains(spec.strKey),
                      "这个键声明过却没被 toJson 写出去：存盘再打开就会丢");
        // ② 存两次的值必须一致（第一次存 → 读回 → 再存）
        CHECK(saved.value(spec.strKey) == again.value(spec.strKey));
    }
    // ③ 单独把今天那个键钉死：true 必须能活着回来，不能被读成 false
    CHECK(saved.value(QStringLiteral("outputProfile")).toBool() == true);
    CHECK(again.value(QStringLiteral("outputProfile")).toBool() == true);
}

// 20260923 ZJH **把一条写在注释里的"假设"验掉**。
// 09-22 做幅值曲线时，量测区中心是我按文档「centers lie on the line」推的：
// 沿 ROI 线段均布、含两端（i/(N-1)）。文档没给分布公式，所以那时只能标成假设。
//
// 现在用 HALCON **实际用的**那批量测区来核：get_metrology_object_measures 的返回值
// 就是每个量测区的边界 XLD（拟合直线那边一直把它丢掉了）。取每个区的最小外接矩形中心，
// 与我算的中心逐个比——差多少，一次量清楚。
TEST_CASE("拟合直线 09-23: 量测区中心的分布假设，用 HALCON 实际用的那批来核") {
    // 与 aa_corner 的「上边」同一套几何，只是图小一点跑得快
    const double dRow = 100.0, dCol = 300.0, dPhi = 0.0, dLen1 = 200.0, dLen2 = 40.0;
    const int nMeas = 8;

    HMetrologyModel model;
    model.CreateMetrologyModel();
    model.SetMetrologyModelImageSize(600, 200);
    // 端点与 FitLineTool::run 里逐字同一套算法（placeLine 之后那两行）
    const double dAx = dLen1 * std::cos(dPhi), dAy = -dLen1 * std::sin(dPhi);
    const double dRowBegin = dRow - dAy, dColBegin = dCol - dAx;
    const double dRowEnd   = dRow + dAy, dColEnd   = dCol + dAx;

    HTuple htNames, htValues;
    htNames.Append("num_measures");  htValues.Append(static_cast<Hlong>(nMeas));
    const Hlong nIndex = model.AddMetrologyObjectLineMeasure(dRowBegin, dColBegin, dRowEnd, dColEnd,
                                                            dLen2, 5.0, 1.0, 20.0, htNames, htValues);
    model.ApplyMetrologyModel(edgeImage(100.0).ZoomImageSize(600, 200, "constant"));

    HTuple htMRow, htMCol;
    const HXLDCont xldRegions = model.GetMetrologyObjectMeasures(nIndex, "all", &htMRow, &htMCol);
    HTuple htR, htC, htP, htL1, htL2;
    xldRegions.SmallestRectangle2Xld(&htR, &htC, &htP, &htL1, &htL2);

    // ① HALCON 给的量测区个数应当就是 num_measures
    CAPTURE(htR.Length());
    REQUIRE(htR.Length() == nMeas);

    // ② 逐个比中心：我算的 = 沿线段均布含两端
    // 20260923 ZJH **内缩一个切向半宽**：第一版按"端到端均布"算，实测最大差 5.0 px，
    // 而 measureWidth 正好也是 5.0——不是巧合。HALCON 把首末两个量测区的中心
    // 各自从线段端点内缩一个切向半宽，这样量测区整体不越出线段。
    // 下面用内缩之后的公式重算，差值应当掉到亚像素
    constexpr double kMeasureWidth = 5.0;
    const double dSegLen = std::hypot(dRowEnd - dRowBegin, dColEnd - dColBegin);
    const double dShrink = (dSegLen > 2.0 * kMeasureWidth) ? (kMeasureWidth / dSegLen) : 0.0;
    double dMaxDiff = 0.0;
    for (int i = 0; i < nMeas; ++i) {
        const double tRaw = static_cast<double>(i) / (nMeas - 1);
        const double t = dShrink + tRaw * (1.0 - 2.0 * dShrink);
        const double dMineRow = dRowBegin + (dRowEnd - dRowBegin) * t;
        const double dMineCol = dColBegin + (dColEnd - dColBegin) * t;
        // HALCON 那批的顺序未必与我的一致，取**最近的那个**比——
        // 我们验的是"这批中心的集合对不对"，不是顺序
        double dBest = 1e9;
        for (int k = 0; k < nMeas; ++k) {
            const double d = std::hypot(htR[k].D() - dMineRow, htC[k].D() - dMineCol);
            dBest = std::min(dBest, d);
        }
        dMaxDiff = std::max(dMaxDiff, dBest);
    }
    CAPTURE(dMaxDiff);
    // ③ **判据**：每个中心都要能在 HALCON 那批里找到一个几乎重合的。
    //    1 px 是留给 XLD 边界离散化的余量（外接矩形的中心本来就有亚像素抖动）。
    //    这条一旦红，说明"均布含两端"这个假设不成立，曲线图上每条剖面的位置会整体偏移——
    //    那时要改成从这里拿到的真实中心去建量测框
    CHECK_MESSAGE(dMaxDiff < 1.0, "量测区中心的分布假设与 HALCON 实际用的不一致");
}
// 20261012 ZJH Q6-T5 精度体检第 3 步（特征鲁棒性）读的就是这个 rms：内点到拟合线的法向残差均方根。
// 三张解析合成图，各有理论值：笔直边 ≈ 0；边按正弦起伏 A 时，拟合线取走均值与斜率，余下的就是正弦本身，均方根 = A/√2；
// 再在笔直边上挖一道远超 distanceThreshold 的缺口——那几点是外点，必须不进 rms
TEST_CASE("Q6-T5 FitLine rms: straight edge ~0, sine edge ~A/sqrt2, outliers excluded") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadFitLine(registry);
    REQUIRE(pTool);
    // rms 是声明过的输出字段（单位 px）——节点设置窗口、引用拾取器都只认声明过的字段
    bool bDeclared = false;
    for (const FieldDesc& f : pTool->outputFields()) {
        if (f.strName == QLatin1String("rms")) { bDeclared = true; CHECK(f.strUnit == QLatin1String("px")); CHECK(f.nType == QMetaType::Double); }
    }
    CHECK(bDeclared);
    ParamSet ps;
    ps.set("lineRoi", QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 60.0}, {"len2", 20.0}});
    // 切向半宽取下限 1：量测框沿线只平均 3 列左右，周期 40 的正弦几乎不被抹平，理论值才好比
    ps.set("measureWidth", 1.0);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "拟合线";
    auto rmsOf = [&](const HImage& img) {
        table.setImage("图像源", "image", img);
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        const QVariantList lst = table.scalar("拟合线.rms");
        REQUIRE(lst.size() == 1);   // 先判长度再取：Debug 版 Qt 越界会弹模态框把进程挂住
        return lst[0].toDouble();
    };
    // ① 笔直的亚像素边：只剩斜坡采样的抖动
    const double dFlat = rmsOf(waveEdgeImage(0.0, 40.0));
    INFO("straight rms " << dFlat);
    CHECK(dFlat < 0.05);
    // ② 正弦起伏 A=1、周期 40：理论 1/√2 ≈ 0.707
    const double dWave = rmsOf(waveEdgeImage(1.0, 40.0));
    INFO("sine rms " << dWave);
    // 明确上下界，不用 Approx(...).epsilon：doctest 的容差是 ε×(1+较大值)，值在 0.7 附近时实际放宽到约 ±0.26，
    // 「漏开方给方差」的 0.465 也能混过去（变异实测）。实测 0.682
    CHECK(dWave > 0.60);
    CHECK(dWave < 0.80);
    // ③ 外点：笔直边上 95–105 列挖一道缺口，边在那几列落到 110 行（偏 10 px，远超 distanceThreshold 3.5）
    HImage hoNotch = waveEdgeImage(0.0, 40.0);
    HRegion notch; notch.GenRectangle1(95.0, 95.0, 109.0, 105.0);
    hoNotch = hoNotch.PaintRegion(notch, 40.0, "fill");
    const double dNotch = rmsOf(hoNotch);
    // 缺口确实被量到了：叠加层的量测点折线画的是全部检出点（含外点），里面有点落在缺口底
    bool bSawNotch = false;
    for (const OverlayItem& it : overlaysFromList(table.scalar("拟合线.overlay"))) {
        if (it.kind != OverlayKind::Polyline || it.pts.size() <= 2) continue;   // 两点的是拟合线段本身
        for (const QPointF& p : it.pts) if (p.y() > 105.0) bSawNotch = true;
    }
    CHECK(bSawNotch);
    INFO("notch rms " << dNotch);
    CHECK(dNotch < 0.05);   // 缺口那几点是外点，不进 rms
}

// 20261029 ZJH 全仓审核 A5「违反模块规定」第 1 条（README 新增算子清单第 12 条，先红后绿）：每轮开头先把声明的输出清成缺省。
// 拟合直线开头原先不清 profile / profileLen / edgePos / edgeAmp——这四项只在「输出幅值曲线」打开时写，关掉之后单跑
// （沿用上一轮的结果表）仍挂着上一轮的剖面，节点设置窗口照样画出一张已经不存在的曲线
TEST_CASE("拟合直线 A5-规定1: 关掉「输出幅值曲线」后单跑，不留上一轮的剖面与边候选") {
    ToolRegistry registry;                                                     // 20261029 ZJH 本用例独占的注册表
    std::unique_ptr<ITool> pTool = loadFitLine(registry);                      // 20261029 ZJH 被测实例
    REQUIRE(pTool);
    ParamSet ps;                                                               // 20261029 ZJH 与幅值曲线用例同一条线
    ps.set("lineRoi", QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 60.0}, {"len2", 20.0}});
    ps.set("angleRef", 0.0); ps.set("angleTol", 1.0);
    ps.set("outputProfile", true);                                             // 20261029 ZJH 第一轮打开幅值曲线
    ps.set("numMeasures", 12);                                                 // 20261029 ZJH 少几条，跑得快
    QString strErr;                                                            // 20261029 ZJH applyParams 的拒绝原因
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table;                                                         // 20261029 ZJH 两轮共用一张表（单跑沿用旧表）
    table.setImage("图像源", "image", edgeImage(100.0));
    RunContext rc; rc.pTable = &table;                                         // 20261029 ZJH 运行上下文
    ToolContext ctx(rc); ctx.strNode = "拟合线";                               // 20261029 ZJH 节点名
    // 20261029 ZJH 第一轮：四项都写出来了（前提）
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    REQUIRE_FALSE(table.scalar("拟合线.profile").isEmpty());
    REQUIRE_FALSE(table.scalar("拟合线.profileLen").isEmpty());
    REQUIRE_FALSE(table.scalar("拟合线.edgePos").isEmpty());
    REQUIRE_FALSE(table.scalar("拟合线.edgeAmp").isEmpty());
    // 20261029 ZJH 第二轮：关掉幅值曲线再跑
    ps.set("outputProfile", false);                                            // 20261029 ZJH 关
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    // 20261029 ZJH 关键判据：四项都回到缺省的空表（不是上一轮的剖面）
    for (const char* szKey : {"profile", "profileLen", "edgePos", "edgeAmp"}) {
        const std::string strKey(szKey);                                       // 20261029 ZJH doctest 把 const char* 打成地址，转 string 再报
        CAPTURE(strKey);
        CHECK(table.scalar(QStringLiteral("拟合线.") + QLatin1String(szKey)).isEmpty());   // 20261029 ZJH 空表
    }
    // 20261029 ZJH 早退路径同样清：再打开、跑一轮写出来，然后让它早退（没有输入图 ⇒ BadInput）
    ps.set("outputProfile", true);                                             // 20261029 ZJH 再打开
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    REQUIRE_FALSE(table.scalar("拟合线.profile").isEmpty());                  // 20261029 ZJH 前提：又写出来了
    ps.set("imageFrom", QStringLiteral("没有.image"));                         // 20261029 ZJH 表里没有这个键
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::BadInput);
    CHECK(table.scalar("拟合线.profile").isEmpty());                           // 20261029 ZJH 早退也不留剖面
    CHECK(table.scalar("拟合线.edgePos").isEmpty());                           // 20261029 ZJH 也不留边候选
}

// 20261110 ZJH 用户 11-10「找到的线要能选择显示拟合点，显示直线还是线段」：两项只改叠加怎么画，结果字段不变
TEST_CASE("FitLine display 11-10: fit points drawn as crosses (can be turned off); the line is drawn as a segment or extended to the image border") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadFitLine(registry);
    REQUIRE(pTool);
    // 20261110 ZJH 跑一次，交回叠加与两端点
    const auto fnRun = [&pTool](const ParamSet& psExtra, QVector<OverlayItem>* pOv, double* pC1, double* pC2) {
        ParamSet ps = psExtra;
        ps.set("lineRoi", QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 60.0}, {"len2", 20.0}});
        QString strErr;
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        ResultTable table;
        table.setImage("图像源", "image", edgeImage(100.0));
        RunContext rc; rc.pTable = &table;
        ToolContext ctx(rc); ctx.strNode = "拟合线";
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        *pOv = overlaysFromList(table.scalar(QStringLiteral("拟合线.") + QLatin1String(kFieldOverlay)));
        *pC1 = table.scalar("拟合线.col1").value(0).toDouble();
        *pC2 = table.scalar("拟合线.col2").value(0).toDouble();
    };
    // 20261110 ZJH 数：两点的折线（拟合线）、五点的折线（一个量测点一个叉）、框
    const auto fnCount = [](const QVector<OverlayItem>& ov, int nPts) {
        int n = 0;
        for (const OverlayItem& it : ov) n += it.kind == OverlayKind::Polyline && it.pts.size() == nPts ? 1 : 0;
        return n;
    };
    QVector<OverlayItem> ov;
    double dC1 = 0.0, dC2 = 0.0;
    // ① 缺省：画点（每个量测点一个叉，缺省 30 个量测区、干净的边全量到）、画线段（两端点就是结果字段）
    fnRun(ParamSet(), &ov, &dC1, &dC2);
    CHECK(fnCount(ov, 5) >= 20);
    REQUIRE(fnCount(ov, 2) == 1);
    for (const OverlayItem& it : ov) {
        if (it.kind != OverlayKind::Polyline || it.pts.size() != 2) continue;
        CHECK(std::min(it.pts[0].x(), it.pts[1].x()) == doctest::Approx(std::min(dC1, dC2)).epsilon(1e-9));
        CHECK(std::max(it.pts[0].x(), it.pts[1].x()) == doctest::Approx(std::max(dC1, dC2)).epsilon(1e-9));
        CHECK(it.color == OverlayColor::Ok);   // 20261110 ZJH 叉是五点折线：不会被当成拟合线上色；拟合线照旧按判定上色
    }
    const double dSegC1 = dC1, dSegC2 = dC2;
    // ② 关掉点：一个叉都不画，线照画
    ParamSet psNo; psNo.set("showPoints", false);
    fnRun(psNo, &ov, &dC1, &dC2);
    CHECK(fnCount(ov, 5) == 0);
    CHECK(fnCount(ov, 2) == 1);
    // ③ 画成直线：两端到图框（200 宽：列 0 与 199），结果字段还是那两个端点
    ParamSet psLine; psLine.set("lineDisplay", QStringLiteral("line"));
    fnRun(psLine, &ov, &dC1, &dC2);
    CHECK(dC1 == doctest::Approx(dSegC1).epsilon(1e-9));
    CHECK(dC2 == doctest::Approx(dSegC2).epsilon(1e-9));
    REQUIRE(fnCount(ov, 2) == 1);
    for (const OverlayItem& it : ov) {
        if (it.kind != OverlayKind::Polyline || it.pts.size() != 2) continue;
        CHECK(std::min(it.pts[0].x(), it.pts[1].x()) == doctest::Approx(0.0).epsilon(1e-9));
        CHECK(std::max(it.pts[0].x(), it.pts[1].x()) == doctest::Approx(199.0).epsilon(1e-9));
        CHECK(std::abs(it.pts[0].y() - 100.0) < 1.0);
        CHECK(std::abs(it.pts[1].y() - 100.0) < 1.0);
    }
}

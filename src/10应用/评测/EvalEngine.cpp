// 20260907 ZJH SM Task 11：两条评测引擎的实现——ClassicEngine 只调 HALCON classic 形状模型 API（不碰任何 Quartz 插件），
// GenericEngine 包一层真插件（quartz::abi::ITool，实际类型是 ShapeMatchTool），两者对 EvalRunner 呈现同一个 IEvalEngine 形状
#include "EvalEngine.h"
#include "EvalSynth.h"       // 20260907 ZJH kPi：角度制→弧度制换算，与 Task 10 的合成样本共用同一个常量
#include "BaseTransform.h"   // 20261029 ZJH 全仓审核 P3a：通用引擎把节点的实际像素位置换回位姿口径（transformBasePoint）
#include "Frame.h"
#include "ITool.h"
#include "ParamSet.h"
#include "ResultTable.h"
#include "RunContext.h"
#include "ToolContext.h"
#include "ToolRegistry.h"
#include <QVariantMap>
#include <QtGlobal>   // 20260908 ZJH 收尾波 C4：qBound——经典引擎的数值键钳制

namespace quartz::app::eval {

namespace {

// 20260907 ZJH 经典引擎：只用 HALCON classic 形状模型 API（HShapeModel 的 CreateXxx/FindXxx），不依赖 Quartz 的
// 插件体系、不产出 clutterScore（classic Find*ShapeModel 家族没有这个输出）——EvalHit::dClutter 保持缺省 NaN
class ClassicEngine final : public IEvalEngine {
public:
    QString name() const override { return QStringLiteral("classic"); }  // 20261031 ZJH 引擎名，写进报表的引擎列
    // 20261031 ZJH 经典引擎建模：先读参数，再按缩放模式选一条 Create 建形状模型
    bool train(const HalconCpp::HImage& ref, const EvalCase& c, const QString&, QString* pErr) override {
        // 20260908 ZJH 收尾波 C4：读参数/校验/钳制挪到 try 之外——它只读一个 QVariantMap、不碰任何 HALCON 算子，
        // 抛不出 HException；放外面「键值非法」这类失败才能带着自己的中文文案直接返回，而不是被下面 catch 里的
        // 「训练失败（<参考图>）：<HALCON 报文>」包一层，把「配置写错了」说成「HALCON 建模失败」
        if (!readParams(c.params, pErr)) return false;
        // 20261031 ZJH HALCON 算子出错时转成错误原因返回
        try {
            // 20260907 ZJH 训练域 = ROI 矩形，评测不用掩模（掩模是 ShapeMatchTool 的通用引擎特性，经典引擎没有这个概念）
            HalconCpp::HRegion roi; roi.GenRectangle1(c.dR1, c.dC1, c.dR2, c.dC2);
            const HalconCpp::HImage tmpl = ref.ReduceDomain(roi);  // 20261031 ZJH 只保留 ROI 内的参考图作为模板
            // 20260907 ZJH numLevels/contrast <= 0 时用 HALCON 的 "auto" 自动挡；>0 时转 Hlong 显式指定
            const HalconCpp::HTuple htLevels   = m_nNumLevels > 0 ? HalconCpp::HTuple(static_cast<Hlong>(m_nNumLevels)) : HalconCpp::HTuple("auto");
            // 20261031 ZJH 对比度同理，0 或负数走自动
            const HalconCpp::HTuple htContrast = m_nContrast   > 0 ? HalconCpp::HTuple(static_cast<Hlong>(m_nContrast))  : HalconCpp::HTuple("auto");
            // 20260908 ZJH 终审 I1：minContrast 与 numLevels/contrast 同款「0 = auto」口径——>0 传 Hlong 显式值，
            // 否则回落 "auto"（与算子侧 ShapeMatchTool.cpp 的 autoOr 同一口径，两条引擎才拿到同一个有效值）
            const HalconCpp::HTuple htMinContrast = m_nMinContrast > 0 ? HalconCpp::HTuple(static_cast<Hlong>(m_nMinContrast)) : HalconCpp::HTuple("auto");
            // 20260908 ZJH HALCON 偏差（HShapeModel.h 确认）：三条 Create* 的**全 HTuple 重载**（CreateAnisoShapeModel:354 /
            // CreateScaledShapeModel:368 / CreateShapeModel:382）里 Metric 槽位的形参类型是 `const HString&`，**不是** `const HTuple&`
            // （同一重载里 NumLevels/AngleStep/Optimization/Contrast/MinContrast 才是 HTuple）——所以极性只能按 const char* /
            // HString 传，不能像 minContrast 那样包成 HTuple，否则会掉进另一条全标量重载或直接编译不过
            const QByteArray baMetric = m_strMetric.toUtf8();   // 20260908 ZJH 具名局部：const char* 要在整条 Create 调用期间有效，不能用临时 QByteArray 的 constData()
            // 20260907 ZJH 三条 Create* 分支的实参顺序均已逐参数核对 HShapeModel.h:354-392（CreateAnisoShapeModel/
            // CreateScaledShapeModel/CreateShapeModel 各自的 (Template,NumLevels,AngleStart,AngleExtent,AngleStep,
            // Scale...,Optimization,Metric,Contrast,MinContrast) 重载），与简报给出的调用逐参数一致，无偏差
            // 20260908 ZJH 终审 I1：Metric / MinContrast 两个槽位原先写死 "use_polarity" / "auto"，而经典 API 本来就
            // 支持这两个参数——不传等于让基线少吃两个通用引擎会吃的键，crosses 那类「靠 ignore_local_polarity +
            // 低 min_contrast 才找得到」的用例会把「参数不对等」误记成「引擎能力差距」。对比要成立，必须参数对等
            if (m_strScaleMode == QStringLiteral("iso"))
                m_model.CreateScaledShapeModel(tmpl, htLevels, m_dAngleStart, m_dAngleExtent, HalconCpp::HTuple("auto"), m_dIsoMin, m_dIsoMax, HalconCpp::HTuple("auto"), HalconCpp::HTuple("auto"), baMetric.constData(), htContrast, htMinContrast);
            else if (m_strScaleMode == QStringLiteral("aniso"))  // 20261031 ZJH 异向缩放模式
                m_model.CreateAnisoShapeModel(tmpl, htLevels, m_dAngleStart, m_dAngleExtent, HalconCpp::HTuple("auto"), m_dRowMin, m_dRowMax, HalconCpp::HTuple("auto"), m_dColMin, m_dColMax, HalconCpp::HTuple("auto"), HalconCpp::HTuple("auto"), baMetric.constData(), htContrast, htMinContrast);
            else  // 20261031 ZJH 缺省：刚体模式，只有旋转
                m_model.CreateShapeModel(tmpl, htLevels, m_dAngleStart, m_dAngleExtent, HalconCpp::HTuple("auto"), HalconCpp::HTuple("auto"), baMetric.constData(), htContrast, htMinContrast);
            return true;  // 20261031 ZJH 建模成功
        } catch (HalconCpp::HException& e) { if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text()); return false; }  // 20261031 ZJH HALCON 报错转成错误原因，训练失败
    }
    // 20261031 ZJH 经典引擎查找：按缩放模式选一条 Find，取第 0 个实例作为结果
    bool find(const HalconCpp::HImage& img, EvalHit* pHit, QString* pErr) override {
        // 20261031 ZJH HALCON 算子出错时转成错误原因返回
        try {
            HalconCpp::HTuple r, c, a, sr, sc, s;  // 20261031 ZJH 输出：行、列、角度、行缩放、列缩放、分数
            // 20260907 ZJH 三条 Find* 分支的实参顺序均已逐参数核对 HShapeModel.h：FindScaledShapeModel:276、
            // FindAnisoShapeModel:262、FindShapeModel:290（均为 const char* SubPixel / Hlong NumLevels 的重载），
            // 与简报给出的调用逐参数一致，无偏差；NumLevels 传 0 表示全部层级自动
            // 20260908 ZJH 终审 I3：NumMatches 原先硬编码 1，而通用引擎原样下发用例的 numMatches（bga_gap 20 / smd 10 /
            // crosses 5）——一边找 1 个、一边找 5–20 个，耗时列根本不可比。改成与通用同一个值，耗时对比才成立；
            // 三条 Find* 的 NumMatches 形参在**全部**重载里都是 Hlong（HShapeModel.h:256/270/284 与 262/276/290），显式转一次
            const Hlong nMatches = static_cast<Hlong>(m_nNumMatches);
            // 20261031 ZJH 同向缩放模式
            if (m_strScaleMode == QStringLiteral("iso")) {
                // 20261031 ZJH 同向缩放查找，缩放只输出一个值
                m_model.FindScaledShapeModel(img, m_dAngleStart, m_dAngleExtent, m_dIsoMin, m_dIsoMax, m_dMinScore, nMatches, m_dMaxOverlap, m_strSubpixel.toUtf8().constData(), 0, m_dGreediness, &r, &c, &a, &sr, &s);
                sc = sr;   // 20260907 ZJH 各向同性缩放：行列同一个尺度，EvalHit 的 dScaleRow/dScaleCol 都填它
            } else if (m_strScaleMode == QStringLiteral("aniso")) {  // 20261031 ZJH 异向缩放模式
                // 20261031 ZJH 异向缩放查找，行列缩放各自输出
                m_model.FindAnisoShapeModel(img, m_dAngleStart, m_dAngleExtent, m_dRowMin, m_dRowMax, m_dColMin, m_dColMax, m_dMinScore, nMatches, m_dMaxOverlap, m_strSubpixel.toUtf8().constData(), 0, m_dGreediness, &r, &c, &a, &sr, &sc, &s);
            } else {       // 20261031 ZJH 缺省：刚体模式
                // 20261031 ZJH 刚体查找，没有缩放输出
                m_model.FindShapeModel(img, m_dAngleStart, m_dAngleExtent, m_dMinScore, nMatches, m_dMaxOverlap, m_strSubpixel.toUtf8().constData(), 0, m_dGreediness, &r, &c, &a, &s);
                sr = HalconCpp::HTuple(1.0); sc = sr;   // 20260907 ZJH 刚体模式没有缩放输出，固定填 1.0（未缩放）
            }
            EvalHit hit;  // 20261031 ZJH 本次查找结果，double 成员缺省 NaN
            hit.nCount = static_cast<int>(s.Length());   // 20260908 ZJH 终审 I3：NumMatches>1 时这里就是真实实例数（与通用引擎的 count 同口径），不再恒为 0/1
            hit.bFound = hit.nCount > 0;                 // 20261031 ZJH 至少一个实例才算找到
            // 20260907 ZJH 未命中时 EvalHit 的 double 成员保持构造时的 NaN 缺省，不去动它们——命中数为 0 时
            // r[0]/c[0] 等下标访问会抛异常，这条 if 同时也是防越界访问的必要条件，不是可有可无的优化
            // 20260908 ZJH 终审 I3 / 收尾波 C4（措辞订正）：多实例时位置/角度/分数一律**取第 0 个实例**作为最高分
            // 实例，与通用引擎 sortBy 缺省 "score" 时 vec.front() 的口径一致（误差统计只比最佳匹配）。
            // 原注释写的是「HALCON 的 Find*ShapeModel 按分数降序返回」——实测两条引擎的分数列确实逐行对得上
            // （见 docs/验收记录-SM.md §5.4 的 crosses/smd 分数核对），但 find_shape_model 家族的文档**并不保证**
            // 返回顺序，不该把「实测一致」写成「文档保证」。若将来发现两侧对不上，这里改成自己扫一遍 s 取 Score
            // 最大的那个下标，而不是继续假定顺序
            if (hit.bFound) { hit.dRow = r[0].D(); hit.dCol = c[0].D(); hit.dAngleDeg = a[0].D() * 180.0 / kPi; hit.dScaleRow = sr[0].D(); hit.dScaleCol = sc[0].D(); hit.dScore = s[0].D(); }
            *pHit = hit;  // 20261031 ZJH 结果交回调用方
            return true;  // 20261031 ZJH 查找跑通（找没找到看 bFound）
        } catch (HalconCpp::HException& e) { if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text()); return false; }  // 20261031 ZJH HALCON 报错转成错误原因，查找出错
    }
private:
    // 20260907 ZJH 键缺省表（EvalEngine.h 头注释同一份契约）：经典 API 没有的键（如通用引擎的 clutterFile/maskFile）
    // 原样忽略——c.params 是给两条引擎共用的同一份 QVariantMap，键名交集之外的键各自只认自己认识的那部分
    // 20260908 ZJH 收尾波 C4：通用引擎那一侧的 c.params 会先过 abi::ParamSet::validate——按 ShapeMatchParams::specs()
    // 的 varMin/varMax 钳制数值、按 lstEnumValue 拒绝非法枚举；经典引擎原先直接吃原值。同一份 c.params 于是可能
    // 让两条引擎拿到**不同的有效值**（配置里写 minScore: 1.5，通用被钳到 1.0、经典原样下发多半直接抛异常），
    // 对比表上的差异就不再是引擎差异。这里补齐同一套口径：数值键按与通用侧 varMin/varMax **相同的数值**钳制，
    // 枚举键（polarity）按同一份取值集拒绝并点名键——返回 false 让 train() 报错，而不是悄悄换一个值继续跑
    bool readParams(const QVariantMap& p, QString* pErr) {
        // 20260908 ZJH 与通用侧 dbl("minScore", …, 0.5, 0.1, 1.0) 的 varMin/varMax 钳制对等
        m_dMinScore = qBound(0.1, p.value(QStringLiteral("minScore"), 0.5).toDouble(), 1.0);
        // 20260907 ZJH 配置里的角度是度数（与通用引擎 ShapeMatchParams 的 angleStart/angleExtent 单位一致，
        // 两条引擎读同一份 params 才有意义）；经典 classic API 的 Create/FindShapeModel 家族全部要弧度，这里转一次
        const double dAngleStartDeg  = p.value(QStringLiteral("angleStart"), -180.0).toDouble();
        const double dAngleExtentDeg = p.value(QStringLiteral("angleExtent"), 360.0).toDouble();  // 20261031 ZJH 角度范围（度），缺省 360 即整圈
        m_dAngleStart  = dAngleStartDeg * kPi / 180.0;  // 20261031 ZJH 起始角转弧度
        m_dAngleExtent = dAngleExtentDeg * kPi / 180.0;  // 20261031 ZJH 角度范围转弧度
        m_nNumLevels  = p.value(QStringLiteral("numLevels"), 0).toInt();  // 20261031 ZJH 金字塔层数，0 = 自动
        m_nContrast   = p.value(QStringLiteral("contrast"), 0).toInt();   // 20261031 ZJH 对比度，0 = 自动
        // 20260908 ZJH 与通用侧 dbl("greediness", …, 0.9, 0.0, 1.0) 的 varMin/varMax 钳制对等
        m_dGreediness = qBound(0.0, p.value(QStringLiteral("greediness"), 0.9).toDouble(), 1.0);
        // 20261031 ZJH 亚像素精度模式，缺省最小二乘高精度
        m_strSubpixel = p.value(QStringLiteral("subpixel"), QStringLiteral("least_squares_high")).toString();
        // 20260908 ZJH 与通用侧 dbl("maxOverlap", …, 0.5, 0.0, 1.0) 的 varMin/varMax 钳制对等
        m_dMaxOverlap = qBound(0.0, p.value(QStringLiteral("maxOverlap"), 0.5).toDouble(), 1.0);
        // 20261031 ZJH 缩放模式：none 刚体、iso 同向、aniso 异向
        m_strScaleMode = p.value(QStringLiteral("scaleMode"), QStringLiteral("none")).toString();
        m_dIsoMin = p.value(QStringLiteral("isoScaleMin"), 0.9).toDouble();  // 20261031 ZJH 同向缩放下限
        m_dIsoMax = p.value(QStringLiteral("isoScaleMax"), 1.1).toDouble();  // 20261031 ZJH 同向缩放上限
        m_dRowMin = p.value(QStringLiteral("scaleRowMin"), 0.9).toDouble();  // 20261031 ZJH 行向缩放下限
        m_dRowMax = p.value(QStringLiteral("scaleRowMax"), 1.1).toDouble();  // 20261031 ZJH 行向缩放上限
        m_dColMin = p.value(QStringLiteral("scaleColMin"), 0.9).toDouble();  // 20261031 ZJH 列向缩放下限
        m_dColMax = p.value(QStringLiteral("scaleColMax"), 1.1).toDouble();  // 20261031 ZJH 列向缩放上限
        // 20260908 ZJH 终审 I1：polarity / minContrast 两个键经典 API 本来就有对应槽位（Create* 的 Metric / MinContrast），
        // 缺省值与算子侧 ShapeMatchParams 的缺省保持一致（polarity=use_polarity、minContrast=0 即 'auto'），
        // 这样「配置没写这两个键」时两条引擎的有效值仍然相同，不会因为补读而改变既有用例的基线
        m_strMetric     = p.value(QStringLiteral("polarity"), QStringLiteral("use_polarity")).toString();
        // 20260908 ZJH 收尾波 C4：polarity 是枚举键，取值集与通用侧 ShapeMatchParams::specs() 里 po.lstEnumValue
        // 逐字相同。非法值不钳制、直接拒绝并点名键——钳成缺省值会让「配置写错了」表现成「基线莫名其妙地差」，
        // 而 HALCON 那边只会抛一句看不出是哪个键的报文（Metric 槽位只认这三个字符串）
        if (m_strMetric != QStringLiteral("use_polarity") && m_strMetric != QStringLiteral("ignore_global_polarity") && m_strMetric != QStringLiteral("ignore_local_polarity")) {
            // 20261031 ZJH 报出非法的极性取值
            if (pErr) *pErr = QStringLiteral("params.polarity 取值非法：%1（只接受 use_polarity / ignore_global_polarity / ignore_local_polarity）").arg(m_strMetric);
            return false;  // 20261031 ZJH 参数非法，训练失败
        }
        m_nMinContrast  = p.value(QStringLiteral("minContrast"), 0).toInt();  // 20261031 ZJH 最小对比度，0 = 自动
        // 20260908 ZJH 终审 I3：numMatches 缺省 1（与 ShapeMatchParams::numMatches 的缺省一致）——配置不写时行为与本波之前逐字相同
        // 20260908 ZJH 收尾波 C4：与通用侧 integer("numMatches", …, 1, 1, 100) 的 varMin/varMax 钳制对等。
        // 下界尤其重要：HALCON 的 NumMatches=0 表示「返回**全部**实例」，而通用侧的 validate 会把 0 钳成 1，
        // 一份写着 numMatches: 0 的配置会让经典找全部、通用只找 1 个，`count` 列与耗时列全都不可比
        m_nNumMatches   = qBound(1, p.value(QStringLiteral("numMatches"), 1).toInt(), 100);
        return true;  // 20261031 ZJH 参数读取成功
    }
    HalconCpp::HShapeModel m_model;  // 20261031 ZJH 训练得到的形状模型，查找时复用
    // 20261031 ZJH 建模与查找参数：分数下限、角度范围、重叠、贪婪度、各向缩放范围
    double  m_dMinScore = 0.5, m_dAngleStart = -kPi, m_dAngleExtent = 2 * kPi, m_dMaxOverlap = 0.5, m_dGreediness = 0.9,
            m_dIsoMin = 0.9, m_dIsoMax = 1.1, m_dRowMin = 0.9, m_dRowMax = 1.1, m_dColMin = 0.9, m_dColMax = 1.1;
    int     m_nNumLevels = 0, m_nContrast = 0;  // 20261031 ZJH 金字塔层数与对比度，0 = 自动
    int     m_nMinContrast = 0;   // 20260908 ZJH 0 = 'auto'（HALCON 自动估计最小对比度），>0 = 显式阈值
    int     m_nNumMatches = 1;    // 20260908 ZJH 一次 find 要找几个实例；与通用引擎的 numMatches 同键同义（0 = 全部）
    // 20261031 ZJH 亚像素模式与缩放模式
    QString m_strSubpixel = QStringLiteral("least_squares_high"), m_strScaleMode = QStringLiteral("none");
    QString m_strMetric = QStringLiteral("use_polarity");   // 20260908 ZJH 极性度量：use_polarity / ignore_global_polarity / ignore_local_polarity
};

// 20260907 ZJH 通用引擎：真跑 Quartz 的 ShapeMatch 插件（abi::ITool），把 EvalCase 的 ROI/参数/杂波圆翻译成
// applyParams 认得的 ParamSet 键，find() 走标准的 ResultTable/RunContext/ToolContext 三件套
class GenericEngine final : public IEvalEngine {
public:
    explicit GenericEngine(std::unique_ptr<quartz::abi::ITool> pTool) : m_pTool(std::move(pTool)) {}  // 20261031 ZJH 接管插件实例的所有权
    QString name() const override { return QStringLiteral("generic"); }  // 20261031 ZJH 引擎名，写进报表的引擎列
    // 20261031 ZJH 通用引擎建模：参考图落盘、参数翻成插件的 ParamSet，再让插件训练
    bool train(const HalconCpp::HImage& ref, const EvalCase& c, const QString& strWorkDir, QString* pErr) override {
        // 20260907 ZJH ShapeMatchTool 的 refImage 只认文件路径（applyParams 内部 ReadImage），评测的参考图是内存里的
        // HImage（合成零件/自然图已读入），先落一份到工作目录再喂给插件
        const QString strRef = strWorkDir + QLatin1Char('/') + c.strName + QStringLiteral(".ref.png");
        // 20261031 ZJH 写参考图可能抛 HALCON 异常
        try {
            ref.WriteImage("png", 0, strRef.toStdString().c_str());  // 20261031 ZJH 参考图写成 PNG 文件
        } catch (HalconCpp::HException& e) { if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text()); return false; }  // 20261031 ZJH 写图失败，训练失败
        quartz::abi::ParamSet ps;  // 20261031 ZJH 交给插件的参数集
        // 20260907 ZJH c.params 原样透传：minScore/angleStart/... 这些查找期/建模期键与 ShapeMatchParams 的键名
        // 一一对应，评测配置文件里怎么写、插件就怎么收，评测侧不做任何改名或换算
        for (auto it = c.params.cbegin(); it != c.params.cend(); ++it) ps.set(it.key(), it.value());
        ps.set(QStringLiteral("refImage"), strRef);   // 20260907 ZJH 绝对路径：PathExpand.h 的 resolveRecipePath 对非相对路径原样放行
        // 20261031 ZJH 模型 ROI：矩形两对角点
        ps.set(QStringLiteral("modelRoi"), QVariantMap{{"r1", c.dR1}, {"c1", c.dC1}, {"r2", c.dR2}, {"c2", c.dC2}});
        // 20261031 ZJH 模型文件落在工作目录，按用例名命名
        ps.set(QStringLiteral("modelFile"), strWorkDir + QLatin1Char('/') + c.strName + QStringLiteral(".gshm"));
        ps.set(QStringLiteral("trainRequest"), 1);   // 20260907 ZJH 每次评测都是全新工具实例，任意非零值即可触发首次训练
        // 20261031 ZJH 配置了杂波圆才生成杂波区域文件
        if (!c.vecClutterCircles.isEmpty()) {
            // 20260907 ZJH 多个杂波圆并成一个区域落一份 .hobj，交给插件的 clutterFile——插件训练期把它当负区域用
            HalconCpp::HRegion clutter; clutter.GenEmptyRegion();
            // 20261031 ZJH 逐个杂波圆并进区域
            for (const QVector<double>& v : c.vecClutterCircles) {
                HalconCpp::HRegion circ; circ.GenCircle(v[0], v[1], v[2]);  // 20261031 ZJH 按行、列、半径生成一个圆
                clutter = clutter.Union2(circ);  // 20261031 ZJH 并进杂波区域
            }
            // 20261031 ZJH 杂波区域文件路径，按用例名命名
            const QString strClutter = strWorkDir + QLatin1Char('/') + c.strName + QStringLiteral(".clutter.hobj");
            // 20261031 ZJH 写区域文件可能抛 HALCON 异常
            try {
                clutter.WriteRegion(strClutter.toStdString().c_str());  // 20261031 ZJH 杂波区域落盘
            } catch (HalconCpp::HException& e) { if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text()); return false; }  // 20261031 ZJH 写区域失败，训练失败
            ps.set(QStringLiteral("clutterFile"), strClutter);          // 20261031 ZJH 把杂波区域文件交给插件
        }
        return m_pTool->applyParams(ps, pErr);   // 20260907 ZJH 训练重活全在这一行里（applyParams 内部同步建模），失败原因原样透传
    }
    // 20261031 ZJH 通用引擎查找：像跑节点一样跑一次插件，从结果表读回结果
    bool find(const HalconCpp::HImage& img, EvalHit* pHit, QString* pErr) override {
        // 20260907 ZJH 标准三件套：结果表 + 帧 + 运行上下文，节点名固定「形状匹配」——与 TestShapeMatch.cpp 的 Rig 同款接线
        quartz::abi::ResultTable table;
        // 20261031 ZJH 把样本图挂到图像源节点的 image 输出上
        table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
        auto pFrame = std::make_shared<quartz::abi::Frame>();  // 20261031 ZJH 新建一帧
        pFrame->hoImage = img;  // 20261031 ZJH 帧里放样本图
        quartz::abi::RunContext rc;  // 20261031 ZJH 本次运行的上下文
        rc.frame = pFrame;           // 20261031 ZJH 关联帧
        rc.pTable = &table;          // 20261031 ZJH 关联结果表，插件把结果写进去
        quartz::abi::ToolContext ctx(rc);  // 20261031 ZJH 节点级上下文
        ctx.strNode = QStringLiteral("形状匹配");  // 20261031 ZJH 节点名，结果表的键以它为前缀
        const quartz::abi::ToolStatus st = m_pTool->run(ctx);  // 20261031 ZJH 跑一次插件
        if (st != quartz::abi::ToolStatus::Ok) { if (pErr) *pErr = ctx.strError; return false; }   // 20260907 ZJH ConfigError/Failed 等一律当 find 出错处理，不静默吞掉
        // 20261031 ZJH 按键名从结果表读一个标量，转成 double
        auto d = [&table](const char* sz) { return table.scalar(QStringLiteral("形状匹配.") + QLatin1String(sz))[0].toDouble(); };
        EvalHit hit;  // 20261031 ZJH 本次查找结果
        // 20261031 ZJH 读是否找到
        hit.bFound = table.scalar(QStringLiteral("形状匹配.found"))[0].toBool();
        // 20261031 ZJH 读实例数
        hit.nCount = table.scalar(QStringLiteral("形状匹配.count"))[0].toInt();
        // 20261031 ZJH 找到才读位置等量，否则保持 NaN
        if (hit.bFound) {
            hit.dRow = d("row"); hit.dCol = d("col"); hit.dAngleDeg = d("angle");  // 20261031 ZJH 位置与角度（插件输出的角度已是度）
            // 20261029 ZJH 全仓审核 P3a：节点发布的 row/col 改成了参考点的**实际像素位置**，而本评测的真值（EvalSynth：原点 + 平移）与
            // 经典引擎（find_shape_model 原值）都是 HALCON 位姿口径，两者差 (A − I)·(0.5, 0.5)（±30° 时最多约 0.37 px）。
            // 换回位姿口径再比，两条引擎才同口径；差值由 base 自己给出：同一个原点按像素口径与按 point_2d 口径的落点之差
            const HalconCpp::HHomMat2D hoBase = table.frameMat(QStringLiteral("形状匹配.base"));   // 20261029 ZJH 第 1 个实例的位姿（含尺度）
            const quartz::abi::BasePoint ptPx = quartz::abi::transformBasePoint(hoBase, 0.0, 0.0);  // 20261029 ZJH 原点：像素口径落点
            double dPtCol = 0.0;                                                                     // 20261029 ZJH 原点：point_2d 口径落点的列
            const double dPtRow = hoBase.AffineTransPoint2d(0.0, 0.0, &dPtCol);                      // 20261029 ZJH 原点：point_2d 口径落点的行
            hit.dRow -= ptPx.dRow - dPtRow;                                                          // 20261029 ZJH 减掉 (A − I)·h 的行分量
            hit.dCol -= ptPx.dCol - dPtCol;                                                          // 20261029 ZJH 减掉 (A − I)·h 的列分量
            // 20261031 ZJH 缩放与分数
            hit.dScaleRow = d("scaleRow"); hit.dScaleCol = d("scaleCol"); hit.dScore = d("score");
            hit.dClutter = d("clutterScore");   // 20260907 ZJH 无杂波场景插件自己吐 NaN，这里原样接住不做二次判断
        }
        *pHit = hit;  // 20261031 ZJH 结果交回调用方
        return true;  // 20261031 ZJH 查找跑通（找没找到看 bFound）
    }
private:
    std::unique_ptr<quartz::abi::ITool> m_pTool;  // 20261031 ZJH 插件实例，本引擎独占
};

}   // namespace

// 20261031 ZJH 引擎工厂：按名字建经典或通用引擎，建不出返回空并写原因
std::unique_ptr<IEvalEngine> makeEngine(const QString& strName, quartz::vision::ToolRegistry& registry, QString* pErr) {
    // 20261031 ZJH 经典引擎不依赖插件，直接建
    if (strName == QStringLiteral("classic")) return std::make_unique<ClassicEngine>();
    // 20261031 ZJH 通用引擎要从注册表建 ShapeMatch 插件
    if (strName == QStringLiteral("generic")) {
        // 20261031 ZJH 从注册表建形状匹配插件实例
        std::unique_ptr<quartz::abi::ITool> pTool = registry.create(QStringLiteral("ShapeMatch"));
        // 20261031 ZJH 插件没扫到：返回空
        if (!pTool) { if (pErr) *pErr = QStringLiteral("插件目录里没有 ShapeMatch 算子"); return nullptr; }
        return std::make_unique<GenericEngine>(std::move(pTool));  // 20261031 ZJH 把插件包成通用引擎
    }
    if (pErr) *pErr = QStringLiteral("未知引擎 %1").arg(strName);      // 20261031 ZJH 其它名字都不认识
    return nullptr;  // 20261031 ZJH 返回空表示建不出
}

}   // namespace quartz::app::eval

// 20260907 ZJH SM Task 11：两条评测引擎的实现——ClassicEngine 只调 HALCON classic 形状模型 API（不碰任何 Quartz 插件），
// GenericEngine 包一层真插件（quartz::abi::ITool，实际类型是 ShapeMatchTool），两者对 EvalRunner 呈现同一个 IEvalEngine 形状
#include "EvalEngine.h"
#include "EvalSynth.h"       // 20260907 ZJH kPi：角度制→弧度制换算，与 Task 10 的合成样本共用同一个常量
#include "Frame.h"
#include "ITool.h"
#include "ParamSet.h"
#include "ResultTable.h"
#include "RunContext.h"
#include "ToolContext.h"
#include "ToolRegistry.h"
#include <QVariantMap>

namespace quartz::app::eval {

namespace {

// 20260907 ZJH 经典引擎：只用 HALCON classic 形状模型 API（HShapeModel 的 CreateXxx/FindXxx），不依赖 Quartz 的
// 插件体系、不产出 clutterScore（classic Find*ShapeModel 家族没有这个输出）——EvalHit::dClutter 保持缺省 NaN
class ClassicEngine final : public IEvalEngine {
public:
    QString name() const override { return QStringLiteral("classic"); }
    bool train(const HalconCpp::HImage& ref, const EvalCase& c, const QString&, QString* pErr) override {
        try {
            readParams(c.params);
            // 20260907 ZJH 训练域 = ROI 矩形，评测不用掩模（掩模是 ShapeMatchTool 的通用引擎特性，经典引擎没有这个概念）
            HalconCpp::HRegion roi; roi.GenRectangle1(c.dR1, c.dC1, c.dR2, c.dC2);
            const HalconCpp::HImage tmpl = ref.ReduceDomain(roi);
            // 20260907 ZJH numLevels/contrast <= 0 时用 HALCON 的 "auto" 自动挡；>0 时转 Hlong 显式指定
            const HalconCpp::HTuple htLevels   = m_nNumLevels > 0 ? HalconCpp::HTuple(static_cast<Hlong>(m_nNumLevels)) : HalconCpp::HTuple("auto");
            const HalconCpp::HTuple htContrast = m_nContrast   > 0 ? HalconCpp::HTuple(static_cast<Hlong>(m_nContrast))  : HalconCpp::HTuple("auto");
            // 20260907 ZJH 三条 Create* 分支的实参顺序均已逐参数核对 HShapeModel.h:354-392（CreateAnisoShapeModel/
            // CreateScaledShapeModel/CreateShapeModel 各自的 (Template,NumLevels,AngleStart,AngleExtent,AngleStep,
            // Scale...,Optimization,Metric,Contrast,MinContrast) 重载），与简报给出的调用逐参数一致，无偏差
            if (m_strScaleMode == QStringLiteral("iso"))
                m_model.CreateScaledShapeModel(tmpl, htLevels, m_dAngleStart, m_dAngleExtent, HalconCpp::HTuple("auto"), m_dIsoMin, m_dIsoMax, HalconCpp::HTuple("auto"), HalconCpp::HTuple("auto"), "use_polarity", htContrast, HalconCpp::HTuple("auto"));
            else if (m_strScaleMode == QStringLiteral("aniso"))
                m_model.CreateAnisoShapeModel(tmpl, htLevels, m_dAngleStart, m_dAngleExtent, HalconCpp::HTuple("auto"), m_dRowMin, m_dRowMax, HalconCpp::HTuple("auto"), m_dColMin, m_dColMax, HalconCpp::HTuple("auto"), HalconCpp::HTuple("auto"), "use_polarity", htContrast, HalconCpp::HTuple("auto"));
            else
                m_model.CreateShapeModel(tmpl, htLevels, m_dAngleStart, m_dAngleExtent, HalconCpp::HTuple("auto"), HalconCpp::HTuple("auto"), "use_polarity", htContrast, HalconCpp::HTuple("auto"));
            return true;
        } catch (HalconCpp::HException& e) { if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text()); return false; }
    }
    bool find(const HalconCpp::HImage& img, EvalHit* pHit, QString* pErr) override {
        try {
            HalconCpp::HTuple r, c, a, sr, sc, s;
            // 20260907 ZJH 三条 Find* 分支的实参顺序均已逐参数核对 HShapeModel.h：FindScaledShapeModel:276、
            // FindAnisoShapeModel:262、FindShapeModel:290（均为 const char* SubPixel / Hlong NumLevels 的重载），
            // 与简报给出的调用逐参数一致，无偏差；NumMatches 固定传 1（评测只要最佳一个匹配），NumLevels 传 0 表示全部层级自动
            if (m_strScaleMode == QStringLiteral("iso")) {
                m_model.FindScaledShapeModel(img, m_dAngleStart, m_dAngleExtent, m_dIsoMin, m_dIsoMax, m_dMinScore, 1, m_dMaxOverlap, m_strSubpixel.toUtf8().constData(), 0, m_dGreediness, &r, &c, &a, &sr, &s);
                sc = sr;   // 20260907 ZJH 各向同性缩放：行列同一个尺度，EvalHit 的 dScaleRow/dScaleCol 都填它
            } else if (m_strScaleMode == QStringLiteral("aniso")) {
                m_model.FindAnisoShapeModel(img, m_dAngleStart, m_dAngleExtent, m_dRowMin, m_dRowMax, m_dColMin, m_dColMax, m_dMinScore, 1, m_dMaxOverlap, m_strSubpixel.toUtf8().constData(), 0, m_dGreediness, &r, &c, &a, &sr, &sc, &s);
            } else {
                m_model.FindShapeModel(img, m_dAngleStart, m_dAngleExtent, m_dMinScore, 1, m_dMaxOverlap, m_strSubpixel.toUtf8().constData(), 0, m_dGreediness, &r, &c, &a, &s);
                sr = HalconCpp::HTuple(1.0); sc = sr;   // 20260907 ZJH 刚体模式没有缩放输出，固定填 1.0（未缩放）
            }
            EvalHit hit;
            hit.nCount = static_cast<int>(s.Length());
            hit.bFound = hit.nCount > 0;
            // 20260907 ZJH 未命中时 EvalHit 的 double 成员保持构造时的 NaN 缺省，不去动它们——命中数为 0 时
            // r[0]/c[0] 等下标访问会抛异常，这条 if 同时也是防越界访问的必要条件，不是可有可无的优化
            if (hit.bFound) { hit.dRow = r[0].D(); hit.dCol = c[0].D(); hit.dAngleDeg = a[0].D() * 180.0 / kPi; hit.dScaleRow = sr[0].D(); hit.dScaleCol = sc[0].D(); hit.dScore = s[0].D(); }
            *pHit = hit;
            return true;
        } catch (HalconCpp::HException& e) { if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text()); return false; }
    }
private:
    // 20260907 ZJH 键缺省表（EvalEngine.h 头注释同一份契约）：经典 API 没有的键（如通用引擎的 clutterFile/maskFile）
    // 原样忽略——c.params 是给两条引擎共用的同一份 QVariantMap，键名交集之外的键各自只认自己认识的那部分
    void readParams(const QVariantMap& p) {
        m_dMinScore = p.value(QStringLiteral("minScore"), 0.5).toDouble();
        // 20260907 ZJH 配置里的角度是度数（与通用引擎 ShapeMatchParams 的 angleStart/angleExtent 单位一致，
        // 两条引擎读同一份 params 才有意义）；经典 classic API 的 Create/FindShapeModel 家族全部要弧度，这里转一次
        const double dAngleStartDeg  = p.value(QStringLiteral("angleStart"), -180.0).toDouble();
        const double dAngleExtentDeg = p.value(QStringLiteral("angleExtent"), 360.0).toDouble();
        m_dAngleStart  = dAngleStartDeg * kPi / 180.0;
        m_dAngleExtent = dAngleExtentDeg * kPi / 180.0;
        m_nNumLevels  = p.value(QStringLiteral("numLevels"), 0).toInt();
        m_nContrast   = p.value(QStringLiteral("contrast"), 0).toInt();
        m_dGreediness = p.value(QStringLiteral("greediness"), 0.9).toDouble();
        m_strSubpixel = p.value(QStringLiteral("subpixel"), QStringLiteral("least_squares_high")).toString();
        m_dMaxOverlap = p.value(QStringLiteral("maxOverlap"), 0.5).toDouble();
        m_strScaleMode = p.value(QStringLiteral("scaleMode"), QStringLiteral("none")).toString();
        m_dIsoMin = p.value(QStringLiteral("isoScaleMin"), 0.9).toDouble();
        m_dIsoMax = p.value(QStringLiteral("isoScaleMax"), 1.1).toDouble();
        m_dRowMin = p.value(QStringLiteral("scaleRowMin"), 0.9).toDouble();
        m_dRowMax = p.value(QStringLiteral("scaleRowMax"), 1.1).toDouble();
        m_dColMin = p.value(QStringLiteral("scaleColMin"), 0.9).toDouble();
        m_dColMax = p.value(QStringLiteral("scaleColMax"), 1.1).toDouble();
    }
    HalconCpp::HShapeModel m_model;
    double  m_dMinScore = 0.5, m_dAngleStart = -kPi, m_dAngleExtent = 2 * kPi, m_dMaxOverlap = 0.5, m_dGreediness = 0.9,
            m_dIsoMin = 0.9, m_dIsoMax = 1.1, m_dRowMin = 0.9, m_dRowMax = 1.1, m_dColMin = 0.9, m_dColMax = 1.1;
    int     m_nNumLevels = 0, m_nContrast = 0;
    QString m_strSubpixel = QStringLiteral("least_squares_high"), m_strScaleMode = QStringLiteral("none");
};

// 20260907 ZJH 通用引擎：真跑 Quartz 的 ShapeMatch 插件（abi::ITool），把 EvalCase 的 ROI/参数/杂波圆翻译成
// applyParams 认得的 ParamSet 键，find() 走标准的 ResultTable/RunContext/ToolContext 三件套
class GenericEngine final : public IEvalEngine {
public:
    explicit GenericEngine(std::unique_ptr<quartz::abi::ITool> pTool) : m_pTool(std::move(pTool)) {}
    QString name() const override { return QStringLiteral("generic"); }
    bool train(const HalconCpp::HImage& ref, const EvalCase& c, const QString& strWorkDir, QString* pErr) override {
        // 20260907 ZJH ShapeMatchTool 的 refImage 只认文件路径（applyParams 内部 ReadImage），评测的参考图是内存里的
        // HImage（合成零件/自然图已读入），先落一份到工作目录再喂给插件
        const QString strRef = strWorkDir + QLatin1Char('/') + c.strName + QStringLiteral(".ref.png");
        try {
            ref.WriteImage("png", 0, strRef.toStdString().c_str());
        } catch (HalconCpp::HException& e) { if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text()); return false; }
        quartz::abi::ParamSet ps;
        // 20260907 ZJH c.params 原样透传：minScore/angleStart/... 这些查找期/建模期键与 ShapeMatchParams 的键名
        // 一一对应，评测配置文件里怎么写、插件就怎么收，评测侧不做任何改名或换算
        for (auto it = c.params.cbegin(); it != c.params.cend(); ++it) ps.set(it.key(), it.value());
        ps.set(QStringLiteral("refImage"), strRef);   // 20260907 ZJH 绝对路径：PathExpand.h 的 resolveRecipePath 对非相对路径原样放行
        ps.set(QStringLiteral("modelRoi"), QVariantMap{{"r1", c.dR1}, {"c1", c.dC1}, {"r2", c.dR2}, {"c2", c.dC2}});
        ps.set(QStringLiteral("modelFile"), strWorkDir + QLatin1Char('/') + c.strName + QStringLiteral(".gshm"));
        ps.set(QStringLiteral("trainRequest"), 1);   // 20260907 ZJH 每次评测都是全新工具实例，任意非零值即可触发首次训练
        if (!c.vecClutterCircles.isEmpty()) {
            // 20260907 ZJH 多个杂波圆并成一个区域落一份 .hobj，交给插件的 clutterFile——插件训练期把它当负区域用
            HalconCpp::HRegion clutter; clutter.GenEmptyRegion();
            for (const QVector<double>& v : c.vecClutterCircles) {
                HalconCpp::HRegion circ; circ.GenCircle(v[0], v[1], v[2]);
                clutter = clutter.Union2(circ);
            }
            const QString strClutter = strWorkDir + QLatin1Char('/') + c.strName + QStringLiteral(".clutter.hobj");
            try {
                clutter.WriteRegion(strClutter.toStdString().c_str());
            } catch (HalconCpp::HException& e) { if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text()); return false; }
            ps.set(QStringLiteral("clutterFile"), strClutter);
        }
        return m_pTool->applyParams(ps, pErr);   // 20260907 ZJH 训练重活全在这一行里（applyParams 内部同步建模），失败原因原样透传
    }
    bool find(const HalconCpp::HImage& img, EvalHit* pHit, QString* pErr) override {
        // 20260907 ZJH 标准三件套：结果表 + 帧 + 运行上下文，节点名固定「形状匹配」——与 TestShapeMatch.cpp 的 Rig 同款接线
        quartz::abi::ResultTable table;
        table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
        auto pFrame = std::make_shared<quartz::abi::Frame>();
        pFrame->hoImage = img;
        quartz::abi::RunContext rc;
        rc.frame = pFrame;
        rc.pTable = &table;
        quartz::abi::ToolContext ctx(rc);
        ctx.strNode = QStringLiteral("形状匹配");
        const quartz::abi::ToolStatus st = m_pTool->run(ctx);
        if (st != quartz::abi::ToolStatus::Ok) { if (pErr) *pErr = ctx.strError; return false; }   // 20260907 ZJH ConfigError/Failed 等一律当 find 出错处理，不静默吞掉
        auto d = [&table](const char* sz) { return table.scalar(QStringLiteral("形状匹配.") + QLatin1String(sz))[0].toDouble(); };
        EvalHit hit;
        hit.bFound = table.scalar(QStringLiteral("形状匹配.found"))[0].toBool();
        hit.nCount = table.scalar(QStringLiteral("形状匹配.count"))[0].toInt();
        if (hit.bFound) {
            hit.dRow = d("row"); hit.dCol = d("col"); hit.dAngleDeg = d("angle");
            hit.dScaleRow = d("scaleRow"); hit.dScaleCol = d("scaleCol"); hit.dScore = d("score");
            hit.dClutter = d("clutterScore");   // 20260907 ZJH 无杂波场景插件自己吐 NaN，这里原样接住不做二次判断
        }
        *pHit = hit;
        return true;
    }
private:
    std::unique_ptr<quartz::abi::ITool> m_pTool;
};

}   // namespace

std::unique_ptr<IEvalEngine> makeEngine(const QString& strName, quartz::vision::ToolRegistry& registry, QString* pErr) {
    if (strName == QStringLiteral("classic")) return std::make_unique<ClassicEngine>();
    if (strName == QStringLiteral("generic")) {
        std::unique_ptr<quartz::abi::ITool> pTool = registry.create(QStringLiteral("ShapeMatch"));
        if (!pTool) { if (pErr) *pErr = QStringLiteral("插件目录里没有 ShapeMatch 算子"); return nullptr; }
        return std::make_unique<GenericEngine>(std::move(pTool));
    }
    if (pErr) *pErr = QStringLiteral("未知引擎 %1").arg(strName);
    return nullptr;
}

}   // namespace quartz::app::eval

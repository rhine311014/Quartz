#include "TemplateArtifacts.h"
#include "ModelBox.h"   // 20261109 ZJH R1：模板窗格画斜的模型框

#include "PathExpand.h"    // 20260909 ZJH abi::resolveRecipePath——方案里的 refImage/modelFile/maskFile 存的是相对 recipes 的路径

#include <QFile>
#include <QImageReader>   // 20260917 ZJH checkReferenceImage：只读图头判图幅
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointF>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
// 20260908 ZJH SM Task 9：与 src/06检测工具/02形状匹配/ShapeMatchTool.cpp 匿名命名空间内的同名函数逐字同一份；
// 算子是运行时加载的 DLL，界面不能链接它，只能各自留一份完全相同的实现——改这两个函数时务必去 ShapeMatchTool.cpp
// 同步改一遍，两处失配会导致检视叠加与运行时叠加各画各的
// 20260909 ZJH U1-e B：这两个函数原在 NodeSetupController.cpp 的匿名命名空间里，随 beginInspect 的读文件段
// 一起搬到这里——现在有「检视」与「模板浏览窗」两个消费者，抽稀逻辑只能有一份
// 20260907 ZJH XLD 轮廓 → 折线图元；超过 500 点按步长抽稀（沿用旧实现）
QVector<abi::OverlayItem> contoursToOverlay(const HalconCpp::HXLDCont& cont, abi::OverlayColor color) {
    QVector<abi::OverlayItem> vec;  // 20261031 ZJH 交回的折线图元表
    const Hlong nObj = cont.CountObj();  // 20261031 ZJH 轮廓条数
    for (Hlong i = 1; i <= nObj; ++i) {  // 20261031 ZJH 逐条轮廓转换，HALCON 对象下标从 1 起
        HalconCpp::HTuple rows, cols;    // 20261031 ZJH 这一条轮廓的行、列坐标
        cont.SelectObj(i).GetContourXld(&rows, &cols);  // 20261031 ZJH 取第 i 条轮廓的全部点
        const Hlong n = rows.Length();                  // 20261031 ZJH 点数
        if (n < 2) continue;             // 20261031 ZJH 不足两点连不成线，跳过
        const Hlong nStep = n > 500 ? n / 500 : 1;      // 20261031 ZJH 抽稀步长：超过 500 点时按步长隔点取
        abi::OverlayItem item; item.kind = abi::OverlayKind::Polyline; item.color = color;  // 20261031 ZJH 新建一条折线图元，颜色由调用方定
        for (Hlong k = 0; k < n; k += nStep) item.pts.push_back(QPointF(cols[k].D(), rows[k].D()));  // 20261031 ZJH 按步长取点，图元的点是（列, 行）即（x, y）
        vec.push_back(item);  // 20261031 ZJH 收进结果
    }
    return vec;               // 20261031 ZJH 交回全部折线
}
// 20260907 ZJH 原点十字：两条 12 px 折线
QVector<abi::OverlayItem> originCross(double dRow, double dCol, abi::OverlayColor color) {
    // 20261031 ZJH 横线：以原点为中心、左右各 6 px
    abi::OverlayItem h; h.kind = abi::OverlayKind::Polyline; h.color = color; h.pts = {QPointF(dCol - 6, dRow), QPointF(dCol + 6, dRow)};
    // 20261031 ZJH 竖线：以原点为中心、上下各 6 px
    abi::OverlayItem v; v.kind = abi::OverlayKind::Polyline; v.color = color; v.pts = {QPointF(dCol, dRow - 6), QPointF(dCol, dRow + 6)};
    return {h, v};  // 20261031 ZJH 交回横竖两条
}
}   // namespace

// 20261031 ZJH 读方案里某工位某节点的一个参数，转成字符串，找不到时交回空串
QString nodeParamOf(const vision::Solution& solution, const QString& strStation, const QString& strNode,
                    const QString& strKey) {
    // 20260908 ZJH 与 trainCurrentNode 读 trainRequest 同一条路径：直接读方案里该节点的参数表，缺省空串——
    // 本函数只读不校验，调用方（找现有区域文件、找参考图）各自决定"读到空串"该怎么办
    if (const vision::StationDef* pStation = solution.station(strStation)) {
        if (const vision::FlowNode* pNode = pStation->flow.node(strNode)) {  // 20261031 ZJH 再找该节点
            return pNode->params.value(strKey).toString();                   // 20261031 ZJH 取这个键的值，缺键时为空串
        }
    }
    return QString();  // 20261031 ZJH 工位或节点不存在：空串
}

// 20261031 ZJH 读节点的参考图（灰度化），失败时写原因并交回假
bool loadNodeRefImage(const vision::Solution& solution, const QString& strStation, const QString& strNode,
                      HalconCpp::HImage* pOut, QString* pErr) {
    // 20260908 ZJH 区域会话必须在已有参考图上画掩模/负区域——没训练过（refImage 从没写过）就没有底图可画，
    // 礼貌拒绝而不是拿一张空图硬开会话。resolveRecipePath 把方案里存的相对路径换成磁盘上的绝对路径
    // （trainCurrentNode 写 refImage 时存的正是相对 recipes 的那种路径）
    const QString strPath = abi::resolveRecipePath(nodeParamOf(solution, strStation, strNode, QStringLiteral("refImage")));
    if (strPath.isEmpty() || !QFile::exists(strPath)) {  // 20261031 ZJH 路径为空或文件不在
        // 20261031 ZJH 写明是哪个路径不在，refImage 为空时单独说
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateArtifacts", "参考图不存在：%1").arg(strPath.isEmpty() ? QCoreApplication::translate("quartz::ui::TemplateArtifacts", "(refImage 为空)") : strPath);
        return false;  // 20261031 ZJH 没有参考图可用
    }
    try {              // 20261031 ZJH HALCON 读图失败会抛异常
        pOut->ReadImage(strPath.toStdString().c_str());  // 20261031 ZJH 按绝对路径读参考图
        // 20260908 ZJH 训练用的参考图统一是灰度（trainCurrentNode 写的是相机原始帧，可能是彩色）；HalconView
        // 的静态图与 setEditRegion 叠加对通道数没有要求，这里转灰度只是让会话底图与训练时实际喂给
        // create_shape_model 的那张图保持同一种表示，不是强制要求
        if (pOut->CountChannels() > 1) *pOut = pOut->Rgb1ToGray();
        return true;  // 20261031 ZJH 读成功
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH HALCON 报错：原样带上它的错误文字
        if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text());  // 20261031 ZJH 有错误输出就写
        return false;  // 20261031 ZJH 读失败
    } catch (...) {    // 20261031 ZJH 其它种类的异常
        // 20260909 ZJH 修复轮 1（M2）：兜底捕获，与本文件头「不抛异常」的承诺对齐（同
        // NodeSetupController::trainCurrentNode 的 HException + (...) 两段式）。调用方多半跑在 Qt 事件循环里，
        // 任何异常穿出去都是未定义行为、通常直接终止进程；不明种类的异常也要有一句人话。
        // 文案点"参考图"而不是"模型资产"：本函数只读参考图这一样东西，调用方还会把它包进「尚未训练（…）」，
        // 说成模型资产会把用户支到错误的文件上去
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateArtifacts", "读参考图失败：未知异常");
        return false;  // 20261031 ZJH 读失败
    }
}

// ============================================================================
// 20260909 ZJH U1-e B（设计 §4.1）：整段逻辑从 NodeSetupController::beginInspect **逐字搬**过来，只把
// "对视图下指令"换成"填进返回值"、把 QMessageBox 换成 strError。判定次序、文案、公式一律不动——
// 「检视」链现在也走这里，任何一处措辞改动都会同时改掉用户已经熟悉的那几句提示。
//
// 20260909 ZJH 与原实现唯一的行为差异（有意，且更安全）：原来 `beginStaticImage(ref)` 排在掩模读取**之前**，
// 掩模读失败要靠 catch 里的 endStaticImage() 把视图收回去；本函数不碰视图，于是全部文件读取都在同一个 try 里
// 一次做完，调用方拿到的要么是"全齐的一份"要么是"一句失败原因"，不存在"视图已经切到静态但资产没读完"的中间态
// ============================================================================

QVector<QVector<abi::OverlayItem>> loadModelContoursByLevel(const QString& strStem, QString* pErr) {
    QVector<QVector<abi::OverlayItem>> vecOut;  // 20261031 ZJH 交回的逐层轮廓表，下标 0 是第 1 层
    if (strStem.isEmpty()) {                    // 20261031 ZJH 没有主干名就没有模型
        // 20261031 ZJH 有错误输出就写「没有模型」
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateArtifacts", "没有模型");
        return vecOut;  // 20261031 ZJH 交回空表
    }
    const QString strModel = strStem + QStringLiteral(".gshm");  // 20261031 ZJH 形状模型文件路径
    if (!QFile::exists(strModel)) {  // 20261031 ZJH 模型文件不在
        // 20261031 ZJH 写明缺的是哪个文件
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateArtifacts", "没有模型文件：%1").arg(strModel);
        return vecOut;               // 20261031 ZJH 交回空表
    }
    // 20261112 ZJH 走查 A（金字塔层轮廓画在图外）：GetShapeModelContours 给的是模型坐标系（原点在参考点），要画到参考图上就得先知道参考位置——
    // 训练摘要里的训练域重心 + 原点偏移（同 loadReferenceContours / loadTemplateArtifacts 的 dRefRow / dRefCol）。老模型的摘要没有重心键：不画，说原因（不画到图外）
    const QJsonObject oSummary = readModelSummary(strStem);   // 20261112 ZJH 训练摘要（读完即关句柄）
    if (!oSummary.contains(QLatin1String("domainCentroidRow")) || !oSummary.contains(QLatin1String("domainCentroidCol"))) {   // 20261112 ZJH 没有重心：摆不到参考位置
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateArtifacts", "这份模型的训练摘要里没有训练域重心（老版本训的）：层次轮廓摆不到参考图上，重训一次就能看");
        return vecOut;   // 20261112 ZJH 交回空表
    }
    const double dRefRow = oSummary.value("domainCentroidRow").toDouble() + oSummary.value("originRow").toDouble();   // 20261112 ZJH 模型原点落在参考图上的行
    const double dRefCol = oSummary.value("domainCentroidCol").toDouble() + oSummary.value("originCol").toDouble();   // 20261112 ZJH 模型原点落在参考图上的列
    try {  // 20261031 ZJH 读模型、取轮廓的 HALCON 调用都可能抛异常
        // 20260919 ZJH 作用域括到最小：出了这一对花括号 HShapeModel 就析构、句柄立刻还回去。
        // 本文件顶部那条纪律（收尾波 C2）对 .model.json 是「读完 close()」，对 HALCON 对象就是「限定作用域」
        Hlong nLevels = 0;
        QVector<HalconCpp::HXLDCont> vecCont;  // 20261031 ZJH 各层轮廓，出了下面的作用域还要用
        {
            HalconCpp::HShapeModel model;      // 20261031 ZJH 形状模型句柄，出作用域即析构
            model.ReadShapeModel(HalconCpp::HString(strModel.toUtf8().constData()));  // 20261031 ZJH 从文件读入整份模型
            // 20260919 ZJH HALCON 绑定偏差：get_shape_model_params 的第一个输出 NumLevels 是**返回值**，
            // 不在出参里（HShapeModel.h:205）。其余七个出参这里一个都用不上，但签名要求全给
            double dA0 = 0, dAE = 0, dAS = 0, dS0 = 0, dS1 = 0, dSS = 0;
            HalconCpp::HString strMetric;  // 20261031 ZJH 度量方式出参，用不上
            Hlong nMinContrast = 0;        // 20261031 ZJH 最小对比度出参，用不上
            nLevels = model.GetShapeModelParams(&dA0, &dAE, &dAS, &dS0, &dS1, &dSS, &strMetric, &nMinContrast);  // 20261031 ZJH 金字塔层数作为返回值取回，其余出参丢掉
            if (nLevels < 1) nLevels = 1;  // 20261031 ZJH 层数异常时至少看第 1 层
            for (Hlong n = 1; n <= nLevels; ++n) {  // 20261031 ZJH 逐层，层号从 1 到层数
                vecCont.push_back(model.GetShapeModelContours(n));  // 20261031 ZJH 取第 n 层的模型轮廓存起来
            }
        }
        // 20261031 ZJH 句柄已放掉，再把各层轮廓转成折线图元
        // 20261112 ZJH 走查 A：每层先摆到参考位置再转图元。高层轮廓的坐标是按**那一层的分辨率**给的（每升一层缩小一半——TestTemplateArtifacts 用真模型实测：
        // 第 2 层外接框宽是第 1 层的一半、第 3 层是四分之一），所以先绕原点放大 2^(n-1) 倍回到第 1 层的尺度，再平移到参考位置（与 loadReferenceContours 同一个摆法）
        for (qsizetype i = 0; i < vecCont.size(); ++i) {
            const double dScale = static_cast<double>(1LL << i);   // 20261112 ZJH 第 i+1 层要放大的倍数：2^i
            HalconCpp::HHomMat2D t;   // 20261112 ZJH 摆位矩阵
            t.HomMat2dIdentity();     // 20261112 ZJH 先置成单位阵
            t = t.HomMat2dScale(dScale, dScale, 0.0, 0.0);   // 20261112 ZJH 绕模型原点放大回第 1 层的尺度
            t = t.HomMat2dTranslate(dRefRow, dRefCol);        // 20261112 ZJH 平移到模型原点在参考图上的位置
            vecOut.push_back(contoursToOverlay(vecCont.at(i).AffineTransContourXld(t), abi::OverlayColor::Ok));   // 20261112 ZJH 每层一组折线，用 OK 色
        }
        return vecOut;  // 20261031 ZJH 交回逐层轮廓
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 读模型或取轮廓失败
        // 20260919 ZJH 吞掉不上抛：这是个诊断工具，读不到只是少一个可看的东西。
        // 正在重训时读会撞上半份文件，那是常态而不是故障
        if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text());
        vecOut.clear();  // 20261031 ZJH 不留半份结果
        return vecOut;   // 20261031 ZJH 交回空表
    }
}

// 20261031 ZJH 去掉路径的最后一个扩展名，交回主干名
QString stripLastExtension(const QString& strPath) {
    QString strStem = strPath;   // 20261026 ZJH 交回的主干名
    // 20260908 ZJH 与算子同款修复（ShapeMatchTool.cpp）：Windows 路径分隔符可能是 '\\'，只找 '/' 会在反斜杠
    // 路径下把 nSlash 算小，反斜杠之后、真正文件名之前的 '.' 被误当成扩展名分界点——qMax 兼容两种分隔符
    const qsizetype nSlash = qMax(strStem.lastIndexOf(QLatin1Char('/')), strStem.lastIndexOf(QLatin1Char('\\')));   // 20260929 ZJH 最后一个路径分隔符
    const qsizetype nDot = strStem.lastIndexOf(QLatin1Char('.'));   // 20260929 ZJH 最后一个点（扩展名分界）
    if (nDot > nSlash) strStem = strStem.left(nDot);                // 20261031 ZJH 点在最后一个分隔符之后才是扩展名，否则不动
    return strStem;   // 20261026 ZJH 交回主干名
}

// 20261031 ZJH 读训练摘要（主干名加 .model.json），读不到交回空对象
QJsonObject readModelSummary(const QString& strStem) {
    if (strStem.isEmpty()) return QJsonObject();   // 20261026 ZJH 没有主干名
    QFile f(strStem + QStringLiteral(".model.json"));         // 20261031 ZJH 训练摘要文件
    if (!f.open(QIODevice::ReadOnly)) return QJsonObject();   // 20261026 ZJH 没训练过 / 读不了
    const QByteArray ba = f.readAll();                        // 20261031 ZJH 一次读完全部内容
    f.close();   // 20261026 ZJH 读完立刻关（理由同 loadTemplateArtifacts 的收尾波 C2）
    return QJsonDocument::fromJson(ba).object();   // 20261026 ZJH 坏的 / 半份交回空对象
}

// 20261031 ZJH 只读模型轮廓并平移到参考图坐标系，交回折线图元，读不到交回空
QVector<abi::OverlayItem> loadReferenceContours(const QString& strStem, abi::OverlayColor eColor) {
    const QJsonObject o = readModelSummary(strStem);   // 20261026 ZJH 训练摘要（重心与原点偏移）
    if (!o.contains(QLatin1String("domainCentroidRow")) || !o.contains(QLatin1String("domainCentroidCol"))) return {};   // 20261026 ZJH 不是轮廓方言
    const QString strContours = strStem + QStringLiteral(".contours.hobj");  // 20261031 ZJH 轮廓文件路径
    if (!QFile::exists(strContours)) return {};   // 20261026 ZJH 没有轮廓文件
    // 20261026 ZJH 模型坐标系原点落在参考图上的行列（同 loadTemplateArtifacts 的 dRefRow / dRefCol）
    const double dRefRow = o.value("domainCentroidRow").toDouble() + o.value("originRow").toDouble();
    const double dRefCol = o.value("domainCentroidCol").toDouble() + o.value("originCol").toDouble();  // 20261031 ZJH 模型原点在参考图上的列
    try {  // 20261031 ZJH 读轮廓文件可能抛异常
        HalconCpp::HXLDCont cont;  // 20261031 ZJH 轮廓对象
        cont.ReadObject(strContours.toStdString().c_str());  // 20261031 ZJH 读入轮廓文件
        HalconCpp::HHomMat2D t;    // 20261031 ZJH 平移矩阵
        t.HomMat2dIdentity();      // 20261031 ZJH 先置成单位阵
        t = t.HomMat2dTranslate(dRefRow, dRefCol);           // 20261031 ZJH 平移到模型原点在参考图上的位置
        return contoursToOverlay(cont.AffineTransContourXld(t), eColor);   // 20261026 ZJH 同一份抽稀
    } catch (...) {  // 20261031 ZJH 任何异常
        return {};   // 20261026 ZJH 读坏了（正在重训等）：不画
    }
}

// 20261031 ZJH 读齐一个节点的模板资产：参考图、训练摘要、轮廓、负区域、掩模与信息行，失败时带着原因交回
TemplateArtifacts loadTemplateArtifacts(const vision::Solution& solution, const QString& strStation,
                                        const QString& strNode) {
    TemplateArtifacts art;   // 20260909 ZJH 缺省即"不成立"（bValid=false），下面每一条失败路径直接带着原因返回

    QString strErr;          // 20261031 ZJH 读参考图失败时的原因
    // 20260908 ZJH 没训练过（refImage 从没写过/文件被删）就没有底图可看，礼貌拒绝
    if (!loadNodeRefImage(solution, strStation, strNode, &art.hoRef, &strErr)) {
        // 20261031 ZJH 写明「尚未训练」及具体原因
        art.strError = QCoreApplication::translate("quartz::ui::TemplateArtifacts", "尚未训练（%1）").arg(strErr);
        return art;  // 20261031 ZJH 交回不成立的结果
    }
    art.strRefPath = abi::resolveRecipePath(nodeParamOf(solution, strStation, strNode, QStringLiteral("refImage")));  // 20261031 ZJH 记下参考图的绝对路径，供调用方点名

    // 20260908 ZJH stem 规则必须与算子 ShapeMatchTool::assetStem（ShapeMatchTool.cpp）逐字一致：modelFile
    // 非空用它、否则用 refImage，取绝对路径后去掉最后一个扩展名——两处算出同一个 stem 才能找到同一份资产
    // 20261026 ZJH P2-t1：去扩展名收进 stripLastExtension（模板页读训练摘要也用它，规则只留一份）
    const QString strModelRel = nodeParamOf(solution, strStation, strNode, QStringLiteral("modelFile"));  // 20261031 ZJH 节点设的模型文件（相对路径，可能为空）
    // 20261031 ZJH 主干名：模型文件非空用它，否则用参考图，取绝对路径后去扩展名
    const QString strStem = stripLastExtension(abi::resolveRecipePath(strModelRel.isEmpty()
                                                                          ? nodeParamOf(solution, strStation, strNode, QStringLiteral("refImage"))
                                                                          : strModelRel));
    art.strModelStem = strStem;  // 20261031 ZJH 记下主干名

    QFile fJson(strStem + QStringLiteral(".model.json"));  // 20261031 ZJH 训练摘要文件
    // 20260908 ZJH 参考图存在但 .model.json 缺失 = 训练过旧版本/从未真正建模成功——两种情况都不该硬着头皮
    // 往下读，缺哪个文件直接摆出来，用户知道该重新点「训练」
    if (!fJson.open(QIODevice::ReadOnly)) {
        // 20261031 ZJH 写明缺的是哪个文件，让用户重新训练
        art.strError = QCoreApplication::translate("quartz::ui::TemplateArtifacts", "尚未训练或模型为旧版，请先训练（缺 %1）").arg(fJson.fileName());
        return art;  // 20261031 ZJH 交回不成立的结果
    }
    const QJsonObject o = QJsonDocument::fromJson(fJson.readAll()).object();  // 20261031 ZJH 一次读完并解析成对象
    // 20260908 ZJH 收尾波 C2：读完立刻关句柄，绝不让它一路开到函数结束、跨过后面的界面动作（用户可能在
    // 模板界面停留很久）。原因是 Windows 的文件共享语义：本进程还开着这份 `.model.json` 时，工位线程那边
    // 算子的 commitTmpFile（QFile::remove(旧文件) + QFile::rename(.tmp)）会直接失败（ERROR_SHARING_VIOLATION），
    // 用户看到的是「写训练摘要失败（磁盘空间或权限）」——而磁盘和权限都没问题，真正的原因是这边还开着。
    // 终审 I2 的「先写 .tmp 再改名」是写侧的一半，读侧不松手同样会把它顶掉。
    // 20260909 ZJH U1-e B 之后这条更要紧了：模板浏览窗是**常驻**的，每次 paramsChanged 都会重读一次，
    // 而训练本身就会发 paramsChanged——读侧攥着句柄不放，下一次训练就写不进去。
    // 注：QFile::fileName() 在 close() 之后仍然有效，下面的错误文案照常点名这份文件
    fJson.close();
    // 20260908 ZJH 终审 I2（读侧的一半）：缺键校验绝不能省。`.model.json` 由工位线程在 train() 里写、本函数在主线程读，
    // 训练刚开始/正在写的一瞬间读到的可能是空文件或半份 JSON——fromJson 对残缺输入返回**空对象**而不报错，
    // 于是 domainCentroidRow/Col 静默变 0、roi 四角全 0，轮廓被画到图像左上角、原点十字落在 (0,0)，
    // 一条错都不报却全是错的（算子侧 readModelJson（ShapeMatchTool.cpp）早就做了同款检查，这一半原先漏了）。
    // 写侧已改成「先写 .tmp 再改名」把窗口消掉，这里是第二道闸：手改坏文件、旧版本残留、跨卷改名失败都还能兜住
    // 20260922 ZJH `.model.json` 有**两种方言**，本函数两种都要认：
    //   · 轮廓方言（轮廓匹配）：domainCentroidRow/Col + roi{} + 对比度/层数那一组，另有 .contours.hobj
    //   · 参考点方言（灰度匹配 / 形变匹配）：refRow/refCol + refLen1/refLen2（模型区**半宽/半高**，
    //     见 NccMatchTool.h 里 m_dRefLen1/m_dRefLen2 的成员注释），没有轮廓文件
    // 原先只认第一种，于是后两个算子训完之后模板窗格永远是空的——建模页给了、训练也能训，
    // 唯独看不见自己训出了什么。
    // 判"是哪一种"看键而不看节点类型：同一条口径下，将来新加的模板类算子只要写其中一种方言就自动认得
    const bool bContourDialect = o.contains(QLatin1String("domainCentroidRow"))
                              && o.contains(QLatin1String("domainCentroidCol"))
                              && o.contains(QLatin1String("roi"));
    // 20261031 ZJH 是否参考点方言：参考点与半宽高四个键都在
    const bool bRefPointDialect = o.contains(QLatin1String("refRow")) && o.contains(QLatin1String("refCol"))
                               && o.contains(QLatin1String("refLen1")) && o.contains(QLatin1String("refLen2"));
    // 20260908 ZJH 终审 I2（读侧的一半）：缺键校验绝不能省。两种方言都对不上 = 半份 JSON / 旧版本 / 手改坏了。
    // fromJson 对残缺输入返回**空对象**而不报错，放过去的话原点十字会落在 (0,0)、框会画到左上角，
    // 一条错都不报却全是错的
    if (!bContourDialect && !bRefPointDialect) {
        // 20261031 ZJH 两种方言都对不上：说训练摘要不完整，可能正在重训
        art.strError = QCoreApplication::translate("quartz::ui::TemplateArtifacts", "训练摘要不完整（可能正在重训），请稍后再试：%1").arg(fJson.fileName());
        return art;  // 20261031 ZJH 交回不成立的结果
    }
    // 20260908 ZJH 轮廓方言：训练域重心 + 用户设的原点偏移 = 模型坐标系原点落在参考图上的实际行列
    // （与 ShapeMatchTool.cpp 的 dRefRow/dRefCol 同一条公式）——轮廓落图、原点十字都按这一点摆。
    // originRow/Col 缺省 0 是**合法**语义（用户没设原点偏移就是 0），故不在必需键清单里
    // 20260922 ZJH 参考点方言：参考点直接就是训练时模型区域的中心快照，没有原点偏移这回事
    const double dRefRow = bContourDialect
                               ? o.value("domainCentroidRow").toDouble() + o.value("originRow").toDouble()
                               : o.value("refRow").toDouble();
    const double dRefCol = bContourDialect  // 20261031 ZJH 模型原点在参考图上的列：同上
                               ? o.value("domainCentroidCol").toDouble() + o.value("originCol").toDouble()
                               : o.value("refCol").toDouble();
    // 20260922 ZJH 模型区矩形的四个数，两种方言各自算出来后走同一条画框的路
    double dR1 = 0.0, dC1 = 0.0, dR2 = 0.0, dC2 = 0.0;
    // 20261109 ZJH R1：模型框能转——转过的框四个角跟着转（左上 → 右上 → 右下 → 左下，同 ToolHelpers::rectOverlay），没转的照旧四角
    bool bRotBox = false;          // 20261109 ZJH 这份模型的框转过没有
    double dRotRows[4] = {}, dRotCols[4] = {};   // 20261109 ZJH 转过时的四个角（参考图坐标）
    if (bContourDialect) {  // 20261031 ZJH 轮廓方言：框直接取摘要里的 roi
        const QJsonObject r = o.value("roi").toObject();  // 20261031 ZJH 训练时圈的矩形
        dR1 = r.value("r1").toDouble(); dC1 = r.value("c1").toDouble();  // 20261031 ZJH 左上角行、列
        dR2 = r.value("r2").toDouble(); dC2 = r.value("c2").toDouble();  // 20261031 ZJH 右下角行、列
        // 20261109 ZJH R1：转框的摘要 roi 是 rect2 五键（ShapeMatchTool::writeModelJsonTmp）
        const abi::ModelBox box = abi::modelBoxOf(r.toVariantMap());
        if (box.rotated()) { bRotBox = true; abi::modelBoxCorners(box, dRotRows, dRotCols); }   // 20261109 ZJH 转过：取四个斜角
    } else {  // 20261031 ZJH 参考点方言：由参考点加减半宽高得出
        const double dHalfW = o.value("refLen1").toDouble();   // 半宽（列方向）
        const double dHalfH = o.value("refLen2").toDouble();   // 半高（行方向）
        dR1 = dRefRow - dHalfH; dR2 = dRefRow + dHalfH;        // 20261031 ZJH 上下沿
        dC1 = dRefCol - dHalfW; dC2 = dRefCol + dHalfW;        // 20261031 ZJH 左右沿
        // 20261109 ZJH R1：灰度 / 形变匹配转框时摘要多一个 refPhi（框中心 = refRow/Col、半长 = refLen1/2）
        const double dPhi = o.value("refPhi").toDouble(0.0);
        if (dPhi != 0.0) {
            abi::ModelBox box;                                 // 20261109 ZJH 拼回那个转框
            box.bRect2 = true;                                 // 20261109 ZJH 五键
            box.dRow = dRefRow; box.dCol = dRefCol;            // 20261109 ZJH 中心
            box.dPhi = dPhi; box.dLen1 = dHalfW; box.dLen2 = dHalfH;   // 20261109 ZJH 转角、半长、半宽
            bRotBox = true;                                    // 20261109 ZJH 转过
            abi::modelBoxCorners(box, dRotRows, dRotCols);     // 20261109 ZJH 四个斜角
        }
    }
    QVector<abi::OverlayItem> ov;  // 20261031 ZJH 收集要画的全部图元
    try {  // 20261031 ZJH 读轮廓 / 负区域 / 掩模文件都可能抛异常
        // 20260908 ZJH 训练时圈的 ROI 矩形（Info 色）：四角按 左上/右上/右下/左下 摆，与 abi::OverlayItem::pts
        // 对 Rect 的约定（见 Overlay.h）一致
        abi::OverlayItem roiItem; roiItem.kind = abi::OverlayKind::Rect; roiItem.color = abi::OverlayColor::Info;
        // 20261031 ZJH 四角依次为左上、右上、右下、左下（x 为列、y 为行）
        roiItem.pts = {QPointF(dC1, dR1), QPointF(dC2, dR1), QPointF(dC2, dR2), QPointF(dC1, dR2)};
        // 20261109 ZJH R1：转过的框换成四个斜角（Rect 图元的四个点本来就可以是斜的，同 rectOverlay）
        if (bRotBox) roiItem.pts = {QPointF(dRotCols[0], dRotRows[0]), QPointF(dRotCols[1], dRotRows[1]), QPointF(dRotCols[2], dRotRows[2]), QPointF(dRotCols[3], dRotRows[3])};
        ov.push_back(roiItem);  // 20261031 ZJH 训练框收进图元表
        // 20260908 ZJH 模型轮廓（.contours.hobj，模型坐标系、原点已偏移）平移到参考图坐标系：与
        // ShapeMatchTool.cpp 训练时算 m_dRefRow/m_dRefCol 用的同一个 HomMat2dTranslate(row, col) 参数顺序
        // 20260922 ZJH 轮廓文件**可选**：只有轮廓匹配会写 .contours.hobj，灰度/形变匹配没有这份东西。
        // 原先无条件读，对后两者就是一路抛到下面的 catch、整份资产作废——于是它们的模板窗格永远空着。
        // 存在才读，不存在不是错误（与掩模/负区域同一条约定）
        const QString strContours = strStem + QStringLiteral(".contours.hobj");
        if (QFile::exists(strContours)) {  // 20261031 ZJH 有轮廓文件才读
            HalconCpp::HXLDCont cont;      // 20261031 ZJH 轮廓对象
            cont.ReadObject(strContours.toStdString().c_str());  // 20261031 ZJH 读入轮廓文件
            // 20261031 ZJH 平移矩阵：单位阵再平移到模型原点在参考图上的位置
            HalconCpp::HHomMat2D t; t.HomMat2dIdentity(); t = t.HomMat2dTranslate(dRefRow, dRefCol);
            ov += contoursToOverlay(cont.AffineTransContourXld(t), abi::OverlayColor::Ok);   // 与 ShapeMatchTool.cpp 同一份抽稀逻辑，已复制到本文件匿名命名空间
        }
        // 20260908 ZJH 负区域文件是可选的（没画过就没有）：存在才读、才叠红色边界，不存在不是错误
        const QString strClutter = abi::resolveRecipePath(nodeParamOf(solution, strStation, strNode, QStringLiteral("clutterFile")));
        if (!strClutter.isEmpty() && QFile::exists(strClutter)) {  // 20261031 ZJH 节点设了负区域文件且文件存在
            HalconCpp::HRegion clutter; clutter.ReadRegion(strClutter.toStdString().c_str());  // 20261031 ZJH 读入负区域
            ov += contoursToOverlay(clutter.GenContourRegionXld("border"), abi::OverlayColor::Ng);  // 20261031 ZJH 取区域边界转成折线，用 NG 色
        }
        ov += originCross(dRefRow, dRefCol, abi::OverlayColor::Ok);  // 20261031 ZJH 原点十字，用 OK 色
        // 20260908 ZJH 掩模也是可选的；读到才交给调用方用 setEditRegion 半透明填充（同 RegionEditSession::fillColor(Mask)
        // 与区域会话用的同一种颜色语义），检视/浏览窗里这块区域只读、不能再编辑
        const QString strMask = abi::resolveRecipePath(nodeParamOf(solution, strStation, strNode, QStringLiteral("maskFile")));
        if (!strMask.isEmpty() && QFile::exists(strMask)) {  // 20261031 ZJH 节点设了掩模文件且文件存在
            art.hoMask.ReadRegion(strMask.toStdString().c_str());  // 20261031 ZJH 掩模读成区域，交调用方半透明填充
            art.bHasMask = true;  // 20261031 ZJH 标记有掩模
        }
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH HALCON 读文件失败
        // 20260909 ZJH 半途失败一律整份作废：bHasMask 可能已经在上面被置真（掩模读了一半才抛），带着一份
        // 残缺资产返回会让调用方画出"有掩模没轮廓"这种自相矛盾的画面
        art.bHasMask = false;
        art.hoMask = HalconCpp::HRegion();  // 20261031 ZJH 清掉可能读了一半的掩模
        // 20261031 ZJH 写明失败原因，带上 HALCON 的错误文字
        art.strError = QCoreApplication::translate("quartz::ui::TemplateArtifacts", "读模型资产失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return art;  // 20261031 ZJH 交回不成立的结果
    } catch (...) {  // 20261031 ZJH 其它种类的异常
        // 20260909 ZJH 修复轮 1（M2）：同上的兜底。归零与 HException 那一支逐字相同——半途失败一律整份作废，
        // 带着残缺资产返回会让调用方画出"有掩模没轮廓"这种自相矛盾的画面
        art.bHasMask = false;
        art.hoMask = HalconCpp::HRegion();  // 20261031 ZJH 清掉可能读了一半的掩模
        art.strError = QCoreApplication::translate("quartz::ui::TemplateArtifacts", "读模型资产失败：未知异常");  // 20261031 ZJH 写明未知异常
        return art;  // 20261031 ZJH 交回不成立的结果
    }
    art.overlays = ov;  // 20261031 ZJH 全部图元读齐，交给结果
    // 20260917 ZJH 纹理模板：训练时做过平滑 / 走了纹理模式就在信息行里说出来，现场看一眼就知道这份模型是怎么来的
    QString strExtra;   // 20261031 ZJH 信息行末尾追加的说明（平滑、纹理）
    // 20261031 ZJH 训练时做过平滑就报平滑次数
    if (o.value("smoothApplied").toInt() > 0) strExtra += QCoreApplication::translate("quartz::ui::TemplateArtifacts", " · 平滑 %1").arg(o.value("smoothApplied").toInt());
    // 20261031 ZJH 走了纹理模式就说一声
    if (o.value("textureMode").toBool()) strExtra += QCoreApplication::translate("quartz::ui::TemplateArtifacts", " · 纹理模板");
    if (bContourDialect) {  // 20261031 ZJH 轮廓方言：报对比度、层数与训练时间
        // 20261031 ZJH 拼成「对比度 低/高/最小 · 层数 · 训练于」一行
        art.strInfo = QCoreApplication::translate("quartz::ui::TemplateArtifacts", "对比度 低/高/最小 = %1/%2/%3 · 层数 %4%5 · 训练于 %6")
                          .arg(o.value("contrastLow").toDouble(), 0, 'f', 0)
                          .arg(o.value("contrastHigh").toDouble(), 0, 'f', 0)
                          .arg(o.value("minContrast").toDouble(), 0, 'f', 0)
                          .arg(o.value("numLevels").toInt())
                          .arg(strExtra)
                          .arg(o.value("trainedAt").toString());
    } else {  // 20261031 ZJH 参考点方言：只报模型区尺寸与参考点
        // 20260922 ZJH 参考点方言：这份摘要里只有参考点与模型区半宽高，能说的就这些，不硬凑。
        // 形变匹配还多一个 mode（局部/透视/描述符），有就报出来——装载时按它拦"拿透视模型跑局部查找"，
        // 现场看一眼就知道盘上这份是哪一种
        const QString strMode = o.value("mode").toString();
        // 20261031 ZJH 拼成「模型区 宽×高 · 参考点 (行, 列)」一行，有模式再追加
        art.strInfo = QCoreApplication::translate("quartz::ui::TemplateArtifacts", "模型区 %1×%2 px · 参考点 (%3, %4)%5")
                          .arg(qRound(dC2 - dC1))
                          .arg(qRound(dR2 - dR1))
                          .arg(dRefRow, 0, 'f', 1)
                          .arg(dRefCol, 0, 'f', 1)
                          .arg(strMode.isEmpty() ? QString() : QCoreApplication::translate("quartz::ui::TemplateArtifacts", " · 模式 %1").arg(strMode));
    }
    art.bValid = true;   // 20260909 ZJH 只有走到这里才算"全齐"，前面每一条失败路径都在 bValid 仍为假时返回
    return art;          // 20261031 ZJH 交回读齐的资产
}


// 20261031 ZJH 查节点的参考图能否当底图：没填 / 文件不在 / 图幅不同时说要先存参考图
RefCheck checkReferenceImage(const vision::Solution& solution, const QString& strStation, const QString& strNode,
                             const HalconCpp::HImage& hoWork) {
    RefCheck r;  // 20261031 ZJH 缺省 None：参考图可用
    if (!hoWork.IsInitialized()) return r;   // 20260917 ZJH 没有工作图就没有可比的对象，也没有可存的图：照旧提交
    Hlong nW = 0, nH = 0;                    // 20261031 ZJH 工作图的宽、高
    try {        // 20261031 ZJH 取图幅可能抛异常
        nW = hoWork.Width().L();             // 20261031 ZJH 工作图宽
        nH = hoWork.Height().L();            // 20261031 ZJH 工作图高
    } catch (HalconCpp::HException&) {       // 20261031 ZJH 图句柄坏了
        return r;   // 图句柄坏了：不在这里报，训练/运行那边会按自己的口径报
    }
    const QString strRel = nodeParamOf(solution, strStation, strNode, QStringLiteral("refImage")).trimmed();  // 20261031 ZJH 节点设的参考图相对路径，去掉首尾空白
    if (strRel.isEmpty()) {  // 20261031 ZJH 参考图没填
        r.why = RefRefresh::NoRef;  // 20261031 ZJH 原因：没设参考图
        r.strText = QCoreApplication::translate("quartz::ui::TemplateArtifacts", "参考图未设");                    // 20261031 ZJH 说明文字
        return r;                   // 20261031 ZJH 交回检查结果
    }
    const QString strPath = abi::resolveRecipePath(strRel);  // 20261031 ZJH 换成磁盘上的绝对路径
    if (!QFile::exists(strPath)) {  // 20261031 ZJH 文件不在
        r.why = RefRefresh::Missing;  // 20261031 ZJH 原因：文件不存在
        r.strText = QCoreApplication::translate("quartz::ui::TemplateArtifacts", "参考图文件不存在：%1").arg(strPath);  // 20261031 ZJH 写明是哪个文件
        return r;                     // 20261031 ZJH 交回检查结果
    }
    // 20260917 ZJH 只读图头：QImageReader::size() 对 png/bmp/tif 都不解码像素，20 MP 参考图也只是几毫秒；
    // 图头读不出（HALCON 写的少见格式）退回让 HALCON 读一次，连它都读不了就按"文件不在"处理——底图反正用不了
    QSize sz = QImageReader(strPath).size();
    if (!sz.isValid()) {  // 20261031 ZJH 图头读不出图幅
        try {             // 20261031 ZJH 退回让 HALCON 读一次
            HalconCpp::HImage ref;  // 20261031 ZJH 临时参考图
            ref.ReadImage(strPath.toStdString().c_str());  // 20261031 ZJH 整张读入
            sz = QSize(static_cast<int>(ref.Width().L()), static_cast<int>(ref.Height().L()));  // 20261031 ZJH 取它的宽高
        } catch (HalconCpp::HException& e) {               // 20261031 ZJH HALCON 也读不了
            r.why = RefRefresh::Missing;                   // 20261031 ZJH 按文件不在处理：底图用不了
            // 20261031 ZJH 写明读不出来的文件与 HALCON 的错误文字
            r.strText = QCoreApplication::translate("quartz::ui::TemplateArtifacts", "参考图读不出来：%1（%2）").arg(strPath, QString::fromUtf8(e.ErrorMessage().Text()));
            return r;  // 20261031 ZJH 交回检查结果
        }
    }
    if (sz.width() != static_cast<int>(nW) || sz.height() != static_cast<int>(nH)) {  // 20261031 ZJH 宽或高与工作图不同
        r.why = RefRefresh::SizeMismatch;  // 20261031 ZJH 原因：图幅不同
        // 20261031 ZJH 写明参考图与工作图各自的图幅
        r.strText = QCoreApplication::translate("quartz::ui::TemplateArtifacts", "参考图 %1×%2 与当前工作图 %3×%4 图幅不同")
                        .arg(sz.width()).arg(sz.height()).arg(static_cast<qint64>(nW)).arg(static_cast<qint64>(nH));
    }
    return r;  // 20261031 ZJH 交回检查结果（None 表示可直接提交）
}

}   // namespace quartz::ui

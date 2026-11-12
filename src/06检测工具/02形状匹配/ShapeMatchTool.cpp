#include "ShapeMatchTool.h"
#include <QCoreApplication>   // 20260930 ZJH P6h：报错在产生处译
#include "CheckItem.h"
#include "Overlay.h"
#include "BaseTransform.h"   // 20260912 ZJH A3-T1：搜索区域过基准坐标系
#include "CavityAssign.h"    // 20260928 ZJH ⑤b P5b：固定穴位（三个匹配共用）
#include "PathExpand.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>   // 20261026 ZJH P2-t1：训练耗时写进摘要
#include <QFile>
#include <QHash>   // 20260920 ZJH 多模板：标识串 → 槽下标
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaType>
#include <QStringList>   // 20260908 ZJH SM 后续波 W1-3：commitAssets/dropTmpFiles 用 QStringList 传三份资产路径
#include <QtGlobal>
#include <algorithm>
#include <vector>   // 20261105 ZJH P6 评审 6：负区域各次尝试
#include <cmath>
#include <limits>
#include <map>      // 20260909 ZJH U1-d 终审 C1：assetStem → 互斥量的登记表
#include <memory>   // 20260909 ZJH U1-d 终审 C1：登记表存 shared_ptr<std::mutex>，取出后锁对象一定还活着
#include <mutex>    // 20260909 ZJH U1-d 终审 C1：train()/loadModel() 按 assetStem 互斥读写三份模型资产
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
#include "AssetLock.h"     // 20260929 ZJH 规范审查 P2-a：assetLockFor / normalizePathKey 的唯一出处（四个训练型算子共用）
namespace quartz::tools {
namespace {
constexpr double kPi = 3.14159265358979323846;  // 20261031 ZJH 圆周率，角度与弧度互换用
// 20260907 ZJH H_ERR_TIMEOUT（HErrorDef.h:2929）：查找超时按业务未找到处理
// 20260929 ZJH 规范审查 P2-a：错误码常量改用 ToolHelpers.h 的 kErrOperatorTimeout（同一个 9400，原来三处各定义一份）
constexpr Herror kErrTooFewPoints = 8510;    // 20260917 ZJH H_ERR_NTPTS（HErrorDef.h:2419）"Number of shape model points too small"：训练区里提不出边缘
constexpr Herror kErrMinContrast = 8675;     // 20260917 ZJH H_ERR_GSM_CONTRAST_MIN_CONTRAST（HErrorDef.h:2540）：min_contrast 高于 contrast_low/high
// 20260917 ZJH 大图训练复盘：顶层金字塔的点数决定粗搜索的代价。同一张 20 MP 图、同一个 2600×2400 的模型区域，全自动建出来只有 2 层、
// 顶层 7583 点，±180° 一次查找实测 51 s；手动 7 层、顶层 15 点，0.02 s。顶层点数超过这条线就 WARN，点名该改什么
constexpr Hlong kWarnTopLevelPoints = 2000;
// 20260917 ZJH 纹理模板的两条线：首层点数超过模型区域周长 kTextureRatio 倍 = 纹理特征（干净轮廓 2–3 倍，真图 65 倍）；
// 重训收敛判据是落到 kTextureTargetRatio 倍以内
constexpr double kTextureRatio = 10.0;
constexpr double kTextureTargetRatio = 3.0;  // 20261031 ZJH 重训收敛的倍数线
// 候选模型至少要有 kTextureMinPoints 个点（位姿要靠它们拟合；HALCON 的 point_reduction 让点数远少于轮廓像素数，不能按周长比），
// 平均段长 ≥ kTextureMinAvgLen px 才算轮廓而不是碎段（真图轮廓 25 px、纹理 4.1 px；合成件纹理 4.1 px）
constexpr Hlong  kTextureMinPoints = 100;
constexpr double kTextureMinAvgLen = 12.0;  // 20261031 ZJH 平均段长下限（像素）
// 20261031 ZJH 数一组轮廓的总点数：逐条取出来累加
Hlong countContourPoints(const HalconCpp::HXLDCont& cont) {
    Hlong nPts = 0;  // 20261031 ZJH 累计点数
    const Hlong nCount = cont.CountObj();   // 20261031 ZJH 轮廓条数
    // 20261031 ZJH 逐条（下标 1 起）取出轮廓坐标，累加点数
    for (Hlong i = 1; i <= nCount; ++i) { HalconCpp::HTuple htR, htC; cont.SelectObj(i).GetContourXld(&htR, &htC); nPts += htR.Length(); }
    return nPts;     // 20261031 ZJH 交出总点数
}
// 20261103 ZJH 用户 11-03「轮廓匹配杂点太多」：「模板提取 = 自动」的判据——按图像训出的首层轮廓里，**碎段**（点数 < kAutoShortFragPts 的轮廓）
// 的点占全部点数的比例 ≥ kAutoShortShare 就改走从轮廓。为什么看「碎段点数占比」而不是平均段长或点数 / 周长：
//   · 平均段长被几条很长的主轮廓拉高，碎点再多也显得「平均够长」；点数 / 周长在细节多的干净件（PCB）上本来就高。
//   · 实测（对比度 20、min_size 自动，首层）：用户三张红外同轴光 AA 区图 78–85%；HALCON 例图 pcb 3%、rings_and_nuts 1%、
//     tooth_rim 0%、clip 12%、metal-parts 20%、board 28%、die_on_chip 30%，满是颗粒的 ic.png 65%——50% 两边都有余量。
// 20 点：HALCON 首层点距约 1 px，一个 4×4 的颗粒周长约 16 点；真轮廓（孔、边）几十上百点
constexpr Hlong  kAutoShortFragPts = 20;
constexpr double kAutoShortShare = 0.5;     // 20261103 ZJH 碎段点数占比的门槛
// 20261103 ZJH 一组轮廓里碎段点数占总点数的比例（0..1）；没有点时为 0
double shortFragmentShare(const HalconCpp::HXLDCont& cont) {
    Hlong nAll = 0, nShort = 0;              // 20261103 ZJH 总点数、碎段点数
    const Hlong nCount = cont.CountObj();    // 20261103 ZJH 轮廓条数
    // 20261103 ZJH 逐条（下标 1 起）数点，短于门槛的算碎段
    for (Hlong i = 1; i <= nCount; ++i) {
        HalconCpp::HTuple htR, htC;          // 20261103 ZJH 这一条的坐标（只要个数）
        cont.SelectObj(i).GetContourXld(&htR, &htC);
        const Hlong n = htR.Length();        // 20261103 ZJH 这一条的点数
        nAll += n;                           // 20261103 ZJH 累进总数
        if (n < kAutoShortFragPts) nShort += n;   // 20261103 ZJH 碎段：累进碎段点数
    }
    return nAll > 0 ? static_cast<double>(nShort) / static_cast<double>(nAll) : 0.0;   // 20261103 ZJH 交回占比
}
constexpr Herror kErrClutterTooNear = 8515;   // 20260907 ZJH 裁定 T4-2：H_ERR_SM_CL_CONT（HErrorDef.h:2426）"Shape model contour too near to clutter region"
constexpr Herror kErrEmptyRegion = 3111;   // 20260917 ZJH H_ERR_EMPTY_REGION：reduce_domain 的区域与图不相交（区域画在参考图之外）
// 20260907 ZJH 0 = auto 的整型参数：HALCON 这些参数既收整数也收字符串 'auto'，两种类型只能在 HTuple 这层合流
HalconCpp::HTuple autoOr(int n) { return n > 0 ? HalconCpp::HTuple(static_cast<Hlong>(n)) : HalconCpp::HTuple("auto"); }
// 20261031 ZJH 写一个通用形状模型参数的简写（set_generic_shape_model_param）
void setParam(const HalconCpp::HShapeModel& model, const char* szName, const HalconCpp::HTuple& htValue) { model.SetGenericShapeModelParam(HalconCpp::HTuple(szName), htValue); }
// 20260907 ZJH XLD 轮廓 → 折线图元；超过 500 点按步长抽稀（沿用旧实现）
QVector<abi::OverlayItem> contoursToOverlay(const HalconCpp::HXLDCont& cont, abi::OverlayColor color) {
    QVector<abi::OverlayItem> vec;  // 20261031 ZJH 每条轮廓一条折线
    const Hlong nObj = cont.CountObj();  // 20261031 ZJH 轮廓条数
    // 20261031 ZJH 逐条轮廓（select_obj 下标 1 起）
    for (Hlong i = 1; i <= nObj; ++i) {
        HalconCpp::HTuple rows, cols;    // 20261031 ZJH 这条轮廓的行列坐标
        cont.SelectObj(i).GetContourXld(&rows, &cols);  // 20261031 ZJH 取出坐标
        const Hlong n = rows.Length();                  // 20261031 ZJH 点数
        if (n < 2) continue;             // 20261031 ZJH 不到两个点连不成线：跳过
        const Hlong nStep = n > 500 ? n / 500 : 1;      // 20261031 ZJH 抽稀步长，超过 500 点才抽
        // 20261031 ZJH 折线叠加，颜色由调用方给
        abi::OverlayItem item; item.kind = abi::OverlayKind::Polyline; item.color = color;
        // 20261031 ZJH 按步长取点（x 为列、y 为行）
        for (Hlong k = 0; k < n; k += nStep) item.pts.push_back(QPointF(cols[k].D(), rows[k].D()));
        vec.push_back(item);  // 20261031 ZJH 收进结果
    }
    return vec;               // 20261031 ZJH 交出折线列表
}
// 20260908 ZJH 终审 I2（写侧的一半）：`.gshm` / `.contours.hobj` / `.model.json` 三份资产由**工位线程**在 train() 里写，
// 而界面在**主线程**读同一批文件（当初是编辑器「检视」的 beginInspect；09-20「检视」删除后是模板窗格：
// 模板页 / 工作区经 TemplateArtifacts.cpp 的 loadTemplateArtifacts 读；20261111 ZJH S5：原来写的 NodeSetupWindow::refreshTemplatePane 已随窗口删除）。直接往目标路径写会留下一个毫秒级窗口：
// 用户点完「训练」（或区域会话「完成」，那条路径还会连着触发两次重训）界面随即去读（当初是点「检视」，现在是模板窗格自动重读），就可能读到半份文件——
// `.contours.hobj` 读半截会抛异常、落进 catch 弹框（可接受），但 `.model.json` 读半截时 QJsonDocument::fromJson 返回
// 空对象、重心静默变 0，轮廓被画到图像左上角而**一条错都不报**。统一改成「先写 <path>.tmp、再改名覆盖」。
// 20260908 ZJH 收尾波 C3（措辞订正）：这**不是**真正的原子替换，早先的注释说过头了。Windows 的 QFile::rename
// 不覆盖已存在的目标，commitTmpFile 只能走 remove(旧) + rename(.tmp) 两步，两步之间存在一个「正式文件根本
// 不存在」的窗口，进程若恰在此刻被杀还会留下「只剩 .tmp、没有正式文件」的现场。它真正买到的是**读侧再也
// 读不到半份文件**：原来的暴露窗口是「写一份大文件的整个耗时」，现在只剩两次目录项操作，且窗口内读到的是
// 「文件不存在」（读侧会明明白白报错）而不是「半份内容」（读侧静默算错位置）。残余风险由读侧的缺键校验兜底
// ——界面侧 loadTemplateArtifacts（TemplateArtifacts.cpp，原 beginInspect 的读文件段搬到这里）与本文件 readModelJson 各有一份
// 20260908 ZJH 已知限制（本波不做，见 docs/验收记录-SM.md §7.1）：三份资产各自提交、**不构成一个事务**。
// 中途失败会留下「新 .gshm + 旧 .model.json」这类错配组合；真要收口得写进同一个临时目录再整体改名，
// 或在 .model.json 里记一份三资产的版本号由读侧核对，代价都远大于本波的范围
// 20260908 ZJH SM 后续波 W1-3（上面这条限制的收口）：改法既不是「临时目录整体改名」也不是「版本号核对」，
// 而是「三份先全写成 .tmp、再集中改名，中途失败就把正式 json 删掉」——见下方 commitAssets 的整段说明。
// 仍然**不是**真正的原子事务（改名到一半崩掉，盘上还是新旧混装）。
// 20260908 ZJH SM 后续波 W2-0（W1 评审 Minor 2：上一句「错配组合不再对读侧可见」写绝对了，此处订正为分路径的
// 准确说法）——错配窗口按提交是否走完分成两种，**只有失败路径是完全不可见的**：
//   · 成功路径：窗口从「写一份大文件的整个耗时」缩到了 contours → gshm → json **三次改名之间**的两个瞬间。
//     读侧若恰在此刻读，看到的是「新 .contours + 旧 .gshm + 旧 .model.json」这类组合——毫秒级、但确实存在，
//     不能说不可见。兜底靠 json 排最后：json 换成新的时，前两份必定已经就位，反过来的错配（json 新、模型旧）
//     不会出现，而那才是会让读侧静默算错位姿的方向
//   · 失败路径：正式 json 被删掉（删不掉时文案要求用户手动删，见 commitAssets 的 pJsonRemoved），读侧一律走
//     「训练摘要不存在」→「尚未训练」的明确报错路，**不会**拿旧重心配新模型——这一半才是真正完全不可见的
// 20260908 ZJH 临时名把 `.tmp` 插在**最后一个扩展名之前**（x.contours.hobj → x.contours.tmp.hobj），不是简单地
// 追加在末尾。原因是实测踩到的 HALCON 行为：`WriteObject` 的文件名若不以 `.hobj` 结尾，它会**自己补上** `.hobj`
// ——写 `x.contours.hobj.tmp` 实际落盘的是 `x.contours.hobj.tmp.hobj`，随后的改名必然失败（源文件根本不存在）。
// 保留原扩展名对另外两份资产也无害（.json 与 .gshm 都只按路径原样读写），因此三处统一用这一种命名
QString tmpPathOf(const QString& strPath) {
    const qsizetype nSlash = qMax(strPath.lastIndexOf(QLatin1Char('/')), strPath.lastIndexOf(QLatin1Char('\\')));   // 20260929 ZJH 最后一个路径分隔符
    const qsizetype nDot = strPath.lastIndexOf(QLatin1Char('.'));   // 20260929 ZJH 最后一个点（扩展名分界）
    if (nDot <= nSlash) return strPath + QStringLiteral(".tmp");   // 没有扩展名可插：退回「末尾追加」
    return strPath.left(nDot) + QStringLiteral(".tmp") + strPath.mid(nDot);  // 20261031 ZJH 把 .tmp 插在最后一个扩展名之前
}
// 20260908 ZJH 把临时文件提交为正式文件：Windows 的 QFile::rename 不覆盖已存在的目标，必须先删旧的；
// 任何一步失败都把 .tmp 删干净再返回 false，不在磁盘上留下半截垃圾让下一次训练更难查
// 20260908 ZJH 收尾波 C3：不要把这两步读成「原子提交」——remove 与 rename 之间正式文件是缺席的（详见
// tmpPathOf 上方那段）。这里保证的只是「不留半份内容」，不是「任一时刻都能读到一份完整文件」
bool commitTmpFile(const QString& strTmp, const QString& strFinal) {
    // 20261031 ZJH 旧的正式文件在却删不掉：清掉临时文件，失败
    if (QFile::exists(strFinal) && !QFile::remove(strFinal)) { QFile::remove(strTmp); return false; }
    // 20261031 ZJH 改名失败：清掉临时文件，失败
    if (!QFile::rename(strTmp, strFinal)) { QFile::remove(strTmp); return false; }
    return true;  // 20261031 ZJH 提交成功
}
// 20260908 ZJH SM 后续波 W1-3：把一批正式路径对应的 `.tmp` 逐个删掉；不存在就跳过，remove 失败也不报——
// 清理永远是尽力而为，绝不该反过来盖掉真正的失败原因。strAsset 为空串（assetStem 拿不到路径）时 tmpPathOf
// 会算出裸 ".tmp"，那是进程当前目录下的一个无关文件名，必须先挡掉
void dropTmpFiles(const QStringList& lstFinal) {
    // 20261031 ZJH 逐个正式路径
    for (const QString& strAsset : lstFinal) {
        if (strAsset.isEmpty()) continue;  // 20261031 ZJH 空路径：跳过（算出来会是裸 .tmp）
        const QString strTmp = tmpPathOf(strAsset);  // 20261031 ZJH 对应的临时名
        if (QFile::exists(strTmp)) QFile::remove(strTmp);  // 20261031 ZJH 在就删，删不掉不管
    }
}
// 20260908 ZJH SM 后续波 W1-3（验收记录 §7.1 遗留项收口）：三份资产的**事务式**提交。原先是「写一份、提交一份」，
// 中途失败会在盘上留下「新 .gshm + 旧 .model.json」这类错配组合；现在改成 train() 先把三份都写成 `.tmp`，
// 一份都不提交，全部写成功后才调本函数集中改名。
// 提交顺序固定 contours → gshm → model.json，**json 排最后**：读侧（本文件 loadModel/readModelJson 与界面
// 主线程的 loadTemplateArtifacts，当初是「检视」）都拿 json 当门——json 在，才认为「训练好了」；把它排最后，前两份就一定是先就位的，
// 读侧不会遇到「json 说有模型、模型文件还没换过来」。
// 任一提交失败时做两件事：① 把**还没提交**的那几份 `.tmp` 删掉（失败的那一份 commitTmpFile 自己已经删过，
// 对不存在的文件再 remove 一次是无害的 no-op）；② 把**正式的 `.model.json` 删掉**——已经改名成功的那几份没法
// 改回去（硬删只会连上一次训练的成果一起毁掉），于是盘上必然是「新旧混装」，而旧 json 里的训练域重心配新模型
// 会让读侧静默算出偏掉的位姿、一条错都不报。删掉 json，读侧走的是「训练摘要不存在」→「尚未训练」这条明明白白
// 报错的路：停线好过错判。
// 注：commitTmpFile 的失败可能发生在 remove(旧) 之前（盘上其实还是完整的旧三份）或 rename 之前（旧文件已经没了），
// 从返回值区分不出来，所以一律按「已经破坏」处理——代价是偶尔白扔一份其实还能用的旧模型，方向是安全的那一侧。
// lstFinal 必须按提交顺序给，且**最后一个**必须是 `<stem>.model.json`（失败时要删的就是它）
// 20260908 ZJH SM 后续波 W2-0（W1 评审 Minor 3）：新增出参 pJsonRemoved——返回 false 时告诉调用方「正式 json
// 现在是不是真的不在盘上了」。原先调用方的文案无条件写「已删除 <json>」，可 QFile::remove 明明会失败（被别的
// 进程占着、只读、路径上是个目录…），删不掉时那句话就是假的：用户以为读侧已经失效，其实旧摘要还在，下一次
// 训练再失败仍旧是「旧重心配新模型」。语义取「**已不在盘上**」而不是「remove 返回了 true」——首次训练时正式
// json 本来就不存在，那已经是期望状态，不该报成一次删除失败
bool commitAssets(const QStringList& lstFinal, QString* pFailedPath, bool* pJsonRemoved) {
    // 20260908 ZJH SM 后续波 W2-0（W1 评审 Minor 4）：把「最后一个必须是 .model.json」这条契约从注释升级成断言。
    // 失败分支删的是 lstFinal.back()，调用方哪天调换了顺序（比如为了先提交 json），删掉的就会是 .gshm 或
    // .contours.hobj——而 json 原样留着，正好是本函数极力要避免的那种错配，且不报任何错。Debug 下当场炸出来
    Q_ASSERT(!lstFinal.isEmpty() && lstFinal.back().endsWith(QLatin1String(".model.json")));
    // 20261031 ZJH 按给定顺序逐份提交
    for (int i = 0; i < lstFinal.size(); ++i) {
        if (commitTmpFile(tmpPathOf(lstFinal[i]), lstFinal[i])) continue;   // 这一份提交成功，继续下一份
        if (pFailedPath) *pFailedPath = lstFinal[i];   // 点名失败的是哪一份，文案里要用
        dropTmpFiles(lstFinal.mid(i));                 // 第 i 份起都还没提交，.tmp 一律清掉
        const QString strJson = lstFinal.back();       // 20261031 ZJH 正式摘要路径（约定在最后一个）
        // 正式 json 删掉（理由见上方）；删不掉时如实回报，由调用方改文案要求用户手动删
        const bool bGone = !QFile::exists(strJson) || QFile::remove(strJson);
        if (pJsonRemoved) *pJsonRemoved = bGone;       // 20261031 ZJH 告诉调用方摘要是否已不在盘上
        return false;  // 20261031 ZJH 提交失败
    }
    return true;       // 20261031 ZJH 三份都提交成功
}
// 20260929 ZJH 规范审查 P2-a：assetLockFor / normalizePathKey（连同 U1-d 终审 C1、修复轮 1 Minor 3、修复轮 2 那三段说明）
// 挪到 06检测工具/00公共/AssetLock.h——差分比对、灰度匹配、形变匹配原来各抄一份且都漏了键的规范化，四个算子现在共用这一份
// 20260907 ZJH 原点十字：两条 12 px 折线
QVector<abi::OverlayItem> originCross(double dRow, double dCol, abi::OverlayColor color) {
    // 20261031 ZJH 横线：中心左右各 6 px
    abi::OverlayItem h; h.kind = abi::OverlayKind::Polyline; h.color = color; h.pts = {QPointF(dCol - 6, dRow), QPointF(dCol + 6, dRow)};
    // 20261031 ZJH 竖线：中心上下各 6 px
    abi::OverlayItem v; v.kind = abi::OverlayKind::Polyline; v.color = color; v.pts = {QPointF(dCol, dRow - 6), QPointF(dCol, dRow + 6)};
    return {h, v};  // 20261031 ZJH 交出两条线
}
// 20260909 ZJH U1-d 终审 C2（新实例首次验证读到旧模型）：**建模输入的规范化 JSON**——它是 <stem>.model.json 里
// paramDigest 的原像，也是 loadModel 判「盘上这份模型是不是按当前这组参数训的」的唯一依据。
// 键集与 `ShapeMatchParams::modelBuildInputsDiffer`（ShapeMatchParams.cpp）比较的那一组**逐个对齐**，已核对无遗漏：
// ROI 四角 / maskFile / clutterFile / scaleMode 与六个缩放范围 / numLevels / contrast / contrastLow / minContrast /
// polarity / maxDeformation / originRow / originCol / clutterContrast / maxClutter。两者是同一条不变量的两半——
// 那个函数管「参数变了要不要作废**内存里**的模型」，这份摘要管「**盘上**那份能不能复用」，任何一处漏一个键，
// 都会留下一条静默复用旧模型的路。以后加建模期参数，两处必须同时加。
// 只收建模期键：refImage/modelFile 是**模型来源**（由 modelSourceDiffers 管），minScore/angleStart/greediness 这些
// 查找期键改了根本不需要重训——把它们算进摘要，第二个实例只给 modelFile（refImage 为空）就会被判成不匹配，
// 「一个实例训、另一个实例直接读盘复用」这条既有能力会当场废掉。
// 20260909 ZJH 顺带订正了摘要的口径：原先 paramDigest 取的是 `m_params.toJson()` 的 MD5（**整个**参数集），
// 但全仓库没有一处读它，所以那个口径从来没被验证过；现在它成了判据，必须收窄到建模输入
// 20260921 ZJH 金字塔层数：由**模型区短边**推出的写死公式（用户 09-21「减少参数」+「不能自动」）。
//
// 这一格是本算子最贵的一个坑，而且是实测出来的：用户现场手填 2，20 MP 图上查找 **11652 ms/帧**；
// 同一张图、同一块模型区，改成由本公式给的 6 层是 **13.7 ms**，分数两边都是 0.9836 ——
// 850 倍的时间没换到任何精度。参数表里一个不起眼的整数框，填错就是这个后果，而界面上零提示。
//
// 为什么是"写死"而不是"自动"：公式只看**用户自己画的那个框的短边**，不看图像内容。
// 同一个框在任何机器、任何图上都得到同一个数 —— 可预测、可复核、可由用户通过改框来控制。
// HALCON 的 'auto' 才是自动：它按图像内容现猜，在边缘极密的点阵图上只肯建 2 层
// （本仓 09-17 就为此写过一道兜底，但那道闸的判据是"用户没碰过这个参数"，手填过就跳过）。
//
// 16：一个模板在最顶层至少要剩 16 px 左右才认得出形状，再小就是噪声。
// 下限 3：太少层就是在接近原分辨率上暴力搜，正是 11.6 秒那个场景。
// 上限 6：HALCON 自己的实际上限也在这个量级，再高顶层提不出点会抛 #8510（下面有退让）。
int pyramidLevelsFor(const abi::ModelBox& roi) {
    // 20261031 ZJH 模型框短边（像素，含端点加 1）
    const double dShort = std::min(std::abs(roi.dR2 - roi.dR1), std::abs(roi.dC2 - roi.dC1)) + 1.0;
    if (dShort < 32.0) return 3;   // 小到 log2 会给出 ≤3 的，直接钳住，免得算出 0 或负数
    const int n = static_cast<int>(std::floor(std::log2(dShort / 16.0)));  // 20261031 ZJH 短边除以 16 后取以 2 为底的对数，向下取整
    return std::max(3, std::min(6, n));  // 20261031 ZJH 钳到 3 到 6 层
}

// 20260920 ZJH 摘要认 **spec** 而不是节点级那三个字段（多模板）。
// 起因：多模板下 N 个槽各自写一份 .model.json，而摘要原先一律按 m_params 算——于是 N 份摘要**逐字相同**，
// 且描述的不是各自那份模板（模型区在每个条目里，节点级那个 modelRoi 与它们无关）。
// 摘要文件里记着「这份模板的参考图」却配着一个节点级指纹，自相矛盾；真按它去复用会读回别人的模型。
// **向后兼容是这一步的前提**：单模板时调用方传的是 currentSpec()，它的三个字段逐字就是
// p.modelRoi()/p.maskFile()/p.clutterFile()，序列化结果**逐位不变** → 盘上所有老资产照旧匹配、一份都不会被判失配。
QJsonObject buildInputsJson(const ShapeMatchParams& p, const TrainSpec& spec) {
    const abi::ModelBox r = spec.roi;   // 训练区外接矩形：四个角都进摘要，挪一个像素也算换了模型（20261109 ZJH R1：转框记五键）
    QJsonObject o;              // 20261031 ZJH 摘要原像
    // 20261031 ZJH 模型框四角（20261109 ZJH R1：没转的框照旧写四角——老配方的指纹逐位不变、盘上老模型照旧复用；转了的写 rect2 五键，转一下就是换了模型）
    o.insert(QStringLiteral("roi"), r.rotated() ? QJsonObject::fromVariantMap(abi::modelBoxMap(r))
                                                : QJsonObject{{"r1", r.dR1}, {"c1", r.dC1}, {"r2", r.dR2}, {"c2", r.dC2}});
    o.insert(QStringLiteral("maskFile"), spec.strMaskFile);          // 掩模换了 = 训练域换了
    o.insert(QStringLiteral("clutterFile"), spec.strClutterFile);    // 负区域换了 = 模型带的 clutter 换了
    o.insert(QStringLiteral("scaleMode"), p.scaleMode());            // 以下六个缩放范围只在对应模式下生效，但一律入摘要（与 modelBuildInputsDiffer 同口径）
    o.insert(QStringLiteral("isoScaleMin"), p.isoScaleMin());        // 20261031 ZJH 等比缩放下限
    o.insert(QStringLiteral("isoScaleMax"), p.isoScaleMax());        // 20261031 ZJH 等比缩放上限
    o.insert(QStringLiteral("scaleRowMin"), p.scaleRowMin());        // 20261031 ZJH 行缩放下限
    o.insert(QStringLiteral("scaleRowMax"), p.scaleRowMax());        // 20261031 ZJH 行缩放上限
    o.insert(QStringLiteral("scaleColMin"), p.scaleColMin());        // 20261031 ZJH 列缩放下限
    o.insert(QStringLiteral("scaleColMax"), p.scaleColMax());        // 20261031 ZJH 列缩放上限
    // 20260921 ZJH 记**实际生效**的层数，不是参数里那个 0。缺省 0 的含义已从「交给 HALCON auto」
    // 变成「按模型区短边推出」（见 pyramidLevelsFor），两者给出的层数不同 ——
    // 若仍按 0 入摘要，盘上按旧口径训的模型会因为"摘要一样"而被复用，跑的却是另一套层数：
    // 同一个指纹对应两种模型，是最难查的一类错。记实际值之后老资产正确地失配、重训一次
    o.insert(QStringLiteral("numLevels"),
             p.numLevels() > 0 ? p.numLevels() : pyramidLevelsFor(spec.roi));
    o.insert(QStringLiteral("contrast"), p.contrast());              // = contrast_high
    o.insert(QStringLiteral("contrastLow"), p.contrastLow());        // 20261031 ZJH 低阈
    o.insert(QStringLiteral("minContrast"), p.minContrast());        // 20261031 ZJH 最小对比度
    o.insert(QStringLiteral("polarity"), p.polarity());              // → metric
    o.insert(QStringLiteral("maxDeformation"), p.maxDeformation());  // 20261031 ZJH 最大形变（像素）
    o.insert(QStringLiteral("originRow"), p.originRow());            // 原点偏移进摘要：它决定 base 的参考原点
    // 20260920 ZJH 原点十字**只在拖过时**进摘要（与纹理三键、轮廓六键逐字同一条理由）：
    // 缺省不写 → 盘上所有老资产的指纹一位不变，不会因为算子多了这个能力就被判失配而全量重训。
    // 它必须进摘要——十字架挪一下模型原点就变了，base 与 row/col 跟着变；不进摘要的话，
    // 换台机器只带 .gshm 过去会复用一份原点不对的模型，坐标整体偏而一条错都不报
    if (spec.bHasOrigin) {
        o.insert(QStringLiteral("tplOriginRow"), spec.dOriginRow);  // 20261031 ZJH 原点十字的行
        o.insert(QStringLiteral("tplOriginCol"), spec.dOriginCol);  // 20261031 ZJH 原点十字的列
    }
    o.insert(QStringLiteral("originCol"), p.originCol());           // 20261031 ZJH 原点偏移：列
    o.insert(QStringLiteral("clutterContrast"), p.clutterContrast());  // 20261031 ZJH 负区域对比度
    o.insert(QStringLiteral("maxClutter"), p.maxClutter());            // 20261031 ZJH 能接受的最大杂波分数
    // 20260917 ZJH 纹理模板三键**只在非缺省时**进摘要：缺省值不改变老资产的摘要，盘上所有模型不会因为加了键而被判「不匹配」
    if (p.textureMode() != QStringLiteral("auto")) o.insert(QStringLiteral("textureMode"), p.textureMode());
    if (p.templateSmooth() != 0) o.insert(QStringLiteral("templateSmooth"), p.templateSmooth());  // 20261031 ZJH 手填的模板平滑
    if (p.minSize() != 0) o.insert(QStringLiteral("minSize"), p.minSize());                       // 20261031 ZJH 手填的最小段长
    // 20260920 ZJH 从轮廓建模六键，同样**只在非缺省时**进摘要（与上面纹理三键逐字同一条理由）：
    // 缺省值不改变老资产的摘要，盘上已有的模型不会因为算子加了键就被判「不匹配」而全部重训。
    // 这六个键真真切切改变模型长什么样——不进摘要的话，换台机器只带 .gshm 过去、
    // 参数里却写着另一套轮廓筛选，loadModel 会认为「摘要对得上」而复用一份根本不是按这套参数训的模型
    if (p.modelSource() != QStringLiteral("image")) {
        o.insert(QStringLiteral("modelSource"), p.modelSource());  // 20261031 ZJH 建模来源
        // 20260920 ZJH 这四个只在轮廓档才影响模型，所以整组挂在 modelSource 之下一起进：
        // 图像档时它们是死参数，进摘要只会让一批老资产平白失配
        o.insert(QStringLiteral("edgeAlpha"), p.edgeAlpha());
        o.insert(QStringLiteral("edgeLow"), p.edgeLow());  // 20261031 ZJH 提轮廓的低阈
        o.insert(QStringLiteral("edgeHigh"), p.edgeHigh());  // 20261031 ZJH 提轮廓的高阈
        o.insert(QStringLiteral("minContourLen"), p.minContourLen());  // 20261031 ZJH 最短轮廓长度
        // 20260921 ZJH 幅值和是**训练期**筛选，改了它模型就不一样 —— 必须进指纹，
        // 否则换了门槛却拿旧模型接着跑，是最难查的一类错
        o.insert(QStringLiteral("minContourMag"), p.minContourMag());
        o.insert(QStringLiteral("keepLongest"), p.keepLongest());  // 20261031 ZJH 只保留最长的几条
    }
    return o;  // 20261031 ZJH 交出摘要原像
}
// 20260909 ZJH U1-d 终审 C2：上面那份 JSON 的 MD5，写进 .model.json 的 paramDigest、读回来逐字比较。
// QJsonDocument 序列化时键名按字典序输出，同一组参数在任何机器、任何插入顺序下都得到同一串十六进制；
// 用 MD5 不是为了抗攻击（这不是安全边界，只是「同不同」的指纹），是为了短到能直接躺在摘要文件里给人看
QString buildDigest(const ShapeMatchParams& p, const TrainSpec& spec) {
    // 20261031 ZJH 紧凑格式序列化后取 MD5，转成十六进制串
    return QString::fromLatin1(QCryptographicHash::hash(QJsonDocument(buildInputsJson(p, spec)).toJson(QJsonDocument::Compact), QCryptographicHash::Md5).toHex());
}
}
// 20260928 ZJH ⑤b P5b：找到的一个（原先是 run 里的局部结构，穴位分支要共用，挪成类的私有结构；字段含义见 run 里的注释）
struct ShapeMatchTool::Inst { double dRow, dCol, dAngle, dSr, dSc, dScore, dClutter; HalconCpp::HHomMat2D hoHom; QString strTpl; int nSlot = -1; };

// 20261031 ZJH 声明本节点写进结果表的全部输出字段：基准、首个实例的标量、逐实例列表、穴位三项与判定
QVector<abi::FieldDesc> ShapeMatchTool::outputFields() const {
    // 20261031 ZJH 基准坐标系，首个实例的位置、角度、分数、缩放、杂波分数，以及个数与找到
    return {field("base", "基准坐标系", QMetaType::UnknownType),
            field("row", "行", QMetaType::Double, "px"), field("col", "列", QMetaType::Double, "px"), field("angle", "角度", QMetaType::Double, "°"),
            field("score", "分数", QMetaType::Double), field("scaleRow", "行尺度", QMetaType::Double), field("scaleCol", "列尺度", QMetaType::Double),
            field("clutterScore", "杂波分数", QMetaType::Double), field("count", "个数", QMetaType::Int), field("found", "找到", QMetaType::Bool),
            // 20260920 ZJH 多模板：这一个实例是**哪个模板**匹到的。单模板时是空串。
            // 下游靠它分流——同一个工位上正面/反面两种来料，判定那一步要按模板名走不同的上下限
            field("templateName", "模板名", QMetaType::QString),
            listField("templateNames", "模板名（全部）", QMetaType::QString, "", "instance"),
            listField("rows", "行（全部）", QMetaType::Double, "px", "instance"), listField("cols", "列（全部）", QMetaType::Double, "px", "instance"),
            listField("angles", "角度（全部）", QMetaType::Double, "°", "instance"), listField("scores", "分数（全部）", QMetaType::Double, "", "instance"),
            listField("scaleRows", "行尺度（全部）", QMetaType::Double, "", "instance"), listField("scaleCols", "列尺度（全部）", QMetaType::Double, "", "instance"),
            // 20260928 ZJH ⑤b：逐实例杂波分数——逐个检测的「第 i 个视图」要它（clutterScore 标量只是第 1 个的）
            listField("clutterScores", "杂波分数（全部）", QMetaType::Double, "", "instance"),
            // 20260928 ZJH ⑤a P5：逐实例位姿（六元组，与 rows / cols 同序等长）——为将来逐实例展开铺路，本期没有消费方
            listField("bases", "位姿（全部）", QMetaType::QVariantList, "", "instance"),
            // 20260928 ZJH ⑤b P5b 固定穴位（R9）：各穴有没有料（instance 轴，按穴对齐）、有料穴数、穴位外——示教了穴位才写
            listField("cavityFilled", "各穴有料", QMetaType::Bool, "", "instance"),
            field("filled", "有料穴数", QMetaType::Int), field("outside", "穴位外", QMetaType::Int),
            field(abi::kFieldOk, "通过", QMetaType::Bool), listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap), listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}
// 20261031 ZJH 填的是旧版经典模型文件（.shm 结尾，不区分大小写）
bool ShapeMatchTool::isLegacyModelFile() const { return m_params.modelFile().endsWith(QStringLiteral(".shm"), Qt::CaseInsensitive); }
// 20261031 ZJH 单模板的资产主干名：模型文件优先，否则参考图，解析成实际路径后去掉最后一个扩展名
QString ShapeMatchTool::assetStem() const {
    // 20261031 ZJH 先选来源路径：有模型文件用它，否则用参考图
    const QString strBase = !m_params.modelFile().isEmpty() ? abi::resolveRecipePath(m_params.modelFile()) : abi::resolveRecipePath(m_params.refImage());
    if (strBase.isEmpty()) return QString();  // 20261031 ZJH 两个都没填：没有主干名
    // 20260907 ZJH 修复轮 1（Minor）：Windows 路径分隔符可能是 '\\'，只找 '/' 会在反斜杠路径下把 nSlash 算小，
    // 反斜杠之后、真正文件名之前的 '.' 被误当成扩展名分界点——用 qMax 兼容两种分隔符
    const qsizetype nSlash = qMax(strBase.lastIndexOf(QLatin1Char('/')), strBase.lastIndexOf(QLatin1Char('\\')));   // 20260929 ZJH 最后一个路径分隔符
    const qsizetype nDot = strBase.lastIndexOf(QLatin1Char('.'));   // 20260929 ZJH 最后一个点（扩展名分界）
    return nDot > nSlash ? strBase.left(nDot) : strBase;            // 20261031 ZJH 点在文件名里才去扩展名
}
// 20261031 ZJH 按一份训练输入算资产主干名，规则同上
QString ShapeMatchTool::assetStemOf(const TrainSpec& spec) {
    // 20260920 ZJH 与 assetStem() 逐字同一套规则，只是读的是 spec 而不是 m_params。
    // 两份实现必须同口径：写侧按它命名、读侧按它找，口径一偏盘上所有模型都会被判成找不到
    const QString strBase = !spec.strModelFile.isEmpty() ? abi::resolveRecipePath(spec.strModelFile)
                                                         : abi::resolveRecipePath(spec.strRefImage);
    if (strBase.isEmpty()) return QString();                        // 20261031 ZJH 两个都没填：没有主干名
    const qsizetype nSlash = qMax(strBase.lastIndexOf(QLatin1Char('/')), strBase.lastIndexOf(QLatin1Char('\\')));   // 20260929 ZJH 最后一个路径分隔符
    const qsizetype nDot = strBase.lastIndexOf(QLatin1Char('.'));   // 20260929 ZJH 最后一个点（扩展名分界）
    return nDot > nSlash ? strBase.left(nDot) : strBase;            // 20261031 ZJH 点在文件名里才去扩展名
}

// 20261031 ZJH 单模板的训练输入：由节点级参数现构
TrainSpec ShapeMatchTool::currentSpec() const {
    // 20260920 ZJH 单模板路径：这一份就是节点自己那四个字段。strName 留空 = 不设 model_identifier，
    // 与今天的行为逐字相同（只有多模板才需要标识，而标识一旦设了就要保证互不相同）
    TrainSpec spec;
    spec.strRefImage = m_params.refImage();  // 20261031 ZJH 参考图
    spec.strModelFile = m_params.modelFile();  // 20261031 ZJH 模型文件
    spec.roi = m_params.modelRoi();            // 20261031 ZJH 模型区域
    spec.strMaskFile = m_params.maskFile();    // 20261031 ZJH 掩模
    spec.strClutterFile = m_params.clutterFile();  // 20261031 ZJH 负区域
    return spec;  // 20261031 ZJH 交出训练输入
}

// 20261031 ZJH 读一个区域文件（掩模或负区域）：要求文件在、非空、整个落在参考图内。不合格返回假，pErr 点名是哪一种区域
bool ShapeMatchTool::loadRegionFile(const QString& strRel, const HalconCpp::HImage& ref, const char* szWhat, HalconCpp::HRegion* pOut, QString* pErr) const {
    const QString strPath = abi::resolveRecipePath(strRel);  // 20261031 ZJH 解析成实际路径
    // 20261031 ZJH 文件不在：报错
    if (!QFile::exists(strPath)) { if (pErr) *pErr = QCoreApplication::translate("ShapeMatchTool", "%1文件不存在：%2").arg(QCoreApplication::translate("ShapeMatchTool", szWhat), strPath); return false; }
    pOut->ReadRegion(strPath.toStdString().c_str());         // 20261031 ZJH read_region：读区域
    double dR = 0, dC = 0;  // 20261031 ZJH 重心出参（这里只用返回的面积）
    // 20261031 ZJH 面积为 0：区域是空的
    if (pOut->AreaCenter(&dR, &dC) <= 0) { if (pErr) *pErr = QCoreApplication::translate("ShapeMatchTool", "%1为空：%2").arg(QCoreApplication::translate("ShapeMatchTool", szWhat), strPath); return false; }
    // 20260907 ZJH 区域必须整个落在参考图内：与全图矩形做差，剩下面积 > 0 就是画到图外了
    HalconCpp::HRegion full;
    // 20261031 ZJH 整幅参考图的矩形
    full.GenRectangle1(0.0, 0.0, static_cast<double>(ref.Height().L() - 1), static_cast<double>(ref.Width().L() - 1));
    // 20261031 ZJH 扣掉全图后还剩面积：区域画到图外了
    if (pOut->Difference(full).AreaCenter(&dR, &dC) > 0) { if (pErr) *pErr = QCoreApplication::translate("ShapeMatchTool", "%1超出参考图：%2").arg(QCoreApplication::translate("ShapeMatchTool", szWhat), strPath); return false; }
    return true;  // 20261031 ZJH 区域可用
}
// 20261031 ZJH 把节点的训练期参数写进一个还没训练的模型：层数、优化、极性、对比度、缩放范围与形变
void ShapeMatchTool::applyTrainParams(const HalconCpp::HShapeModel& model) const {
    // 20260921 ZJH numLevels 仍在规格里（移进了 Hidden 档，键与值都留着），但它的含义变了：
    //   · 0（缺省，绝大多数节点）→ 走上面那条**写死公式**，不再交给 HALCON 的 'auto'；
    //   · 非 0 → 用户在方案文件里刻意写过，照他的来（控制权没丢，只是从"随手可填"变成"要刻意去改"）。
    // 这个数会进摘要（buildInputsJson 里的 numLevels 一直在），所以老资产按旧层数训的会失配、重训一次 ——
    // 那正是要的：用户现场那份按 2 层训的模型，本来就该被这次升级换掉
    setParam(model, "num_levels", autoOr(m_params.numLevels() > 0 ? m_params.numLevels()
                                                                  : pyramidLevelsFor(m_params.modelRoi())));
    setParam(model, "optimization", HalconCpp::HTuple("auto"));  // 20261031 ZJH 点约简交给 HALCON 自动
    // 20261031 ZJH 极性度量（use_polarity 等）
    setParam(model, "metric", HalconCpp::HTuple(m_params.polarity().toUtf8().constData()));
    // 20260907 ZJH 经典单值 Contrast 等于「低阈 = 高阈」；旧方案只有 contrast 时沿用这个语义，别让低阈悄悄变成 auto
    const int nLow = m_params.contrastLow() > 0 ? m_params.contrastLow() : m_params.contrast();
    setParam(model, "contrast_high", autoOr(m_params.contrast()));  // 20261031 ZJH 高阈，0 = 自动
    setParam(model, "contrast_low", autoOr(nLow));                  // 20261031 ZJH 低阈，0 = 自动
    setParam(model, "min_contrast", autoOr(m_params.minContrast()));  // 20261031 ZJH 最小对比度，0 = 自动
    // 20261031 ZJH 等比缩放：下发等比范围
    if (m_params.scaleMode() == QStringLiteral("iso")) {
        setParam(model, "iso_scale_min", HalconCpp::HTuple(m_params.isoScaleMin()));  // 20261031 ZJH 等比缩放下限
        setParam(model, "iso_scale_max", HalconCpp::HTuple(m_params.isoScaleMax()));  // 20261031 ZJH 等比缩放上限
    } else if (m_params.scaleMode() == QStringLiteral("aniso")) {                     // 20261031 ZJH 各向异性缩放：行列各自的范围
        setParam(model, "scale_row_min", HalconCpp::HTuple(m_params.scaleRowMin()));  // 20261031 ZJH 行缩放下限
        setParam(model, "scale_row_max", HalconCpp::HTuple(m_params.scaleRowMax()));  // 20261031 ZJH 行缩放上限
        setParam(model, "scale_column_min", HalconCpp::HTuple(m_params.scaleColMin()));  // 20261031 ZJH 列缩放下限
        setParam(model, "scale_column_max", HalconCpp::HTuple(m_params.scaleColMax()));  // 20261031 ZJH 列缩放上限
    }
    // 20261031 ZJH 允许的最大形变（像素）
    setParam(model, "max_deformation", HalconCpp::HTuple(static_cast<Hlong>(m_params.maxDeformation())));
}
// 20261031 ZJH 查找期参数写进当前装着的每一个模型
void ShapeMatchTool::applySearchParams() const {
    // 20260920 ZJH 多模板：**每一个槽都要写**。通用 API 的查找参数住在模型里，
    // 漏掉哪一个，那个模板就一直按上一次的值在找——分数限、角度范围、查找个数全是这样，
    // 而且界面上显示的是新值，现场看不出任何异样。没有槽时（单模板）照旧只写 m_model
    if (m_slots.isEmpty()) { applySearchParamsTo(m_model); return; }
    for (const ModelSlot& sl : m_slots) applySearchParamsTo(sl.model);  // 20261031 ZJH 多模板：逐槽写
}
// 20260920 ZJH 原点十字 → 模型（用户 09-20：「增加一个可以拖动的十字架，定位成功了输出十字架的坐标
// 就好了，这样不管几个模板只要定位成功都能输出同一个像素坐标」）。
//
// 为什么这件事能解决"多模板共用一个坐标系"：HALCON 返回的 row/column 是**模型原点**在当前图里的落点，
// hom_mat_2d 锚的也是这个原点。N 份模板的十字架放在同一个物理点 → N 个 hom 彼此重合 →
// 无论这一帧是谁匹到的，输出坐标与基准系都一样。这比"请在每张变体照片上框同一个特征"强在哪：
// 框是用来圈特征的、它的位置由特征形状决定；十字架是**专门用来对齐的**，用户拖得到、看得见、可复核。
//
// 换算：HALCON 的 origin_row/origin_column 是**相对训练域质心**的偏移（缺省 0 = 原点在质心），
// 而十字架存的是参考图里的绝对坐标，所以 offset = 十字架 − 质心。
// 没拖过十字架时一个字都不变：仍旧下发节点级的 originRow/originCol，参考点仍旧是 质心 + 那个偏移。
void ShapeMatchTool::applyOriginTo(const HalconCpp::HShapeModel& model, const TrainSpec& spec,
                                   double dCentRow, double dCentCol, double dDefRow, double dDefCol, double* pRefRow, double* pRefCol) const {
    // 20261031 ZJH 行偏移：拖过十字架按十字架减重心，否则用节点级偏移
    const double dOffRow = spec.bHasOrigin ? spec.dOriginRow - dCentRow : m_params.originRow();
    // 20261031 ZJH 列偏移，同上
    const double dOffCol = spec.bHasOrigin ? spec.dOriginCol - dCentCol : m_params.originCol();
    // 参考点 = 质心 + 偏移。拖过十字架时它**逐字等于十字架的坐标**（质心被抵消掉），
    // 这正是 base 与 row/col 想要的那个点
    const double dRefRow = dCentRow + dOffRow;   // 20261103 ZJH 参考点行（两种建模一样）
    const double dRefCol = dCentCol + dOffCol;   // 20261103 ZJH 参考点列
    // 20261103 ZJH HALCON 的 origin_row / origin_column 是相对**模型自己的缺省参考点**的偏移：从图像建模那个点就是训练域重心（原来的写法），
    // 从轮廓建模是轮廓外接矩形中心——原来一律按重心下发，从轮廓时参考点偏到外接矩形中心那边，基准与下游框整体挪走（11-03 真界面走查踩到）
    setParam(model, "origin_row", HalconCpp::HTuple(dRefRow - dDefRow));     // 20261031 ZJH 下发行偏移（20261103 ZJH 相对模型缺省参考点）
    setParam(model, "origin_column", HalconCpp::HTuple(dRefCol - dDefCol));  // 20261031 ZJH 下发列偏移（同上）
    if (pRefRow) *pRefRow = dRefRow;
    if (pRefCol) *pRefCol = dRefCol;  // 20261031 ZJH 参考点列
}

// 20261031 ZJH 把查找期参数写进指定的模型：角度窗、最低分数、个数、重叠、贪婪度、亚像素与超时
void ShapeMatchTool::applySearchParamsTo(const HalconCpp::HShapeModel& model) const {
    const double dStart = m_params.angleStartDeg() * kPi / 180.0;  // 20261031 ZJH 起始角（度转弧度）
    setParam(model, "angle_start", HalconCpp::HTuple(dStart));     // 20261031 ZJH 起始角
    setParam(model, "angle_end", HalconCpp::HTuple(dStart + m_params.angleExtentDeg() * kPi / 180.0));   // 通用 API 叫 angle_end，不是 extent
    setParam(model, "min_score", HalconCpp::HTuple(m_params.minScore()));  // 20261031 ZJH 查找最低分数
    // 20261031 ZJH 最多找几个
    setParam(model, "num_matches", HalconCpp::HTuple(static_cast<Hlong>(m_params.numMatches())));
    setParam(model, "max_overlap", HalconCpp::HTuple(m_params.maxOverlap()));  // 20261031 ZJH 允许的最大重叠
    setParam(model, "greediness", HalconCpp::HTuple(m_params.greediness()));   // 20261031 ZJH 贪婪度（0 彻底，1 最快）
    // 20261031 ZJH 亚像素精化方式
    setParam(model, "subpixel", HalconCpp::HTuple(m_params.subpixel().toUtf8().constData()));
    // 20260921 ZJH **0 不再是"不限"，而是自动兜底 10 秒**（用户 09-21：各向异性缩放 + 相似度 0.5 +
    // 整幅搜索区，find 进去 55 秒没回来，界面只能黑着等，最后只能强关进程）。
    // 一个工业视觉节点没有"允许无限期不返回"这种正确用法：卡住的一帧和找不到的一帧，对产线是同一件事，
    // 而前者还额外堵死了界面。真需要更久就把这个键显式设大（上限 60 s，够任何合理场景）。
    // 键名、类型、0..60000 的上下界一个字都没动——ParamSignature 只签 类型|下界|上界，语义变化不触发停线
    static constexpr Hlong kAutoTimeoutMs = 10000;
    // 20261031 ZJH 超时：0 按自动 10 秒，否则用填的毫秒数
    setParam(model, "timeout", HalconCpp::HTuple(m_params.timeoutMs() > 0 ? static_cast<Hlong>(m_params.timeoutMs()) : kAutoTimeoutMs));
}
// 20261031 ZJH 把这一份模板的训练摘要写到临时文件：训练输入、重心、原点、读回的估计参数、训练实际用的值与建模输入指纹。失败返回假并写 pErr
bool ShapeMatchTool::writeModelJsonTmp(const TrainSpec& spec, const QString& strStem, double dCentRow, double dCentCol, QString* pErr) const {
    // 20260920 ZJH 多模板：摘要记的必须是**这一份模板**的参考图/区域/掩模，不是节点级那四个字段。
    // 单模板时 spec 由 currentSpec() 现构、两者逐字相同；多模板时每份资产各记各的，
    // loadModel 读回来比对的也是各自那一份——记成节点级的会让 N 份摘要全都指向同一张参考图，
    // 换台机器只带资产过去时，loadModel 会拿错的参考图去判"是不是同一张"
    const abi::ModelBox r = spec.roi;   // 20261031 ZJH 这一份的模型框（20261109 ZJH R1：能转）
    QJsonObject o;  // 20261031 ZJH 摘要内容
    o.insert(QStringLiteral("refImage"), spec.strRefImage);  // 20261031 ZJH 这一份的参考图
    o.insert(QStringLiteral("maskFile"), spec.strMaskFile);  // 20261031 ZJH 掩模
    o.insert(QStringLiteral("clutterFile"), spec.strClutterFile);  // 20261031 ZJH 负区域
    // 20261031 ZJH 模型框四角（20261109 ZJH R1：转了的写 rect2 五键——模板窗格按它画斜框；没转的照旧四角，老摘要逐字不变）
    o.insert(QStringLiteral("roi"), r.rotated() ? QJsonObject::fromVariantMap(abi::modelBoxMap(r))
                                                : QJsonObject{{"r1", r.dR1}, {"c1", r.dC1}, {"r2", r.dR2}, {"c2", r.dC2}});
    // 20261031 ZJH 训练域重心（20261109 ZJH R1：准确说是「原点偏移的基准」——没转的框就是训练域重心（老口径），转了的框钉在框中心，
    // 见 train() 里 dCentRow 的注；读侧（本算子 loadModel、模板窗格、模板页）一律按「基准 + 偏移 = 参考点」用，口径不变）
    o.insert(QStringLiteral("domainCentroidRow"), dCentRow);       // 20261031 ZJH 训练域重心行
    o.insert(QStringLiteral("domainCentroidCol"), dCentCol);       // 20261031 ZJH 训练域重心列
    o.insert(QStringLiteral("originRow"), m_params.originRow());   // 20261031 ZJH 节点级原点偏移：行
    o.insert(QStringLiteral("originCol"), m_params.originCol());   // 20261031 ZJH 节点级原点偏移：列
    // 20260907 ZJH 裁定 R3：训练后读回的是估计值（'auto' 已被替换成数）
    o.insert(QStringLiteral("contrastLow"), m_model.GetGenericShapeModelParam(HalconCpp::HTuple("contrast_low"))[0].D());
    // 20261031 ZJH 读回的高阈
    o.insert(QStringLiteral("contrastHigh"), m_model.GetGenericShapeModelParam(HalconCpp::HTuple("contrast_high"))[0].D());
    // 20261031 ZJH 读回的最小对比度
    o.insert(QStringLiteral("minContrast"), m_model.GetGenericShapeModelParam(HalconCpp::HTuple("min_contrast"))[0].D());
    // 20261031 ZJH 读回的金字塔层数
    o.insert(QStringLiteral("numLevels"), static_cast<qint64>(m_model.GetGenericShapeModelParam(HalconCpp::HTuple("num_levels"))[0].L()));
    // 20260917 ZJH 纹理模板：查找侧要按 smoothApplied 平滑输入图（只给 modelFile 的实例靠它）；textureMode/minSizeApplied 给检视信息行看
    o.insert(QStringLiteral("smoothApplied"), m_nSmoothApplied);
    o.insert(QStringLiteral("textureMode"), m_bTextureMode);  // 20261031 ZJH 这次训练走没走纹理模式
    // 20261031 ZJH 训练后读回的最小段长（auto 已换成数）
    o.insert(QStringLiteral("minSizeApplied"), static_cast<qint64>(m_model.GetGenericShapeModelParam(HalconCpp::HTuple("min_size"))[0].D()));
    // 20261026 ZJH P2-t1：模板页「自动值」读回的另几项（不进摘要 paramDigest：只来自建模输入，加键不触发重训、不动复用）
    if (m_trainApplied.dMinContourLen > 0.0) {   // 20261026 ZJH 从轮廓建模才有
        o.insert(QStringLiteral("minContourLenApplied"), m_trainApplied.dMinContourLen);  // 20261031 ZJH 实际用的最短轮廓长度
        o.insert(QStringLiteral("minContourMagApplied"), m_trainApplied.dMinContourMag);  // 20261031 ZJH 实际用的幅值和门槛
        o.insert(QStringLiteral("minContourMagAuto"), m_trainApplied.bMinContourMagAuto);  // 20261031 ZJH 幅值和是不是自动档
    }
    o.insert(QStringLiteral("angleStepApplied"), m_trainApplied.dAngleStepDeg);   // 20261026 ZJH 度
    o.insert(QStringLiteral("pointsBottom"), m_trainApplied.nPointsBottom);       // 20261031 ZJH 首层点数
    o.insert(QStringLiteral("pointsTop"), m_trainApplied.nPointsTop);             // 20261031 ZJH 顶层点数
    o.insert(QStringLiteral("trainMs"), m_trainApplied.nTrainMs);                 // 20261031 ZJH 训练耗时（毫秒）
    // 20261103 ZJH 模板提取 = 自动：这次实际走了哪条、碎段占比（百分数）。只在自动档写——别的档摘要逐字不变
    // 20261103 ZJH 从轮廓训的模型自己的缺省参考点（读回时下发原点要用）
    if (m_trainApplied.bXldTemplate) {
        o.insert(QStringLiteral("tplDefaultRow"), m_trainApplied.dTplDefRow);
        o.insert(QStringLiteral("tplDefaultCol"), m_trainApplied.dTplDefCol);
    }
    // 20261105 ZJH P6-3 负区域为让开轮廓扣过：写宽度（与整块让掉）；没扣过不写（摘要逐字不变）
    if (m_trainApplied.nClutterTrimPx > 0) {
        o.insert(QStringLiteral("clutterTrimPx"), m_trainApplied.nClutterTrimPx);
        if (m_trainApplied.bClutterDropped) o.insert(QStringLiteral("clutterDropped"), true);
    }
    if (!m_trainApplied.strSourceApplied.isEmpty()) {
        o.insert(QStringLiteral("modelSourceApplied"), m_trainApplied.strSourceApplied);       // 20261103 ZJH contour / image
        o.insert(QStringLiteral("autoShortPct"), m_trainApplied.dAutoShortShare * 100.0);     // 20261103 ZJH 碎段点数占比（%）
    }
    // 20261031 ZJH 训练时刻（ISO 格式）
    o.insert(QStringLiteral("trainedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
    // 20260909 ZJH U1-d 终审 C2：摘要改由 buildDigest 统一算（原先在这里内联 m_params.toJson 的 MD5）。写侧与读侧
    // （loadModel）必须用同一个函数，否则两边口径一偏，盘上所有模型都会被判成不匹配、每次加载都强制重训
    o.insert(QStringLiteral("paramDigest"), buildDigest(m_params, spec));   // 20260920 ZJH 多模板：写**这一份模板**的指纹
    // 20260908 ZJH 终审 I2：写 <path>.tmp 而不是直接写目标——失败文案里仍然点名**正式路径**（用户关心的是那个文件，
    // 不是内部的临时名），所以下面三处消息统一用 strFinal 而不是 f.fileName()
    // 20260908 ZJH SM 后续波 W1-3：本函数只负责**写 .tmp**，改名交给 train() 里的 commitAssets 与另外两份一起做
    // （函数名也从 writeModelJson 改成 writeModelJsonTmp，免得读的人以为正式文件在这里就已经落定了）
    const QString strFinal = modelJsonPathOf(strStem);
    QFile f(tmpPathOf(strFinal));  // 20261031 ZJH 打开的是临时名
    // 20261031 ZJH 临时文件打不开：失败，文案点名正式路径
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) { if (pErr) *pErr = QCoreApplication::translate("ShapeMatchTool", "写训练摘要失败：%1").arg(strFinal); return false; }
    // 20260907 ZJH 修复轮 1（Minor）：磁盘满/权限被收回等情况下 write() 可能只写一部分而不报错（返回值 < 待写字节数），
    // 不查返回值会把半份 JSON 当成功——之后 loadModel() 再读到的是截断文件，报错会很远、很难查到这里。flush() 逼落盘再确认
    const QByteArray ba = QJsonDocument(o).toJson(QJsonDocument::Indented);
    const qint64 nWritten = f.write(ba);  // 20261031 ZJH 实际写进去的字节数
    // 20261031 ZJH 没写全或刷不下盘：关掉、删掉半份临时文件并报错
    if (nWritten != ba.size() || !f.flush()) { f.close(); QFile::remove(f.fileName()); if (pErr) *pErr = QCoreApplication::translate("ShapeMatchTool", "写训练摘要失败（磁盘空间或权限）：%1").arg(strFinal); return false; }
    f.close();   // 20260908 ZJH 必须先关掉句柄再改名：Windows 上文件被本进程打开着 rename 会失败（改名在 commitAssets 里做）
    return true;  // 20261031 ZJH 临时摘要写好
}
// 20260909 ZJH U1-d 终审 C2：多一个出参 pDigest —— 摘要文件里记的 paramDigest（建模输入的 MD5），由调用方
// （loadModel）与当前参数现算的 buildDigest 比对。**缺这个键时返回空串而不是报错**：老资产（本次修复之前训的）
// 里根本没有这个键，无从证明模型与当前参数配套，交给 loadModel 按「不匹配」处理（按旧口径算的那种键是**有值**的，
// 只是与新口径不相等，同样落在 loadModel 的不匹配分支）。文件本身的缺键校验（重心）保持原样不动
// 20260909 ZJH C1/C2 修复轮 1（Important 1）：再多一个出参 pRefImage —— 训练这份模型时用的参考图（写侧
// writeModelJsonTmp 早就记了这个键）。loadModel 拿它挡住「换了参考图却照旧复用旧模型」那条静默路径
bool ShapeMatchTool::readModelJson(double* pCentRow, double* pCentCol, QString* pDigest, QString* pRefImage, int* pSmoothApplied, QString* pErr) const {
    // 20260920 ZJH 单模板入口：主干名就是 assetStem()，行为与今天逐字相同
    return readModelJsonOf(assetStem(), pCentRow, pCentCol, pDigest, pRefImage, pSmoothApplied, pErr);
}
// 20261105 ZJH P6 评审 1 见头文件（摘要读不出 = 假）
bool ShapeMatchTool::clutterDroppedOf(const QString& strStem) {
    QFile f(modelJsonPathOf(strStem));   // 20261105 ZJH 这一份的摘要文件
    if (!f.open(QIODevice::ReadOnly)) return false;
    return QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("clutterDropped")).toBool();
}
// 20261031 ZJH 按主干名读训练摘要：取训练域重心（必须有），再按需回吐指纹、参考图与平滑尺寸。文件打不开或缺重心返回假
bool ShapeMatchTool::readModelJsonOf(const QString& strStem, double* pCentRow, double* pCentCol, QString* pDigest,
                                     QString* pRefImage, int* pSmoothApplied, QString* pErr, double* pDefRow, double* pDefCol) {
    QFile f(modelJsonPathOf(strStem));  // 20261031 ZJH 这一份的摘要文件
    // 20261031 ZJH 打不开：摘要不存在
    if (!f.open(QIODevice::ReadOnly)) { if (pErr) *pErr = QCoreApplication::translate("ShapeMatchTool", "训练摘要不存在：%1").arg(f.fileName()); return false; }
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();  // 20261031 ZJH 整个读进来解析成对象
    // 20261031 ZJH 缺重心键：没法定原点，报错
    if (!o.contains(QStringLiteral("domainCentroidRow")) || !o.contains(QStringLiteral("domainCentroidCol"))) { if (pErr) *pErr = QCoreApplication::translate("ShapeMatchTool", "训练摘要缺重心：%1").arg(f.fileName()); return false; }
    *pCentRow = o.value(QStringLiteral("domainCentroidRow")).toDouble();         // 20261031 ZJH 训练域重心行
    *pCentCol = o.value(QStringLiteral("domainCentroidCol")).toDouble();         // 20261031 ZJH 训练域重心列
    if (pDigest) *pDigest = o.value(QStringLiteral("paramDigest")).toString();   // 键不在 = 空串 = 视为不匹配
    if (pRefImage) *pRefImage = o.value(QStringLiteral("refImage")).toString();  // 键不在 = 空串 = 与任何非空参考图都不相等
    if (pSmoothApplied) *pSmoothApplied = o.value(QStringLiteral("smoothApplied")).toInt(0);   // 20260917 ZJH 老资产缺键 = 0 = 不平滑
    // 20261103 ZJH 模型自己的缺省参考点：从轮廓训的记了 tplDefaultRow / Col；没记（从图像训的、老资产）= 训练域重心
    const bool bTplDef = o.contains(QStringLiteral("tplDefaultRow")) && o.contains(QStringLiteral("tplDefaultCol"));
    if (pDefRow) *pDefRow = bTplDef ? o.value(QStringLiteral("tplDefaultRow")).toDouble() : *pCentRow;
    if (pDefCol) *pDefCol = bTplDef ? o.value(QStringLiteral("tplDefaultCol")).toDouble() : *pCentCol;
    return true;  // 20261031 ZJH 读成功
}
// 20260921 ZJH 沿轮廓累加梯度幅值（'response'），低于门槛的整条扔掉。
// 对标华睿 VisionPLUS 的 SetTotalGradMagThre（它的界面标签就叫「幅值和」，缺省 500）。
//
// **自动档为什么不按最短长度推**：第一版我写成 `2 × 最短长度 × 低阈`，闸门立刻照出了错——
// 「最短长度 40 → 198 点，放宽到 5 → 还是 198 点」。门槛跟着那个钮等比例缩放，
// 等于把「最短轮廓长度」变成了哑钮：用户拖它，模型一个点都不变。
// 一个看得见却不起作用的钮，比没有这个钮更糟。
//
// 现在的自动档**与长度正交**：按「平均幅值 ≥ 1.5 × 轮廓低阈」卡。
// 道理直白——低阈管的是"单点最低要多亮"，而一条真边的**平均**亮度应当明显高过那条底线；
// 纹理碎边恰恰是全程贴着底线过来的。1.5 倍是那条线的位置。
// 它不看图像统计量、不随长度漂移，同一条轮廓在哪张图上都是同一个判定（与金字塔层数公式同一条原则，
// 用户 09-21「不能自动」）。
// 用户显式填了非 0 时，那个数按**绝对幅值和**理解（华睿口径），不再做长度归一。
double ShapeMatchTool::perPointMagnitude() const {
    return 1.5 * m_params.edgeLow();   // 20261026 ZJH 自动档每点门槛（理由见 selectByMagnitude 上方）
}

// 20261031 ZJH 最短轮廓长度：手填就用手填的，0 = 自动 = 模型框周长的 1/20（至少 5）
double ShapeMatchTool::minContourLenFor(const abi::ModelBox& roi) const {
    // 20260920 ZJH 最短长度：0 = 自动按**模型区域周长的 1/20** 定。
    // 绝不写死像素数——换个镜头倍率或换台相机分辨率，写死的阈值当场失效，
    // 而"碎段相对整条轮廓有多短"这个比例是跟着件走的，换设备也成立
    if (m_params.minContourLen() > 0.0) return m_params.minContourLen();   // 20261026 ZJH 手填的照用
    const double dPerimeter = 2.0 * ((roi.dR2 - roi.dR1) + (roi.dC2 - roi.dC1));   // 20261026 ZJH 这一份模型框的周长
    return std::max(5.0, dPerimeter / 20.0);   // 20261026 ZJH 交回自动值
}

// 20261031 ZJH 幅值和筛：逐条轮廓累加边缘响应，低于门槛的整条扔掉。取不到响应的放行，全被筛掉时返回空
HalconCpp::HXLDCont ShapeMatchTool::selectByMagnitude(const HalconCpp::HXLDCont& sel) const {
    const double dAbs = m_params.minContourMag();   // > 0 = 绝对门槛；0 = 走下面的自动档
    const bool   bAuto = (dAbs <= 0.0);             // 20261031 ZJH 自动档（每点门槛）
    // 自动档的每点门槛。低阈本身为 0（理论上被 varMin=1 挡住，这里仍防一手）时无基准可挂，不筛
    const double dPerPt = perPointMagnitude();
    if (bAuto && dPerPt <= 0.0) return sel;         // 20261031 ZJH 自动档却没有基准：不筛

    const Hlong nCount = sel.CountObj();    // 20261031 ZJH 轮廓条数
    HalconCpp::HTuple htKeep;               // 20261031 ZJH 留下的轮廓下标（1 起）
    for (Hlong i = 1; i <= nCount; ++i) {   // select_obj 是 **1 起**下标
        double dSum = 0.0;                  // 20261031 ZJH 这一条的幅值和
        Hlong  nPts = 0;                    // 20261031 ZJH 这一条的点数
        try {  // 20261031 ZJH 取属性要碰 HALCON，取不到就放行
            // get_contour_attrib_xld 一次只认**一条**轮廓，所以要逐条取出来
            const HalconCpp::HTuple htResp =
                sel.SelectObj(i).GetContourAttribXld(HalconCpp::HTuple("response"));
            nPts = htResp.Length();  // 20261031 ZJH 点数
            for (Hlong k = 0; k < nPts; ++k) dSum += htResp[k].D();  // 20261031 ZJH 累加每点的响应
        } catch (HalconCpp::HException&) {  // 20261031 ZJH 这条取不到响应
            // 20260921 ZJH 取不到 response（例如这批轮廓不是 edges_sub_pix 产的）：**放行**，不是丢弃。
            // 筛选器拿不到判据时应当弃权，把东西留给下游，而不是替用户做减法
            htKeep.Append(HalconCpp::HTuple(i));
            continue;
        }
        if (nPts == 0) { htKeep.Append(HalconCpp::HTuple(i)); continue; }   // 空轮廓：同上，弃权
        // 自动档按点数归一（edges_sub_pix 的边缘点间距约 1 px，点数即长度的良好代理）；
        // 显式档直接比绝对和
        const double dNeed = bAuto ? dPerPt * static_cast<double>(nPts) : dAbs;
        if (dSum >= dNeed) htKeep.Append(HalconCpp::HTuple(i));  // 20261031 ZJH 够门槛就留下
    }
    if (htKeep.Length() == 0) return HalconCpp::HXLDCont();   // 全军覆没：交给调用方那道"退回未筛"的闸
    if (htKeep.Length() == nCount) return sel;                // 一条没筛掉：省一次 select_obj
    return sel.SelectObj(htKeep);  // 20261031 ZJH 只取留下的那些
}

// 20261031 ZJH 从轮廓建模用的轮廓：训练域里提亚像素边缘，再按最短长度、幅值和与保留条数三道筛。筛空了退回未筛的那一份
HalconCpp::HXLDCont ShapeMatchTool::selectContours(const HalconCpp::HImage& src, const HalconCpp::HRegion& domain, const abi::ModelBox& roi) const {
    // 20260920 ZJH 只在训练域里提：域外的边缘一条都不该进模型，而且 20 MP 全图提一遍纯属白跑
    const HalconCpp::HXLDCont all = src.ReduceDomain(domain).EdgesSubPix(
        HalconCpp::HString("canny"), m_params.edgeAlpha(),
        HalconCpp::HTuple(m_params.edgeLow()), HalconCpp::HTuple(m_params.edgeHigh()));
    if (all.CountObj() == 0) return all;            // 20261031 ZJH 一条都没提出来：原样交回

    const double dMinLen = minContourLenFor(roi);   // 20261026 ZJH P2-t1 评审 M1：最短长度（规则见 minContourLenFor；按这一份的框）
    // 20261031 ZJH 按轮廓长度筛：不短于最短长度
    HalconCpp::HXLDCont sel = all.SelectShapeXld(HalconCpp::HString("contlength"),
                                                 HalconCpp::HString("and"), dMinLen, 1.0e9);
    // 20260920 ZJH 筛空了就退回**未筛**的那一份，而不是把空的喂给训练。
    // 训练拿到空轮廓会抛 #8510（提不出足够的边缘点），用户看到的是一句与他操作对不上的话；
    // 退回去至少还能训出个模型，随后的点数统计与纹理提示会告诉他"筛得太狠了"
    if (sel.CountObj() == 0) return all;

    // 20260921 ZJH **幅值和筛**（用户 09-21 批准的 P3；对标华睿 VisionPLUS 的 SetTotalGradMagThre）。
    // 为什么长度筛掉不了的它能筛掉：长度只问"有多长"、低阈只问"单点够不够亮"，
    // 而纹理碎边常常是**又短又弱** —— 两个弱筛各自放行，乘起来才拦得住。
    // edges_sub_pix 已经给每个边缘点挂好了 'response'（文档原文 "Edge amplitude (gradient magnitude)"），
    // 直接取出来沿轮廓求和即可，不必自己再去图上采样
    sel = selectByMagnitude(sel);
    if (sel.CountObj() == 0) return all;   // 同上：筛空了退回去，绝不把空的喂给训练

    const int nKeep = m_params.keepLongest();  // 20261031 ZJH 只保留最长的几条，0 = 不限
    // 20261031 ZJH 设了上限且条数超了：按长度取前 N 条
    if (nKeep > 0 && sel.CountObj() > nKeep) {
        // 20260920 ZJH 按长度降序排，取前 N 条。sort_contours_xld 的 SortMode 取 'contlength'，
        // Order 取 'false'（HALCON 的口径：'true' = 升序，'false' = 降序）
        const HalconCpp::HXLDCont sorted = sel.SortContoursXld(HalconCpp::HString("contlength"),
                                                               HalconCpp::HString("false"),
                                                               HalconCpp::HString("row"));
        HalconCpp::HTuple htIdx;  // 20261031 ZJH 要取的下标（1 到 N）
        for (Hlong i = 1; i <= nKeep; ++i) htIdx.Append(i);   // select_obj 是 **1 起**下标
        sel = sorted.SelectObj(htIdx);                        // 20261031 ZJH 取最长的 N 条
    }
    return sel;  // 20261031 ZJH 交出筛好的轮廓
}

// 20260920 ZJH 多模板：单模板入口。行为按构造与今天逐字相同——currentSpec() 就是节点自己那四个字段
bool ShapeMatchTool::train(QString* pErr) { return train(currentSpec(), pErr); }

// 20261031 ZJH 训练一份模板：读参考图、建训练域、按需走纹理模板与层数兜底、设原点，成功后把三份资产写盘提交。失败返回假并写 pErr
bool ShapeMatchTool::train(const TrainSpec& spec, QString* pErr) {
    const QString strStem = assetStemOf(spec);  // 20261031 ZJH 这一份的资产主干名
    const QString strRef = abi::resolveRecipePath(spec.strRefImage);  // 20261031 ZJH 参考图的实际路径
    // 20261031 ZJH 没有参考图：无法训练
    if (strRef.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("ShapeMatchTool", "refImage 为空，无法训练"); return false; }
    QElapsedTimer tmTrain;   // 20261026 ZJH P2-t1：计算相耗时（写进摘要给模板页看）
    tmTrain.start();         // 20261031 ZJH 开始计时
    // 20260909 ZJH U1-d 终审 C1 + 修复轮 1（B，锁粒度收窄）：本函数分**计算相**与**文件相**两段，只有文件相持锁。
    // 计算相（ReadImage / ReduceDomain / TrainGenericShapeModel / GetShapeModelContours 与对比度估计读回）碰的全是
    // **本实例私有**的 HShapeModel / HImage / HRegion，一个文件都不写，HALCON 算子本身线程安全——把它圈进锁里，
    // 只会让工位线程的 applyPendingParams 白等本地执行器跑完一整次训练（几百毫秒到数秒，界面就像卡住）。
    // 锁移到下方 `if (!strModel.isEmpty())` 那段的开头，覆盖 mkpath → 三份 .tmp → commitAssets → 失败清理，
    // 并在**锁内**自带一层 try/catch（见那里的注释）——失败清理必须与写在同一把锁下，否则又回到
    // 「A 的 catch 删掉 B 刚写好的 .tmp」那条撞法。锁不可重入：train() 与 loadModel() 互不调用
    try {
        HalconCpp::HImage ref;  // 20261031 ZJH 参考图
        ref.ReadImage(strRef.toStdString().c_str());  // 20261031 ZJH read_image：读参考图
        if (ref.CountChannels() > 1) ref = ref.Rgb1ToGray();  // 20261031 ZJH 多通道先转灰度
        // 20260903 ZJH 偏差：ShapeMatchParams.h 里 Rect1 是命名空间级结构体（quartz::tools::Rect1），不是嵌套在
        // ShapeMatchParams 里的成员类型，写成 ShapeMatchParams::Rect1 编译不过（C2039）；同一命名空间下直接用 Rect1
        // 20261109 ZJH R1：模型框能转（abi::ModelBox）。下面量尺寸（周长、短边、层数、日志里的宽高）用的 dR1..dC2 是框在自己方向上摆正后的范围，
        // 转不转口径一样；落到图上的地方（出图预检、训练区域）按转没转分开
        const abi::ModelBox r = spec.roi;
        // 20260917 ZJH 用户现场复盘：缺省方案的参考图是 640×512 的示例图，工作图换成 20 MP 相机图后在图上画区域，属性表一提交就按旧参考图
        // 当场重训，区域整个落在参考图之外——HALCON 视 clip_region 状态要么把区域裁成空（「训练区为空」），要么在 reduce_domain 报
        // #3111「At least one input object has an empty region」，两句都与用户的操作对不上号。先按图幅核一遍，说清尺寸和该怎么办
        {
            const Hlong nImgW = ref.Width().L(), nImgH = ref.Height().L();  // 20261031 ZJH 参考图宽高
            double dB1 = 0.0, dBc1 = 0.0, dB2 = 0.0, dBc2 = 0.0;           // 20261109 ZJH R1：外接轴向框（没转 = 四角原样，老判据逐字不变）
            abi::modelBoxBounds(r, &dB1, &dBc1, &dB2, &dBc2);               // 20261109 ZJH 求
            // 20261031 ZJH 模型区域与参考图完全不相交
            if (dB2 < 0.0 || dBc2 < 0.0 || dB1 > static_cast<double>(nImgH - 1) || dBc1 > static_cast<double>(nImgW - 1)) {
                // 20261031 ZJH 原因写明区域、参考图尺寸与该怎么做
                if (pErr) *pErr = QCoreApplication::translate("ShapeMatchTool", "模型区域（行 %1–%2，列 %3–%4）完全落在参考图（%5×%6）之外：参考图多半不是当前工作图——"
                                                 "先点「训练」用当前帧作参考图，再画区域。参考图：%7")
                                      .arg(dB1, 0, 'f', 0).arg(dB2, 0, 'f', 0).arg(dBc1, 0, 'f', 0).arg(dBc2, 0, 'f', 0)
                                      .arg(static_cast<qint64>(nImgW)).arg(static_cast<qint64>(nImgH)).arg(strRef);
                m_bHasModel = false;  // 20261031 ZJH 没有可用模型
                return false;         // 20261031 ZJH 训练失败
            }
        }
        // 20261031 ZJH 模型区域（20261109 ZJH R1：转了 gen_rectangle2；没转 gen_rectangle1(四角原样)——老配方逐像素是改前那个区域）
        const HalconCpp::HRegion roi = abi::modelBoxRegion(r);
        HalconCpp::HRegion domain = roi;                // 20261031 ZJH 训练域，先等于模型区域
        // 20261031 ZJH 有掩模：训练域扣掉掩模
        if (!spec.strMaskFile.isEmpty()) {
            HalconCpp::HRegion mask;         // 20261031 ZJH 掩模区域
            // 20261031 ZJH 读掩模文件，失败就交出原因
            if (!loadRegionFile(spec.strMaskFile, ref, QT_TRANSLATE_NOOP("ShapeMatchTool", "掩模"), &mask, pErr)) { m_bHasModel = false; return false; }
            domain = roi.Difference(mask);   // 20260907 ZJH 训练域 = ROI − 掩模：HALCON 以模板图的 domain 为模型 ROI，掩模不需要别的 API
        }
        double dDomRow = 0, dDomCol = 0;     // 20261109 ZJH R1：训练域重心（从图像建模时 HALCON 自己的缺省参考点）
        // 20261031 ZJH 求训练域面积与重心，面积为 0 就报训练区为空
        if (domain.AreaCenter(&dDomRow, &dDomCol) <= 0) { if (pErr) *pErr = QCoreApplication::translate("ShapeMatchTool", "训练区为空（被掩模全部遮住或区域尺寸为 0）"); m_bHasModel = false; return false; }
        // 20261109 ZJH R1：原点偏移的基准（摘要里叫 domainCentroidRow/Col，读侧一律「基准 + 偏移 = 参考点」）。
        //   · 没转的框：= 训练域重心——老口径逐字不变（老配方的参考点、摘要、找到的点一位都不动）；
        //   · 转了的框：钉在**框中心**。旋转框离散成像素后重心与框中心差零点几像素（30° 细长框实测 0.3 px），掩模还会把它拉走；
        //     现场看见的是框，报的点就该是框中心——同「框角点取整 + 原点偏移钉参考点」那一手（LegacyLocate / AsmMarkParams）的语义。
        //     HALCON 自己的缺省参考点（模板图定义域 = 训练域 ∩ 图域的重心）另记在 dDomRow/Col，下发原点偏移时相对它（applyOriginTo），
        //     摘要里与基准不同就写 tplDefaultRow/Col（读回时同一套换算）
        double dCentRow = dDomRow, dCentCol = dDomCol;   // 20261031 ZJH 训练域重心（20261109 ZJH R1：原点偏移的基准）
        if (r.rotated()) {                                // 20261109 ZJH R1：转了的框
            ref.ReduceDomain(domain).GetDomain().AreaCenter(&dDomRow, &dDomCol);   // 20261109 ZJH HALCON 的缺省参考点：模板图实际定义域的重心
            dCentRow = r.dRow;                            // 20261109 ZJH 基准 = 框中心：行
            dCentCol = r.dCol;                            // 20261109 ZJH 列
        }
        HalconCpp::HRegion clutter;          // 20261031 ZJH 负区域
        m_bClutter = !spec.strClutterFile.isEmpty();  // 20261031 ZJH 这一份带不带负区域
        // 20261031 ZJH 带的话读负区域文件，失败就交出原因
        if (m_bClutter && !loadRegionFile(spec.strClutterFile, ref, QT_TRANSLATE_NOOP("ShapeMatchTool", "负区域"), &clutter, pErr)) { m_bHasModel = false; return false; }
        // 20260917 ZJH 纹理模板（用户 09-17「训练出来干扰太多」）。一次训练封成 trainWith：平滑尺寸 / 高低阈 / 最小段长 / 强制层数
        // 四个可变量，其余训练期参数照 applyTrainParams。参考图先按 nSmooth 做高斯再 reduce_domain——查找时 run() 按 m_nSmoothApplied
        // 对输入图做同样的平滑，模型是在平滑图上训的，边缘剖面要对得上
        const double dPerimeter = 2.0 * ((r.dR2 - r.dR1) + (r.dC2 - r.dC1));
        // 20261103 ZJH 这一份走不走从轮廓：手选从轮廓就走；选自动的先按图像训，下面看碎段多不多再定（trainWith 按它选 Template）
        bool bUseContour = m_params.modelSource() == QLatin1String("contour");
        HalconCpp::HXLDCont xldTemplate;   // 20261103 ZJH 最近一次从轮廓训练喂进去的轮廓（模型缺省参考点 = 它们外接轴向矩形的中心）
        int nClutterTrimPx = 0;          // 20261105 ZJH P6-3 负区域为让开轮廓扣掉的宽度（0 = 没让）
        bool bClutterDropped = false;    // 20261105 ZJH P6-3 负区域整块都贴着轮廓、让掉了（这份不带负区域）
        // 20261031 ZJH 训一次模型的小工具：给定平滑尺寸、高低阈、最小段长与强制层数，返回训好的模型（20261105 ZJH P6-3 pClutter：带哪份负区域，空 = 不带）
        const auto trainOnce = [&](int nSmooth, const HalconCpp::HTuple& htHigh, const HalconCpp::HTuple& htLow, const HalconCpp::HTuple& htMinSize, Hlong nForceLevels,
                                   const HalconCpp::HRegion* pClutter) {
            HalconCpp::HShapeModel m;  // 20261031 ZJH 新模型
            m.CreateGenericShapeModel();  // 20261031 ZJH create_generic_shape_model：建空的通用形状模型
            applyTrainParams(m);          // 20261031 ZJH 写入节点的训练期参数
            // 20260920 ZJH 多模板：给这一份模型打上标识。HALCON 文档明写——一组模型一起查找时，
            // **各模型必须设不同的 model_identifier**，否则抛异常；设了之后才能逐实例读回是谁匹到的。
            // 单模板时 strName 为空，这里一句都不执行，与今天逐字相同（标识本来就是多模板才需要的东西）
            if (!spec.strName.isEmpty()) setParam(m, "model_identifier", HalconCpp::HTuple(spec.strName.toUtf8().constData()));
            setParam(m, "contrast_high", htHigh);  // 20261031 ZJH 高阈
            setParam(m, "contrast_low", htLow);    // 20261031 ZJH 低阈
            setParam(m, "min_size", htMinSize);    // 20261031 ZJH 最小段长
            if (nForceLevels > 0) setParam(m, "num_levels", HalconCpp::HTuple(nForceLevels));  // 20261031 ZJH 指定了层数就强制用它
            // 20261031 ZJH 带负区域：训练前设上
            if (pClutter) {
                // 20260907 ZJH 训练前设负区域：文档保证此时按模板坐标给、变换自动估计；训练后再设就得自己给 clutter_hom_mat_2d
                m.SetGenericShapeModelObject(*pClutter, HalconCpp::HTuple("clutter_region"));
                setParam(m, "clutter_contrast", autoOr(m_params.clutterContrast()));  // 20261031 ZJH 负区域对比度，0 = 自动
                setParam(m, "max_clutter", HalconCpp::HTuple(m_params.maxClutter()));  // 20261031 ZJH 能接受的最大杂波分数
            }
            // 20261031 ZJH 按平滑尺寸先做高斯，0 = 不平滑
            const HalconCpp::HImage src = nSmooth > 0 ? ref.GaussFilter(static_cast<Hlong>(nSmooth)) : ref;
            // 20260920 ZJH 用户 09-20「从轮廓建模」：train_generic_shape_model 的 Template **既可以是图、
            // 也可以是一组 XLD 轮廓**（HALCON 文档 train_generic_shape_model 的「XLD contour:」那一段；
            // C++ 绑定里就是 HXLDCont::TrainGenericShapeModel）。所以不必像网上常见做法那样
            // 「把 XLD 画到一张空白二值图上再训」——那条路会丢掉亚像素精度、要再提一次边缘、
            // 还会把真实极性换成合成图的假极性。这里直接把筛完的轮廓喂进去。
            // 两条路共用同一个 m（训练期参数、负区域、平滑都已经设好），只是 Template 不同
            if (bUseContour) {   // 20261103 ZJH 原判 modelSource == contour，自动档改用从轮廓时也走这条
                xldTemplate = selectContours(src, domain, r);   // 20261026 ZJH 评审 M1：按这一份的模型框（20261103 ZJH 记下来，算缺省参考点）
                m.TrainGenericShapeModel(xldTemplate);
            } else {  // 20261031 ZJH 从图建模
                m.TrainGenericShapeModel(src.ReduceDomain(domain));         // 20261031 ZJH 用训练域里的图训练
            }
            return m;  // 20261031 ZJH 交出训好的模型
        };
        // 20261105 ZJH P6-3（用户 11-05 拍板）：涂负区域常压着 / 贴着轮廓，每笔都 #8515 训练失败——负区域与模型轮廓相交或过近时自动让开：
        // 先不带负区域训一份拿首层轮廓（按缺省参考点搬回参考图：从图像 = 训练域重心，从轮廓 = 喂进去的轮廓外接矩形中心，同下面 dDefRow），
        // 负区域扣掉轮廓外扩一圈（宽 = 2^(层数−1)，至少 3 px、至多 16 px：高层金字塔上轮廓位置粗），再带着训；扣完一点不剩就不带负区域。
        // 训练域不扣负区域：负区域里的边要是被排除出模型，查找时它们照样出现在负区域里、被当杂波扣分——真实工件反而找不到
        // 20261105 ZJH P6 评审 6：训练里 trainWith 会被叫好几次（自动档按图像 → 从轮廓、纹理多档、层数兜底），每次都从**原负区域**起算、
        // 各记各的让开结果（按模型句柄）；最后采纳哪一份就按哪一份定负区域、事实位与摘要（不再一次让开 / 让掉、之后的候选都跟着变）
        struct ClutterTry {
            Hlong nHandle = 0;            // 这次训出的模型句柄
            HalconCpp::HRegion clutter;   // 它用的负区域（让开后的）
            int nTrim = 0;                // 让开的宽度（0 = 没让）
            bool bDropped = false;        // 整块让掉、不带负区域
        };
        std::vector<ClutterTry> vecClutterTries;   // 20261105 ZJH 各次尝试
        const bool bWantClutter = m_bClutter;      // 20261105 ZJH 这一份要带负区域（clutterFile 非空）
        const HalconCpp::HRegion clutterOrig = clutter;   // 20261105 ZJH 原负区域（每次都从它起算）
        m_nClutterTrimFailPx = 0;                  // 20261105 ZJH 这次训练还没走到「让开仍不够」
        const auto trainWith = [&](int nSmooth, const HalconCpp::HTuple& htHigh, const HalconCpp::HTuple& htLow, const HalconCpp::HTuple& htMinSize, Hlong nForceLevels) {
            if (!bWantClutter) return trainOnce(nSmooth, htHigh, htLow, htMinSize, nForceLevels, nullptr);   // 20261105 ZJH 不带负区域：一次训
            try {
                HalconCpp::HShapeModel m = trainOnce(nSmooth, htHigh, htLow, htMinSize, nForceLevels, &clutterOrig);   // 20261105 ZJH 带着训（没贴着轮廓时一次成）
                vecClutterTries.push_back(ClutterTry{m.GetHandle(), clutterOrig, 0, false});
                return m;
            } catch (HalconCpp::HException& e) {
                if (e.ErrorCode() != kErrClutterTooNear) throw;   // 20261105 ZJH 不是贴着轮廓：原样抛
            }
            const HalconCpp::HShapeModel probe = trainOnce(nSmooth, htHigh, htLow, htMinSize, nForceLevels, nullptr);   // 20261105 ZJH 不带负区域训一份拿轮廓
            double dDefR = dDomRow, dDefC = dDomCol;     // 20261105 ZJH 这一份的缺省参考点（20261109 ZJH R1：从图像 = 训练域重心 dDom，不是原点基准 dCent——转框时两者不同）
            if (bUseContour && xldTemplate.CountObj() > 0) {   // 20261105 ZJH 从轮廓训的：轮廓外接轴向矩形中心
                HalconCpp::HTuple htR1, htC1, htR2, htC2;
                xldTemplate.SmallestRectangle1Xld(&htR1, &htC1, &htR2, &htC2);
                dDefR = 0.5 * (htR1.TupleMin()[0].D() + htR2.TupleMax()[0].D());
                dDefC = 0.5 * (htC1.TupleMin()[0].D() + htC2.TupleMax()[0].D());
            }
            const int nLv = static_cast<int>(probe.GetGenericShapeModelParam(HalconCpp::HTuple("num_levels"))[0].L());   // 20261105 ZJH 金字塔层数
            // 20261105 ZJH 让开的宽度（px）：2^(层数−1)，至少 3、至多 32（评审 6：原上限 16 对 6 层以上不够）；还 #8515 再加宽一倍试一次
            int nGap = std::clamp(1 << std::clamp(nLv - 1, 0, 5), 3, 32);
            HalconCpp::HHomMat2D t;
            t.HomMat2dIdentity();
            t = t.HomMat2dTranslate(dDefR, dDefC);   // 20261105 ZJH 模型坐标 → 参考图
            const HalconCpp::HRegion contReg = probe.GetShapeModelContours(1).AffineTransContourXld(t).GenRegionContourXld("margin").Union1();
            for (int nRound = 0; nRound < 2; ++nRound, nGap *= 2) {   // 20261105 ZJH 两轮：按层数定的宽度、再加宽一倍
                const HalconCpp::HRegion trimmed = clutterOrig.Difference(contReg.DilationCircle(static_cast<double>(nGap) + 0.5));   // 20261105 ZJH 负区域扣掉轮廓外扩一圈
                double dTr = 0, dTc = 0;   // 20261105 ZJH 剩下的重心（不用）
                if (trimmed.AreaCenter(&dTr, &dTc) <= 0) {   // 20261105 ZJH 整块都贴着轮廓：不带负区域（就是 probe 这份）
                    vecClutterTries.push_back(ClutterTry{probe.GetHandle(), HalconCpp::HRegion(), nGap, true});
                    QZ_LOGI("ShapeMatch", QStringLiteral("负区域整块贴着模型轮廓（HALCON #8515）：让开 %1 px 后一点不剩，这份不带负区域训").arg(nGap));
                    return probe;
                }
                try {
                    HalconCpp::HShapeModel m = trainOnce(nSmooth, htHigh, htLow, htMinSize, nForceLevels, &trimmed);   // 20261105 ZJH 带着让开后的负区域再训
                    vecClutterTries.push_back(ClutterTry{m.GetHandle(), trimmed, nGap, false});
                    QZ_LOGI("ShapeMatch", QStringLiteral("负区域贴着模型轮廓（HALCON #8515）：自动让开 %1 px 再训").arg(nGap));
                    return m;
                } catch (HalconCpp::HException& e) {
                    if (e.ErrorCode() != kErrClutterTooNear || nRound == 1) {   // 20261105 ZJH 别的错 / 加宽了还不行：记下让过多宽，原样抛（外面的 catch 说原因）
                        if (e.ErrorCode() == kErrClutterTooNear) m_nClutterTrimFailPx = nGap;
                        throw;
                    }
                }
            }
            return probe;   // 20261105 ZJH 走不到（两轮都 return 或 throw）
        };
        // 20261031 ZJH 低阈：手填了就用，没填跟高阈相同（高阈也是 0 时为自动）
        const int nLowUser = m_params.contrastLow() > 0 ? m_params.contrastLow() : m_params.contrast();
        int nSmoothApplied = m_params.templateSmooth();  // 20261031 ZJH 平滑尺寸，先取手填值（0 = 不平滑）
        bool bTextureMode = false;                       // 20261031 ZJH 是否进入了纹理模式
        // 20261031 ZJH 先按用户参数训一次（0 一律交给 HALCON 自动）
        HalconCpp::HShapeModel model = trainWith(nSmoothApplied, autoOr(m_params.contrast()), autoOr(nLowUser), autoOr(m_params.minSize()), 0);
        Hlong nPtsL1 = countContourPoints(model.GetShapeModelContours(1));  // 20261031 ZJH 首层模型点数
        double dAutoShortShare = -1.0;   // 20261103 ZJH 自动档量到的碎段点数占比（写进训练摘要给人看）；-1 = 不是自动档
        // 20261103 ZJH 用户 11-03「轮廓匹配杂点太多还要人工优化」：自动档——碎段点数占比过门槛（判据见 kAutoShortShare）就改走从轮廓再训一次。
        // 从轮廓那份不合格（提不出点、点数不够拟合位姿）就留着按图像训的这份：自动档绝不能比从图像更差
        if (m_params.modelSource() == QLatin1String("auto")) {
            dAutoShortShare = shortFragmentShare(model.GetShapeModelContours(1));   // 20261103 ZJH 按图像训出的首层碎段占比
            // 20261103 ZJH 高低阈写反时从轮廓那条接不上断头轮廓（从轮廓档当场拒绝，自动档那组参数看不见、不拒绝）：不试，留按图像的
            const bool bEdgeOk = m_params.edgeLow() <= m_params.edgeHigh();
            if (dAutoShortShare >= kAutoShortShare && bEdgeOk) {   // 20261103 ZJH 碎点多：试从轮廓
                bUseContour = true;   // 20261103 ZJH trainWith 改喂筛过的轮廓
                try {   // 20261103 ZJH 从轮廓提不出点（8510）不算错，退回按图像的
                    HalconCpp::HShapeModel mContour = trainWith(nSmoothApplied, autoOr(m_params.contrast()), autoOr(nLowUser), autoOr(m_params.minSize()), 0);
                    const Hlong nPtsContour = countContourPoints(mContour.GetShapeModelContours(1));   // 20261103 ZJH 从轮廓那份的首层点数
                    // 20261103 ZJH 合格：点数够拟合位姿（与纹理模板候选同一条线）
                    if (nPtsContour >= kTextureMinPoints) {
                        // 20261103 ZJH 记一行日志：两份各多少点、碎段占比多少
                        QZ_LOGI("ShapeMatch", QStringLiteral("模板提取自动：按图像训出 %1 点、碎段占 %2%，改用从轮廓（%3 点）")
                                                  .arg(static_cast<qint64>(nPtsL1)).arg(dAutoShortShare * 100.0, 0, 'f', 0).arg(static_cast<qint64>(nPtsContour)));
                        model = mContour;        // 20261103 ZJH 换上从轮廓那份
                        nPtsL1 = nPtsContour;    // 20261103 ZJH 首层点数跟着换
                    } else {
                        bUseContour = false;     // 20261103 ZJH 不合格：留按图像的
                        // 20261103 ZJH 记一行日志：从轮廓那份点数太少
                        QZ_LOGI("ShapeMatch", QStringLiteral("模板提取自动：碎段占 %1%，但从轮廓只剩 %2 点（少于 %3），留按图像训的那份")
                                                  .arg(dAutoShortShare * 100.0, 0, 'f', 0).arg(static_cast<qint64>(nPtsContour)).arg(static_cast<qint64>(kTextureMinPoints)));
                    }
                } catch (HalconCpp::HException& e) {   // 20261103 ZJH 从轮廓训练抛异常
                    if (e.ErrorCode() != kErrTooFewPoints) throw;   // 20261103 ZJH 不是提不出点：原样抛
                    bUseContour = false;                            // 20261103 ZJH 提不出点：留按图像的
                    // 20261103 ZJH 记一行日志
                    QZ_LOGI("ShapeMatch", QStringLiteral("模板提取自动：碎段占 %1%，但从轮廓提不出点（HALCON #8510），留按图像训的那份").arg(dAutoShortShare * 100.0, 0, 'f', 0));
                }
            }
        }
        // 20260920 ZJH 轮廓模式下**跳过**纹理自动逻辑：那一套的判据是「模型点数远超区域周长 → 多半是纹理」，
        // 应对手段是加大平滑、抬高阈值把碎段压下去——而轮廓模式里用户已经用「最短轮廓长度」把碎段**直接扔掉**了，
        // 再让它去改平滑与阈值，等于两套机制互相打架：用户明明按长度筛干净了，系统却因为点数多又去加大平滑，
        // 把他想保留的细轮廓也糊掉
        if (!bUseContour   // 20261103 ZJH 原判 modelSource != contour：自动档改用了从轮廓也算轮廓模式
            && m_params.textureMode() == QStringLiteral("auto") && nPtsL1 > kTextureRatio * dPerimeter) {
            // 纹理特征：干净轮廓的模型点数与区域周长同一量级（brake_disk 2–3 倍），点阵纹理是几十倍（真图 65 倍）。HALCON 的自动对比度
            // 只管「把模型和噪声分开」，分不开纹理（真图纹理梯度 p90=77、轮廓平均 68，在梯度轴上重叠）。逐级加大平滑（手填 templateSmooth
            // 时只试那一档）：高阈 = 平滑后训练域内梯度 p99.5（轮廓像素只占 ~0.6%，正落这一档），低阈 0.7×高阈，最小段长 = 周长/80
            // （5..50）；手填的数值优先。点数落到周长 3 倍以内即收；都收不住取点数最少的那次并 WARN。真图：平滑 7 → 830 点 / 30 条轮廓
            bTextureMode = true;
            const int nMinSide = static_cast<int>(std::min(r.dR2 - r.dR1, r.dC2 - r.dC1));  // 20261031 ZJH 模型区域短边
            const int nMaxSmooth = std::clamp(nMinSide / 40, 3, 9);   // 区域太小就别把轮廓也糊掉
            // 选优看**平均段长**（点数/轮廓数）：轮廓是几十上百像素的长段（真图 26 px），纹理是三四像素的碎段（真图 4.1）；
            // 只看点数会把「剩几个点」的坏模型当成好的。候选至少要有周长 1/4 的点数，位姿才靠得住
            HalconCpp::HShapeModel best;
            bool bHaveBest = false;  // 20261031 ZJH 有没有合格候选
            double dBestAvg = 0.0;   // 20261031 ZJH 最优候选的平均段长
            Hlong nBestPts = nPtsL1;  // 20261031 ZJH 最优候选的首层点数
            int nBestSmooth = nSmoothApplied;  // 20261031 ZJH 最优候选的平滑尺寸
            // 每档平滑：分位数从 p99.5 往下试（99.5 / 99 / 98 / 96），第一个合格的候选就代表这一档；各档之间按平均段长选优。
            // 合格 = 点数 ≥ 100（位姿要靠它们拟合）、平均段长 ≥ 12 px、点数 ≤ 周长 3 倍。真图：平滑 3 在 p98 才出 192 点 / 9 条（21 px），
            // 平滑 7 在 p99.5 出 1097 点 / 44 条（25 px）——后者位姿误差 0.12 px、另一件 0.91 分，按平均段长选到的正是它
            const bool bUserContrast = m_params.contrast() > 0;
            // 20261031 ZJH 最小段长：手填优先，否则取周长的 1/80，限在 5 到 50
            const int nMs = m_params.minSize() > 0 ? m_params.minSize() : std::clamp(static_cast<int>(dPerimeter / 80.0), 5, 50);
            // 20261031 ZJH 逐档平滑尺寸试
            for (const int nSmooth : {3, 5, 7, 9}) {
                // 20261031 ZJH 手填了平滑尺寸就只试那一档，否则跳过超过上限的档
                if (m_params.templateSmooth() > 0 ? nSmooth != m_params.templateSmooth() : nSmooth > nMaxSmooth) continue;
                const HalconCpp::HImage sm = ref.GaussFilter(static_cast<Hlong>(nSmooth));  // 20261031 ZJH 平滑后的参考图
                HalconCpp::HTuple htRel;  // 20261031 ZJH 相对直方图（不用）
                // 20261031 ZJH 训练域里梯度幅值（sobel_amp）的绝对直方图
                const HalconCpp::HTuple htAbs = sm.SobelAmp("sum_abs", 3).GrayHisto(domain, &htRel);
                double dTotal = 0.0;      // 20261031 ZJH 直方图总像素数
                for (Hlong i = 0; i < htAbs.Length(); ++i) dTotal += htAbs[i].D();  // 20261031 ZJH 各级像素数累加成总数，求分位数用
                // 20261031 ZJH 求梯度的分位数：累计到 dQ 比例的那一级，至少为 1
                const auto percentile = [&](double dQ) {
                    Hlong nV = 0; double dAcc = 0.0;  // 20261031 ZJH 当前级与累计数
                    // 20261031 ZJH 逐级累计，过了比例就停
                    for (; nV < htAbs.Length(); ++nV) { dAcc += htAbs[nV].D(); if (dAcc >= dQ * dTotal) break; }
                    return std::max(1, static_cast<int>(nV));  // 20261031 ZJH 至少为 1
                };
                // 20261031 ZJH 分位数从高往低试
                for (const double dQ : {0.995, 0.99, 0.98, 0.96}) {
                    const int nHigh = bUserContrast ? m_params.contrast() : percentile(dQ);  // 20261031 ZJH 高阈：手填优先，否则取这一分位
                    // 20261031 ZJH 低阈：手填优先，否则 0.7 倍高阈，且不超过高阈
                    const int nLowT = std::min(nHigh, m_params.contrastLow() > 0 ? m_params.contrastLow() : std::max(1, static_cast<int>(std::lround(0.7 * nHigh))));
                    HalconCpp::HShapeModel m2;  // 20261031 ZJH 这一组阈值的候选
                    bool bTrained = false;      // 20261031 ZJH 训没训成
                    try {                       // 20261031 ZJH 训不出点（8510）不算错
                        // 20261031 ZJH 按这一档平滑、这一组阈值与最小段长训
                        m2 = trainWith(nSmooth, HalconCpp::HTuple(static_cast<Hlong>(nHigh)), HalconCpp::HTuple(static_cast<Hlong>(nLowT)), HalconCpp::HTuple(static_cast<Hlong>(nMs)), 0);
                        bTrained = true;        // 20261031 ZJH 训成了
                    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 训练抛异常
                        // 阈值还被纹理顶着、提不出点（8510）：往下一档分位数走，不是错
                        if (e.ErrorCode() != kErrTooFewPoints) throw;
                        // 20261031 ZJH 记一行日志：这一组阈值提不出点
                        QZ_LOGI("ShapeMatch", QStringLiteral("纹理模板试探：平滑 %1，p%2 阈值 %3/%4 提不出点").arg(nSmooth).arg(dQ * 100.0, 0, 'f', 1).arg(nLowT).arg(nHigh));
                    }
                    if (bUserContrast && !bTrained) break;  // 20261031 ZJH 手填阈值时只试一次
                    if (!bTrained) continue;                // 20261031 ZJH 没训成：试下一个分位
                    const HalconCpp::HXLDCont cont2 = m2.GetShapeModelContours(1);  // 20261031 ZJH 候选的首层轮廓
                    const Hlong nPts2 = countContourPoints(cont2);                  // 20261031 ZJH 首层点数
                    const Hlong nCont2 = std::max<Hlong>(1, cont2.CountObj());      // 20261031 ZJH 轮廓条数，至少按 1 算
                    const double dAvg2 = static_cast<double>(nPts2) / static_cast<double>(nCont2);  // 20261031 ZJH 平均段长 = 点数除以条数
                    // 20261031 ZJH 合格：点数够、平均段长够、点数不超过周长的目标倍数
                    const bool bValid = nPts2 >= kTextureMinPoints && dAvg2 >= kTextureMinAvgLen && nPts2 <= kTextureTargetRatio * dPerimeter;
                    // 20261031 ZJH 记一行试探日志：平滑、分位、阈值、段长与结果
                    QZ_LOGI("ShapeMatch", QStringLiteral("纹理模板试探：平滑 %1，p%2 阈值 %3/%4，最小段长 %5 → 首层 %6 点 / %7 条，平均段长 %8 px%9")
                                              .arg(nSmooth).arg(dQ * 100.0, 0, 'f', 1).arg(nLowT).arg(nHigh).arg(nMs).arg(static_cast<qint64>(nPts2)).arg(static_cast<qint64>(nCont2))
                                              .arg(dAvg2, 0, 'f', 1).arg(bValid ? QStringLiteral("（合格）") : QString()));
                    // 20261031 ZJH 合格：与目前最优比平均段长
                    if (bValid) {
                        // 20261031 ZJH 更长就换成它
                        if (!bHaveBest || dAvg2 > dBestAvg) { best = m2; bHaveBest = true; dBestAvg = dAvg2; nBestPts = nPts2; nBestSmooth = nSmooth; }
                        break;   // 这一档平滑有合格候选了，换下一档平滑比
                    }
                    if (bUserContrast) break;  // 20261031 ZJH 手填阈值时只试一次
                }
            }
            // 20261031 ZJH 有合格候选就换上最优的那个
            if (bHaveBest) { model = best; nSmoothApplied = nBestSmooth; nPtsL1 = nBestPts; }
            // 20261031 ZJH 没有合格的，或点数还是太多：落一条 WARN
            if (!bHaveBest || nPtsL1 > kTextureRatio * dPerimeter) {
                // 20261031 ZJH 写明平滑尺寸、点数与周长倍数，并说该怎么办
                QZ_LOGW("ShapeMatch", QStringLiteral("纹理模板：平滑到 %1 仍有 %2 点（区域周长 %3 px 的 %4 倍）——请手填对比度阈值或缩小模型区域")
                                          .arg(nSmoothApplied).arg(static_cast<qint64>(nPtsL1)).arg(static_cast<int>(dPerimeter)).arg(nPtsL1 / dPerimeter, 0, 'f', 1));
            }
        }
        {
            // 20260917 ZJH 层数兜底：HALCON 的 'auto' 在边缘极密的图上只肯建 2 层、顶层几万点，±180° 一次查找 51 s。numLevels 为自动、
            // 层数不足 4 且顶层超线时按 6 层重训一次（沿用这次实际生效的阈值 / 平滑 / 最小段长）；顶层提不出点（8510）就保留原模型
            const Hlong nLevels0 = model.GetGenericShapeModelParam(HalconCpp::HTuple("num_levels"))[0].L();
            // 20261031 ZJH 层数兜底前的顶层点数（只有一层时就是首层）
            const Hlong nPtsTop0 = nLevels0 > 1 ? countContourPoints(model.GetShapeModelContours(nLevels0)) : nPtsL1;
            // 20261031 ZJH 层数为自动、不足 4 层且顶层点数超线：按 6 层重训
            if (m_params.numLevels() == 0 && nLevels0 < 4 && nPtsTop0 > kWarnTopLevelPoints) {
                try {  // 20261031 ZJH 顶层提不出点时保留原模型
                    // 20261031 ZJH 沿用这次实际生效的高阈
                    const HalconCpp::HTuple htHi = model.GetGenericShapeModelParam(HalconCpp::HTuple("contrast_high"));
                    // 20261031 ZJH 低阈
                    const HalconCpp::HTuple htLo = model.GetGenericShapeModelParam(HalconCpp::HTuple("contrast_low"));
                    // 20261031 ZJH 最小段长
                    const HalconCpp::HTuple htMs = model.GetGenericShapeModelParam(HalconCpp::HTuple("min_size"));
                    model = trainWith(nSmoothApplied, htHi, htLo, htMs, 6);  // 20261031 ZJH 强制 6 层重训
                    // 20261031 ZJH 记一行日志：原来几层、顶层几点
                    QZ_LOGI("ShapeMatch", QStringLiteral("层数兜底：自动只建了 %1 层、顶层 %2 点，已按 6 层重训").arg(static_cast<int>(nLevels0)).arg(static_cast<qint64>(nPtsTop0)));
                } catch (HalconCpp::HException& e) {  // 20261031 ZJH 重训抛异常
                    if (e.ErrorCode() != kErrTooFewPoints) throw;            // 20261031 ZJH 不是提不出点的错：原样抛
                    // 20261031 ZJH 提不出点：落 WARN，保留原模型
                    QZ_LOGW("ShapeMatch", QStringLiteral("层数兜底：按 6 层重训顶层提不出点（HALCON #8510），保留 %1 层的模型").arg(static_cast<int>(nLevels0)));
                }
            }
        }
        // 20261105 ZJH P6 评审 6：采纳的这一份模型训练时带的哪份负区域（让开过没有、让掉没有）——负区域、事实位、摘要都按它
        if (bWantClutter) {
            const Hlong nAdopted = model.GetHandle();   // 20261105 ZJH 采纳的模型句柄
            const auto itTry = std::find_if(vecClutterTries.cbegin(), vecClutterTries.cend(), [nAdopted](const ClutterTry& c) { return c.nHandle == nAdopted; });
            if (itTry != vecClutterTries.cend()) {
                clutter = itTry->clutter;                // 20261105 ZJH 下面的相交检查用它
                m_bClutter = !itTry->bDropped;           // 20261105 ZJH 模型带不带负区域
                nClutterTrimPx = itTry->nTrim;
                bClutterDropped = itTry->bDropped;
            }
        }
        // 20260920 ZJH 原点（含十字架）统一走 applyOriginTo，参考点也由它算
        double dRefRowOut = 0, dRefColOut = 0;
        // 20261103 ZJH 模型自己的缺省参考点：从图像 = 训练域重心；从轮廓 = 喂进去的轮廓的外接轴向矩形中心（各条外接框合起来）
        double dDefRow = dDomRow, dDefCol = dDomCol;   // 20261109 ZJH R1：从图像 = 训练域重心 dDom（没转的框与基准 dCent 逐位相同；转了的框基准是框中心）
        if (bUseContour && xldTemplate.CountObj() > 0) {
            HalconCpp::HTuple htR1, htC1, htR2, htC2;   // 20261103 ZJH 每条轮廓的外接轴向矩形
            xldTemplate.SmallestRectangle1Xld(&htR1, &htC1, &htR2, &htC2);
            const double dMinR = htR1.TupleMin()[0].D(), dMaxR = htR2.TupleMax()[0].D();   // 20261103 ZJH 合起来的上下边
            const double dMinC = htC1.TupleMin()[0].D(), dMaxC = htC2.TupleMax()[0].D();   // 20261103 ZJH 合起来的左右边
            dDefRow = 0.5 * (dMinR + dMaxR);   // 20261103 ZJH 外接矩形中心行
            dDefCol = 0.5 * (dMinC + dMaxC);   // 20261103 ZJH 外接矩形中心列
        }
        applyOriginTo(model, spec, dCentRow, dCentCol, dDefRow, dDefCol, &dRefRowOut, &dRefColOut);  // 20261031 ZJH 下发原点，算出参考点
        const HalconCpp::HXLDCont contours = model.GetShapeModelContours(1);   // 裁定 R8：设完原点再取
        {
            // 20260917 ZJH 训练完成先把模型的「体格」写进日志：层数 / 首层与顶层点数 / 角度步长。以前训练成功一行日志都没有，
            // 现场只能靠猜「为什么这么慢」。顶层点数过线时另给一条 WARN，写明该改哪个参数
            const Hlong nLevels = model.GetGenericShapeModelParam(HalconCpp::HTuple("num_levels"))[0].L();
            const Hlong nPtsFinal = countContourPoints(contours);  // 20261031 ZJH 首层点数
            // 20261031 ZJH 顶层点数（只有一层时就是首层）
            const Hlong nPtsTop = nLevels > 1 ? countContourPoints(model.GetShapeModelContours(nLevels)) : nPtsFinal;
            // 20261031 ZJH 角度步长（弧度转度）
            const double dStepDeg = model.GetGenericShapeModelParam(HalconCpp::HTuple("angle_step"))[0].D() * 180.0 / kPi;
            // 20261031 ZJH 写一行 INFO：区域尺寸、层数、首层与顶层点数、角度步长与平滑
            QZ_LOGI("ShapeMatch", QStringLiteral("训练完成：模型区域 %1×%2 px，金字塔 %3 层，点数 首层 %4 / 顶层 %5，角度步长 %6°%7")
                                      .arg(static_cast<int>(r.dC2 - r.dC1 + 1)).arg(static_cast<int>(r.dR2 - r.dR1 + 1))
                                      .arg(static_cast<int>(nLevels)).arg(static_cast<qint64>(nPtsFinal)).arg(static_cast<qint64>(nPtsTop)).arg(dStepDeg, 0, 'f', 3)
                                      .arg(nSmoothApplied > 0 ? QStringLiteral("，平滑 %1%2").arg(nSmoothApplied).arg(bTextureMode ? QStringLiteral("（纹理模板）") : QString()) : QString()));
            // 20261031 ZJH 顶层点数超线：落 WARN，点名该改的参数
            if (nPtsTop > kWarnTopLevelPoints) {
                // 20261031 ZJH WARN 文案
                QZ_LOGW("ShapeMatch", QStringLiteral("模型顶层还有 %1 个点（金字塔 %2 层）：粗搜索会很慢（20 MP 图 ±180° 实测 51 s/帧）——"
                                                     "把 numLevels 手动加到 4–6 层、缩小模型区域，或把角度范围收窄")
                                          .arg(static_cast<qint64>(nPtsTop)).arg(static_cast<int>(nLevels)));
            }
            // 20261026 ZJH P2-t1：这次实际用的值记下来（写摘要时带上）：模板页「自动值」读它，不再只显示原始的 0
            m_trainApplied = TrainApplied();
            m_trainApplied.dAngleStepDeg = dStepDeg;                          // 20261026 ZJH 角度步长
            m_trainApplied.nClutterTrimPx = nClutterTrimPx;                   // 20261105 ZJH P6-3 负区域让开了多宽
            m_trainApplied.bClutterDropped = bClutterDropped;                 // 20261105 ZJH P6-3 负区域整块让掉了
            m_trainApplied.nPointsBottom = static_cast<qint64>(nPtsFinal);   // 20261026 ZJH 首层点数
            m_trainApplied.nPointsTop = static_cast<qint64>(nPtsTop);        // 20261026 ZJH 顶层点数
            if (bUseContour) {   // 20261026 ZJH 从轮廓建模：两道筛的实际门槛（同 selectContours / selectByMagnitude）；20261103 ZJH 自动档改用从轮廓也算
                m_trainApplied.dMinContourLen = minContourLenFor(r);              // 20261026 ZJH 评审 M1：与过滤同一个函数
                m_trainApplied.bMinContourMagAuto = m_params.minContourMag() <= 0.0;   // 20261026 ZJH 0 = 自动（每点门槛）
                // 20261031 ZJH 幅值和门槛：自动档记每点门槛，手填记整条的和
                m_trainApplied.dMinContourMag = m_trainApplied.bMinContourMagAuto ? perPointMagnitude() : m_params.minContourMag();
            }
            // 20261103 ZJH 自动档：记下这次走了哪条、碎段占比多少（模板页说「自动：碎点多，改用从轮廓」靠它）
            if (m_params.modelSource() == QLatin1String("auto")) {
                m_trainApplied.strSourceApplied = bUseContour ? QStringLiteral("contour") : QStringLiteral("image");
                m_trainApplied.dAutoShortShare = dAutoShortShare;   // 20261103 ZJH 按图像训出的首层碎段占比
            }
            // 20261103 ZJH 从轮廓训的：缺省参考点写进摘要，读回时按它下发原点（从图像训的不写，老资产摘要逐字不变）
            // 20261109 ZJH R1：判据从「从轮廓训的」放宽成「缺省参考点与原点基准不同」——转框从图像训时基准钉在框中心、缺省参考点是训练域重心，同样要记；
            // 没转的框从图像训两者逐位相同、照旧不写（老摘要逐字不变）
            if (dDefRow != dCentRow || dDefCol != dCentCol) {
                m_trainApplied.bXldTemplate = true;
                m_trainApplied.dTplDefRow = dDefRow;
                m_trainApplied.dTplDefCol = dDefCol;
            }
            m_trainApplied.nTrainMs = tmTrain.elapsed();                      // 20261026 ZJH 计算相到这里为止
        }
        m_nSmoothApplied = nSmoothApplied;  // 20261031 ZJH 记下这次的平滑尺寸，查找时照做
        m_bTextureMode = bTextureMode;      // 20261031 ZJH 记下是否走了纹理模式
        const double dRefRow = dRefRowOut, dRefCol = dRefColOut;   // 20260920 ZJH 见上面的 applyOriginTo
        // 20261031 ZJH 带负区域：核负区域不与最终模型轮廓相交
        if (m_bClutter) {
            // 20260907 ZJH 文档：负区域不得与最终模型轮廓相交。轮廓从模型坐标系搬回参考图（平移到原点位置），转区域后与负区域求交
            HalconCpp::HHomMat2D t; t.HomMat2dIdentity(); t = t.HomMat2dTranslate(dRefRow, dRefCol);
            // 20261031 ZJH 轮廓转成区域（沿边一圈）并合成一块
            const HalconCpp::HRegion contReg = contours.AffineTransContourXld(t).GenRegionContourXld("margin").Union1();
            double dR = 0, dC = 0;  // 20261031 ZJH 交集重心（不用）
            // 20261031 ZJH 有交集：拒绝训练，说清负区域要画在轮廓之外
            if (contReg.Intersection(clutter).AreaCenter(&dR, &dC) > 0) { if (pErr) *pErr = QCoreApplication::translate("ShapeMatchTool", "负区域与模型轮廓相交，请把负区域画在轮廓之外"); m_bHasModel = false; return false; }
        }
        m_model = model;            // 20261031 ZJH 换上新模型
        m_contours = contours;      // 20261031 ZJH 换上新轮廓
        // 20260920 ZJH 这里必须用 ...To(model) 而不是遍历版：此刻 m_slots 还是**上一套**（trainAll 先全训完再整体换），
        // 遍历版会把参数写到旧槽上，而正在训的这一份一个字都没收到
        applySearchParamsTo(model);
        const QString strModel = modelPathOf(strStem);  // 20261031 ZJH 模型文件路径（空 = 不落盘）
        // 20261031 ZJH 路径非空才落盘
        if (!strModel.isEmpty()) {
            // 20260909 ZJH U1-d 终审 C1 + 修复轮 1（B）：**文件相**从这里开始，整段按 assetStem 持锁（登记表与
            // 规范化见 assetLockFor / normalizePathKey）。上面的计算相不在锁内，两条线程可以同时算各自的模型，
            // 到这里才排队——同一批文件在任一时刻只有一个写者，而工位线程最多等对方的**写盘**，不等对方的训练
            const std::shared_ptr<std::mutex> pAssetLock = assetLockFor(strStem);
            const std::lock_guard<std::mutex> lockAssets(*pAssetLock);  // 20261031 ZJH 持锁到这一段结束
            const QString strCont = contoursPathOf(strStem);            // 20261031 ZJH 轮廓文件路径
            const QString strJson = modelJsonPathOf(strStem);           // 20261031 ZJH 摘要文件路径
            // 20260909 ZJH 修复轮 1（B）：文件相自带一层 try/catch，**只为了让失败清理留在锁内**。C++ 先栈展开、
            // 再进 handler：清理若放在函数末尾那个外层 catch 里，跑到那儿时本地的 lock_guard 已经析构、锁已经放掉，
            // dropTmpFiles 就成了裸奔，正好是「A 的 catch 删掉 B 刚写好的 .tmp」那条撞法。这里清完原样 `throw;`，
            // 文案仍由外层 catch 统一译成「训练失败（...）」，两处职责不变
            try {
                const qsizetype nSlash = strModel.lastIndexOf(QLatin1Char('/'));   // 20260929 ZJH 最后一个 '/'，左边是模型所在目录
                if (nSlash > 0) QDir().mkpath(strModel.left(nSlash));              // 20261031 ZJH 目录不在就建
                // 20260908 ZJH 终审 I2：模型与轮廓也走「先写 .tmp 再改名」——理由同 tmpPathOf 处的注释（界面主线程读模型资产——当初是「检视」，现在是 loadTemplateArtifacts——
                // 可能正好读到工位线程写了一半的文件）。WriteShapeModel/WriteObject 自身失败仍按老路抛 HException，
                // 由本函数末尾的 catch 统一译成「训练失败（...）」；这里只额外接住「改名替换不成功」这一种新失败
                // 20260908 ZJH SM 后续波 W1-3：第一阶段——三份**只写 .tmp，一份都不提交**。写到一半抛 HException 时
                // 盘上的正式三份还是完整的旧版本（一个都没动过），catch 里清掉孤儿 .tmp 就完事，读侧看到的仍是上一次
                // 训练的那一套配套资产，不会出现新旧混装
                const QString strTmpModel = tmpPathOf(strModel);
                const QString strTmpCont = tmpPathOf(strCont);  // 20261031 ZJH 轮廓文件的临时名
                m_model.WriteShapeModel(strTmpModel.toStdString().c_str());  // 20261031 ZJH write_shape_model：模型写到临时名
                m_contours.WriteObject(strTmpCont.toStdString().c_str());    // 20261031 ZJH 模型轮廓写到临时名
                // 20261031 ZJH 训练摘要写到临时名，写不成就放弃这次提交
                if (!writeModelJsonTmp(spec, strStem, dCentRow, dCentCol, pErr)) {
                    // 20260908 ZJH 摘要 .tmp 都没写成（磁盘满/权限），此时一份都还没提交——把前两份 .tmp 清掉即可，
                    // **不**动正式 json：盘上那套旧资产此刻仍然是自洽的，删它等于白毁一份还能用的模型
                    dropTmpFiles({strModel, strCont, strJson});
                    m_bHasModel = false;  // 20261031 ZJH 落盘失败：本实例也按没有模型处理
                    return false;         // 20261031 ZJH 训练失败（原因已写进 pErr）
                }
                // 20260908 ZJH SM 后续波 W1-3：第二阶段——按 contours → gshm → model.json 集中提交（顺序与失败处理
                // 的全部理由见 commitAssets 上方）。失败文案点名的是**正式路径**，用户在资产目录里能直接对上号
                QString strFailed;
                // 20260908 ZJH SM 后续波 W2-0（W1 评审 Minor 3）：文案按 json 是否真的从盘上消失分两支。删成功
                // （或本来就不存在）＝读侧已经失效，用户重训一次即可；删失败＝盘上还留着一份会让读侧静默算错位姿的
                // 旧摘要，必须让用户先手动删掉，绝不能像原先那样一律写「已删除」
                bool bJsonRemoved = false;
                // 20261031 ZJH 三份临时文件依次改成正式名，有一份不成就报错
                if (!commitAssets({strCont, strModel, strJson}, &strFailed, &bJsonRemoved)) {
                    // 20261031 ZJH 按旧摘要删没删掉分两种文案
                    if (pErr) *pErr = bJsonRemoved
                        ? QCoreApplication::translate("ShapeMatchTool", "提交模型资产失败（无法替换旧文件）：%1；已删除 %2，请重新训练").arg(strFailed, strJson)
                        : QCoreApplication::translate("ShapeMatchTool", "提交模型资产失败（无法替换旧文件）：%1；无法删除 %2，请手动删除后重新训练").arg(strFailed, strJson);
                    m_bHasModel = false;  // 20261031 ZJH 本实例按没有模型处理
                    return false;         // 20261031 ZJH 训练失败
                }
            } catch (HalconCpp::HException&) {  // 20261031 ZJH 写模型或轮廓时 HALCON 抛了
                // 20260909 ZJH 修复轮 1（B）：WriteShapeModel/WriteObject 中途抛了——**在锁内**清掉可能已经落盘的
                // 孤儿 .tmp（三份临时名分别是 <stem>.tmp.gshm、<stem>.contours.tmp.hobj、<stem>.model.tmp.json），
                // 再把异常原样抛出去；正式资产此刻一份都没动过，读侧看到的仍是上一次训练那套自洽的组合
                dropTmpFiles({strModel, strCont, strJson});
                throw;  // 20261031 ZJH 原样再抛，交给外层 catch 译成文案
            }
        }
        m_dRefRow = dRefRow;  // 20261031 ZJH 快照这份模型的参考原点：行
        m_dRefCol = dRefCol;  // 20261031 ZJH 参考原点：列
        m_strNoModelReason.clear();  // 20261031 ZJH 有模型了，清掉作废原因
        m_bHasModel = true;          // 20261031 ZJH 标记模型可用
        return true;                 // 20261031 ZJH 训练成功
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 训练或落盘中途抛异常
        m_bHasModel = false;         // 20261031 ZJH 本实例没有可用模型
        // 20260908 ZJH 收尾波 C3：训练中途抛异常时，把可能已经落盘的三份 `.tmp` 清掉。走到这里的典型情形是
        // 「.gshm 的 .tmp 写成功、.contours 的 .tmp 写到一半抛了」——commitTmpFile 自己那条失败路径早就清过 .tmp，
        // 但「还没走到 commit 就抛了」这一半原先没人管，会在资产目录里留下孤儿 `.tmp` 文件：它不会被任何读路径
        // 用到（读的永远是正式名），却一直占着盘，还让下一个人排查资产目录时多一份看不懂的噪声。
        // 用正式路径反推临时名（tmpPathOf 与写侧同一个函数，不会算出不同的名字）；不存在就跳过，remove 失败也
        // 不改变本函数的返回值——训练已经失败了，清理是尽力而为，不该反过来盖掉真正的失败原因
        // 20260908 ZJH SM 后续波 W1-3：原先这里内联一个 dropTmp lambda，与提交路径要用的清理逻辑一模一样；
        // 提成文件级的 dropTmpFiles 后两边共用一份（含 assetStem 为空时三条路径都是空串、没有 .tmp 可清的判断）。
        // 三份临时名分别是 <stem>.tmp.gshm、<stem>.contours.tmp.hobj、<stem>.model.tmp.json
        // 20260909 ZJH 修复轮 1（B）：清理**已经上移**到文件相自己的 catch 里（在锁内做，做完 `throw;` 到这儿）。
        // 本处不再清：走到这里而没经过文件相的那一半（ReadImage/训练本身抛异常）根本没写过任何 .tmp，无可清；
        // 而在这里清等于在**锁外**动同一批临时名，正是 C1 要堵的撞法。本 catch 从此只负责把异常译成人话文案
        // 20260907 ZJH 裁定 T4-2：负区域离最终轮廓太近/相交时，HALCON 自己在 TrainGenericShapeModel 内部就先抛
        // H_ERR_SM_CL_CONT（8515），根本走不到本函数下面那段训练后的 contours∩clutter 后置检查（那段检查因此退化成
        // 纵深防御，兜住 HALCON 内部校验万一比预期宽松的情形）——把这条路径的中文文案直接落在这里翻译，而不是让用户
        // 看着一句「训练失败（...）：HALCON error #8515: Shape model contour too near to clutter region」猜原因
        if (e.ErrorCode() == kErrClutterTooNear) {
            // 20261105 ZJH P6 评审 6：自动让开过、加宽一倍仍不够——说让过多宽（免得以为负区域原样没动）
            if (pErr) {
                *pErr = m_nClutterTrimFailPx > 0
                            ? QCoreApplication::translate("ShapeMatchTool", "负区域离模型轮廓太近（HALCON #8515）：已自动让开 %1 px 仍不够——把负区域画得离轮廓再远些，或把金字塔层数调小").arg(m_nClutterTrimFailPx)
                            : QCoreApplication::translate("ShapeMatchTool", "负区域与模型轮廓相交或过近（HALCON #8515），请把负区域画在轮廓之外");
            }
            return false;
        }
        // 20260917 ZJH 大图训练失败复盘：09-13 那次是 #8510——20 MP 图左侧三分之一纯黑，模板缺省 ROI 正落在黑角上，全自动对比度
        // 也提不出一个点；用户看到的是英文原文。译成中文并说清该怎么办（区域画到有轮廓的地方 / 阈值放低或改自动）
        if (e.ErrorCode() == kErrTooFewPoints) {
            // 20261031 ZJH 原因说清可能的缘由与怎么改，附上参考图路径
            if (pErr) *pErr = QCoreApplication::translate("ShapeMatchTool", "训练区里提不出足够的边缘点（HALCON #8510）：模型区域可能落在空白、全黑或全饱和处，或对比度阈值设得太高——"
                                             "把模型区域画到有清晰轮廓的地方，或把对比度/低阈设为 0（自动）再训。参考图：%1").arg(strRef);
            return false;  // 20261031 ZJH 训练失败
        }
        // 20260917 ZJH #8675 正常情况下已被 ShapeMatchParams::fromSet 的跨键校验拦在前面；这里是纵深防御（两个阈值都 auto、
        // HALCON 估出的阈值仍低于 min_contrast 时会走到这里）
        if (e.ErrorCode() == kErrEmptyRegion) {
            // 20261031 ZJH 模型区域为空（#3111）：提示区域多半画在了参考图之外
            if (pErr) *pErr = QCoreApplication::translate("ShapeMatchTool", "参考图上的模型区域为空（HALCON #3111）：区域可能画在参考图之外，参考图多半不是当前工作图——先点「训练」用当前帧作参考图。参考图：%1").arg(strRef);
            return false;  // 20261031 ZJH 训练失败
        }
        // 20261031 ZJH 最小对比度高于对比度阈值（#8675）：正常已被参数校验拦住，这里兜底
        if (e.ErrorCode() == kErrMinContrast) {
            // 20261031 ZJH 原因说清该调哪个参数
            if (pErr) *pErr = QCoreApplication::translate("ShapeMatchTool", "最小对比度高于对比度阈值（HALCON #8675）：把 minContrast 调低，或把对比度阈值设为 0（自动）。参考图：%1").arg(strRef);
            return false;  // 20261031 ZJH 训练失败
        }
        // 20261031 ZJH 其他错误：原样带上 HALCON 原文与参考图
        if (pErr) *pErr = QCoreApplication::translate("ShapeMatchTool", "训练失败（%1）：%2").arg(strRef, QString::fromUtf8(e.ErrorMessage().Text()));
        return false;      // 20261031 ZJH 训练失败
    }
}
// 20260920 ZJH 多模板增量：盘上**这一份模板**的资产要是还配套，就直接读回来，不重训。
//
// 为什么非做不可：`modelBuildInputsDiffer` 比的是 templates **整串**，所以改一个模板名、
// 取消一个勾选、甚至界面把数组重新序列化一遍，都会让整个节点判「建模输入变了」→ trainAll。
// 没有本函数时 trainAll 就是 N 份全量重训：20 MP 的图上一份要几秒，五个模板就是半分钟起步，
// 而且**同步**跑在 applyParams 上（界面会整个卡住）。有了它，只有**真的变了的那几份**才重训。
//
// 判据逐条对齐 loadModel（写侧与读侧必须同口径），差别只在两处：
//   · 摘要按 spec 算（buildDigest(m_params, spec)），所以比的是**这一份模板**的模型区/掩模/负区域；
//   · 标识串**不进判据**。model_identifier 不在摘要里（buildInputsJson 不含它），而 HALCON 的
//     set_generic_shape_model_param 文档写明它是「覆盖当前标识串」、没有"只能训练前设"的限制——
//     于是**改名的代价是零**：载入后改标识即可，不必为了一个名字重训几秒钟的模型。
bool ShapeMatchTool::tryLoadSlot(const TrainSpec& spec, ModelSlot* pSlot) const {
    if (!pSlot) return false;  // 20261031 ZJH 没给输出槽：不读
    const QString strStem = assetStemOf(spec);              // 20261031 ZJH 这一份模板的资产主干名
    if (strStem.isEmpty()) return false;                    // 没有参考图也没有模型文件：无从找起
    // 20260920 ZJH 与 train/loadModel 抢的是同一批文件，按主干名持同一把锁（并发契约见本文件 assetLockFor）
    const std::shared_ptr<std::mutex> pAssetLock = assetLockFor(strStem);
    const std::lock_guard<std::mutex> lockAssets(*pAssetLock);  // 20261031 ZJH 持锁到函数返回
    const QString strModel = modelPathOf(strStem);              // 20261031 ZJH 模型文件路径
    if (!QFile::exists(strModel)) return false;                 // 20261031 ZJH 模型文件不在：重训
    try {  // 20261031 ZJH 读模型要碰 HALCON，异常一律按重训处理
        double dCentRow = 0, dCentCol = 0;                      // 20261031 ZJH 训练域重心（摘要里记的）
        QString strDigest, strTrainedRef;                       // 20261031 ZJH 摘要里的建模输入指纹，与训练用的参考图
        int nSmoothApplied = 0;  // 20261031 ZJH 训练时的平滑尺寸
        // 摘要读不出来（文件缺/损坏/缺重心键）→ 重训。这里**不写 pErr**：返回 false 的含义是
        // 「这一份要重训」而不是「出错了」，把它写成错误会让调用方误以为该中止
        double dDefRow = 0, dDefCol = 0;   // 20261103 ZJH 模型自己的缺省参考点（从轮廓训的才与重心不同）
        if (!readModelJsonOf(strStem, &dCentRow, &dCentCol, &strDigest, &strTrainedRef, &nSmoothApplied, nullptr, &dDefRow, &dDefCol)) return false;
        if (strDigest != buildDigest(m_params, spec)) return false;   // 按旧建模参数训的，不认
        // 换了参考图同样不认（与 loadModel 里那条 Important 1 同一条理由、同一种规范化比法）
        if (!spec.strRefImage.isEmpty()
            && normalizePathKey(abi::resolveRecipePath(strTrainedRef)) != normalizePathKey(abi::resolveRecipePath(spec.strRefImage))) {
            return false;  // 20261031 ZJH 参考图换了：重训
        }
        HalconCpp::HShapeModel model;  // 20261031 ZJH 读回来的模型
        model.ReadShapeModel(strModel.toStdString().c_str());  // 20261031 ZJH read_shape_model：从盘上读回
        // 负区域事实位问模型本身，不从 clutterFile 推（与 loadModel 里那条 Minor 同款）
        const bool bClutter = QString::fromUtf8(model.GetGenericShapeModelParam(HalconCpp::HTuple("use_clutter"))[0].S().Text())
                              == QStringLiteral("true");
        // 说好带负区域却没带：宁可重训（20261105 ZJH P6 评审 1：训练时负区域整块贴着轮廓、让掉了的照认——摘要里记着 clutterDropped）
        if (!spec.strClutterFile.isEmpty() && !bClutter && !clutterDroppedOf(strStem)) return false;
        // 20260920 ZJH 与 train 共用同一套换算：两处各写一遍迟早分叉，而分叉的表现是
        // 「训练时的原点与载入后的原点不一样」——重训一次坐标就跳一下，极难查
        double dSlotRefRow = 0, dSlotRefCol = 0;
        applyOriginTo(model, spec, dCentRow, dCentCol, dDefRow, dDefCol, &dSlotRefRow, &dSlotRefCol);  // 20261031 ZJH 下发原点并算出这份模型的参考点
        // 20260920 ZJH 标识串照 spec 现设（**不是**沿用盘上那份）：改名不必重训，见本函数头部
        if (!spec.strName.isEmpty()) setParam(model, "model_identifier", HalconCpp::HTuple(spec.strName.toUtf8().constData()));
        // 20260920 ZJH 查找参数必须给这一份补上。漏掉的后果实测过：读回来的模板用的是模型文件里
        // 存着的那套旧 min_score / angle_end，于是它在图上**一个都匹不到**，而另一份刚训的照常匹到——
        // 表现成"改了个名字，其中一个模板就不认了"，极难往"载入路径漏了一句"上想
        applySearchParamsTo(model);
        pSlot->model = model;  // 20261031 ZJH 填进槽：模型
        pSlot->contours = model.GetShapeModelContours(1);  // 20261031 ZJH 第 1 层（原分辨率）的模型轮廓
        pSlot->strName = spec.strName;                     // 20261031 ZJH 模板名
        pSlot->dRefRow = dSlotRefRow;                      // 20261031 ZJH 参考点行
        pSlot->dRefCol = dSlotRefCol;                      // 20261031 ZJH 参考点列
        pSlot->nSmoothApplied = nSmoothApplied;            // 20261031 ZJH 平滑尺寸
        pSlot->bClutter = bClutter;                        // 20261031 ZJH 是否带负区域
        return true;    // 20261031 ZJH 读回成功，不用重训
    } catch (const HalconCpp::HException&) {               // 20261031 ZJH 读模型抛异常
        return false;   // 模型文件是坏的/版本不认：重训，不抛给上层
    }
}

// 20261031 ZJH 按模板列表逐个训练（盘上配套的直接读回），全部成功才整体换上。失败返回假并写 pErr，多模板时内存里的旧模板原样保留
bool ShapeMatchTool::trainAll(QString* pErr) {
    const QVector<TemplateEntry> vecTpl = m_params.templateList();  // 20261031 ZJH 模板列表（空 = 单模板）
    // 20260920 ZJH 没配模板列表 = 单模板：原样走老路，m_slots 里放这一份，行为一个字不变
    if (vecTpl.isEmpty()) {
        m_slots.clear();  // 20261031 ZJH 清掉旧槽
        if (!train(currentSpec(), pErr)) return false;  // 20261031 ZJH 按节点级参数训一份，失败交出原因
        ModelSlot slot;   // 20261031 ZJH 这一份装进唯一的槽
        slot.model = m_model;  // 20261031 ZJH 模型
        slot.contours = m_contours;                     // 20261031 ZJH 轮廓
        slot.dRefRow = m_dRefRow;                       // 20261031 ZJH 参考点行
        slot.dRefCol = m_dRefCol;                       // 20261031 ZJH 参考点列
        slot.nSmoothApplied = m_nSmoothApplied;         // 20261031 ZJH 平滑尺寸
        slot.bClutter = m_bClutter;                     // 20261031 ZJH 是否带负区域
        m_slots.push_back(slot);                        // 20261031 ZJH 放进槽列表
        return true;  // 20261031 ZJH 训练成功
    }

    // 20260920 ZJH 多模板：逐个训。**先全部训完再整体换上**——中途某一个失败时，
    // 内存里那套旧模板要原封不动地留着。否则用户改坏了第 3 个模板，前 2 个已经被换成新的、
    // 第 3 个又没成，产线上跑的就是一套"半新半旧"的组合，而且没有任何东西显示它处在这个状态
    QVector<ModelSlot> vecNew;
    vecNew.reserve(vecTpl.size());  // 20261031 ZJH 按模板条数预留
    int nOn = 0;                    // 20261031 ZJH 启用的模板个数
    // 20260920 ZJH train() 失败时会把 m_model / m_bHasModel 这几个**单模型成员**改掉（它按单模板的口径收尾）。
    // 多模板下"中途失败要原封不动"就不能只护住 m_slots——这几个别名也得存一份，失败时一起还原，
    // 否则 m_slots 还是旧的一套、m_model 却指向失败那次的残留，两者说的不是同一件事
    const HalconCpp::HShapeModel modelPrev = m_model;
    const HalconCpp::HXLDCont    contPrev = m_contours;  // 20261031 ZJH 旧轮廓
    const bool   bHadModelPrev = m_bHasModel;            // 20261031 ZJH 旧的「有没有模型」
    const double dRefRowPrev = m_dRefRow, dRefColPrev = m_dRefCol;  // 20261031 ZJH 旧参考点
    const int    nSmoothPrev = m_nSmoothApplied;                    // 20261031 ZJH 旧平滑尺寸
    const bool   bClutterPrev = m_bClutter;              // 20261031 ZJH 旧负区域位
    // 20261031 ZJH 失败时把这几个单模型成员还原成调用前的样子
    const auto restorePrev = [&] {
        m_model = modelPrev; m_contours = contPrev; m_bHasModel = bHadModelPrev;  // 20261031 ZJH 模型、轮廓与有无模型
        m_dRefRow = dRefRowPrev; m_dRefCol = dRefColPrev;  // 20261031 ZJH 参考点
        m_nSmoothApplied = nSmoothPrev; m_bClutter = bClutterPrev;                // 20261031 ZJH 平滑尺寸与负区域位
    };
    // 20261031 ZJH 逐个模板：能读盘就读，读不了才训
    for (const TemplateEntry& e : vecTpl) {
        if (!e.bOn) continue;   // 没勾选的不训：既省时间，也免得一个用户已经弃用的模板因为参考图丢了而挡住整条线
        ++nOn;                  // 20261031 ZJH 记下启用的模板数，一个都没有时下面按没模型处理
        TrainSpec spec;         // 20261031 ZJH 这一份模板的训练输入
        spec.strRefImage = e.strRefImage;  // 20261031 ZJH 参考图
        spec.roi = e.roi;                  // 20261031 ZJH 模型区域
        spec.strMaskFile = e.strMaskFile;  // 20261031 ZJH 掩模
        spec.strClutterFile = e.strClutterFile;  // 20261031 ZJH 负区域
        spec.strName = e.strName;         // 20261031 ZJH 模板名（模型标识）
        spec.bHasOrigin = e.bHasOrigin;   // 20260920 ZJH 原点十字：每份模板各一个
        spec.dOriginRow = e.dOriginRow;   // 20261031 ZJH 原点十字的行
        spec.dOriginCol = e.dOriginCol;   // 20261031 ZJH 原点十字的列
        // 20260920 ZJH strModelFile 留空：多模板时资产主干名一律按**各自的参考图**推。
        // 节点级那个 modelFile 是单模板时代的"指定一份模型文件"，多模板下它无法表达 N 份，直接不用

        // 20260920 ZJH **增量**：盘上这一份还配套就直接读回来。改一个模板的名字/取消一个勾选时，
        // 其余 N-1 份走的都是这条路——否则 20 MP 的图上改个名字要等半分钟，而且卡在界面线程上
        ModelSlot slotLoaded;
        // 20261031 ZJH 盘上资产还配套：直接用读回来的
        if (tryLoadSlot(spec, &slotLoaded)) {
            vecNew.push_back(slotLoaded);  // 20261031 ZJH 收进新槽列表
            continue;
        }
        // 20261031 ZJH 训这一份，失败就带上模板名报错并还原
        if (!train(spec, pErr)) {
            // 20260920 ZJH 先把原因取出来再拼，别在 arg() 里读同一个正在被赋值的对象
            const QString strWhy = pErr ? *pErr : QString();
            // 20261031 ZJH 原因前面加上模板名
            if (pErr) *pErr = QCoreApplication::translate("ShapeMatchTool", "模板「%1」训练失败：%2").arg(e.strName, strWhy);
            restorePrev();   // m_slots 与这几个别名一起回到本次调用之前的样子
            return false;    // 20261031 ZJH 整体失败
        }
        ModelSlot slot;      // 20261031 ZJH 训好的这一份装进槽
        slot.model = m_model;  // 20261031 ZJH 模型
        slot.contours = m_contours;  // 20261031 ZJH 轮廓
        slot.strName = e.strName;    // 20261031 ZJH 模板名
        slot.dRefRow = m_dRefRow;    // 20261031 ZJH 参考点行
        slot.dRefCol = m_dRefCol;    // 20261031 ZJH 参考点列
        slot.nSmoothApplied = m_nSmoothApplied;  // 20261031 ZJH 平滑尺寸
        slot.bClutter = m_bClutter;              // 20261031 ZJH 是否带负区域
        vecNew.push_back(slot);                  // 20261031 ZJH 收进新槽列表
    }
    // 20261031 ZJH 一个启用的模板都没有
    if (nOn == 0) {
        // 20260920 ZJH 一个都没勾：参数本身合法（用户可能正在逐个取消勾选），
        // 但确实没有可用模型——按"没训练"处理，由 run() 报 ConfigError 说人话
        m_slots.clear();
        m_bHasModel = false;  // 20261031 ZJH 没有可用模型
        // 20261031 ZJH 作废原因：至少勾选一个
        m_strNoModelReason = QCoreApplication::translate("ShapeMatchTool", "模板列表里一个启用的模板都没有：至少勾选一个");
        return true;          // 20261031 ZJH 参数本身合法，run 会报配置错
    }
    // 20260920 ZJH 全部成功，整体换上。m_model / m_dRefRow… 指向**第一个**启用的模板，
    // 让只认单模型的老代码路径（叠加、检视、applySearchParams）继续有一个确定的对象可用
    // 20260920 ZJH **平滑尺寸必须全节点一致**。查找时只做一次高斯（run() 用单个 m_nSmoothApplied），
    // 而纹理模板那套自动逻辑是按**每个模板自己的参考图内容**在 {3,5,7,9} 里挑尺寸的——两个纹理量不同的
    // 模板训完就会拿到不同的 smoothApplied。被选中的那个尺寸对其余模板是错的边缘剖面：分数整体塌陷
    // 或干脆匹不到，而且一条错都不报。这里当场拦住并说清怎么办，别让它变成"现场调半天查不出原因"
    for (const ModelSlot& sl : vecNew) {
        if (sl.nSmoothApplied == vecNew.front().nSmoothApplied) continue;  // 20261031 ZJH 与第一份一致：没问题
        // 20261031 ZJH 平滑尺寸不一致：点名两个模板与各自的尺寸，说清怎么改
        if (pErr) *pErr = QCoreApplication::translate("ShapeMatchTool", "模板「%1」训练时用的平滑尺寸是 %2，而模板「%3」是 %4——"
                                         "查找时整幅图只能按一个尺寸平滑，两者必有一个匹不准。"
                                         "请把「纹理模板」关掉、或把「模板平滑」手工填成同一个数")
                              .arg(sl.strName).arg(sl.nSmoothApplied)
                              .arg(vecNew.front().strName).arg(vecNew.front().nSmoothApplied);
        restorePrev();  // 20261031 ZJH 还原旧的单模型成员
        return false;   // 20261031 ZJH 整体失败
    }
    m_slots = vecNew;   // 20261031 ZJH 全部成功：整体换上新槽
    m_model = m_slots.front().model;  // 20261031 ZJH 老成员指向第一个启用的模板
    m_contours = m_slots.front().contours;  // 20261031 ZJH 轮廓
    m_dRefRow = m_slots.front().dRefRow;    // 20261031 ZJH 参考点行
    m_dRefCol = m_slots.front().dRefCol;    // 20261031 ZJH 参考点列
    m_nSmoothApplied = m_slots.front().nSmoothApplied;  // 20261031 ZJH 平滑尺寸
    m_bClutter = m_slots.front().bClutter;              // 20261031 ZJH 负区域位
    m_bHasModel = true;                     // 20261031 ZJH 标记模型可用
    m_strNoModelReason.clear();             // 20261031 ZJH 清掉作废原因
    return true;  // 20261031 ZJH 训练成功
}

// 20261031 ZJH 单模板：盘上的模型要是与当前建模参数、参考图都配套就读回来。读回返回真，任何一条对不上返回假，能说清的原因写进 pErr
bool ShapeMatchTool::loadModel(QString* pErr) {
    if (isLegacyModelFile()) return false;   // 裁定 R1：旧 .shm 不读
    const QString strModel = modelPath();    // 20261031 ZJH 模型文件路径（空 = 无从找起）
    // 20260909 ZJH C1/C2 修复轮 1（Minor 4）：空 stem（既没有 modelFile 也没有 refImage）在**取锁之前**就早退——
    // 否则登记表里会多出一条键为空串的表项，那把锁谁都不该用，纯属噪声
    if (strModel.isEmpty()) return false;
    // 20260909 ZJH U1-d 终审 C1：读侧同样按 assetStem 持锁——与写侧（train 的 commitAssets）抢的是同一批文件。
    // 不加锁时，另一条线程的 commitTmpFile 正走在 remove(旧) 与 rename(.tmp) 之间，这里的 exists() 会看到
    // 「文件不存在」、或者 ReadShapeModel 打开到一半文件被换掉。锁从 exists() 一直罩到 ReadShapeModel 之后，
    // 之后的 GetShapeModelContours/applySearchParams 全在内存里做，顺手一起罩着也只是几微秒，换来一段直白的代码
    const std::shared_ptr<std::mutex> pAssetLock = assetLockFor(assetStem());
    const std::lock_guard<std::mutex> lockAssets(*pAssetLock);  // 20261031 ZJH 持锁到函数返回
    if (!QFile::exists(strModel)) return false;                 // 20261031 ZJH 模型文件不在：读不了
    try {                      // 20261031 ZJH 读模型要碰 HALCON
        double dCentRow = 0, dCentCol = 0;                      // 20261031 ZJH 训练域重心（摘要里记的）
        QString strDigest;     // 摘要文件里记的建模输入 MD5；缺键时是空串
        QString strTrainedRef;  // 摘要文件里记的参考图（训练这份模型时用的那张）；缺键时是空串
        int nSmoothApplied = 0;   // 20260917 ZJH 训练时对参考图做过的平滑尺寸，查找侧照做
        double dDefRow = 0, dDefCol = 0;   // 20261103 ZJH 模型自己的缺省参考点（从轮廓训的摘要里记了外接矩形中心；没记 = 训练域重心）
        if (!readModelJsonOf(assetStem(), &dCentRow, &dCentCol, &strDigest, &strTrainedRef, &nSmoothApplied, pErr, &dDefRow, &dDefCol)) return false;   // 没有摘要就不知道原点在参考图哪里，不能拿 ROI 中心冒充
        // 20260909 ZJH U1-d 终审 C2：**盘上这份模型是不是按当前这组建模参数训的**——不是就不认。
        // 起因：applyParams 里 bTrainRequested/bSourceChanged/bBuildInputsChanged 都带 `m_bParamsEverSet &&`，
        // 新实例的首次调用三者恒为 false，于是只走 loadModel()。本地执行器每次没有缓存实例时都是这条路：
        // 用户在设置窗口改了建模参数、还没来得及训练，执行器就拿盘上按**旧参数**训的模型跑完并提示「全部正常」——
        // 找得到、分数正常、一条错都不报，而那次训练其实根本没发生。这里逐字比对摘要，对不上就作废模型：
        // applyParams 现有流程会接着走「有参考图就当场重训 / 没有就让 run() 报 ConfigError」，与 C1 那条裁定同款。
        // 20260909 ZJH C1/C2 修复轮 1（Minor 6，措辞订正）：落进这个分支的有两种资产，别把它们混成一句话——
        //   · **缺** paramDigest 键（本次修复之前训的老资产）：strDigest 是**空串**，与任何摘要都不等
        //   · 键在、但值是按**旧口径**（整个参数集的 MD5）算的：strDigest **非空**，只是与新口径算出来的不相等
        // 两种都无从证明模型与当前建模参数配套，一律要求重训
        // 20260909 ZJH 修复轮 1（Minor 7）：这里**不写** m_strNoModelReason —— applyParams 在 loadModel 失败且没有
        // 参考图可重训时会用 `未训练：%1`.arg(strErr) 原样写一遍（本文件 applyParams 末段），两处写同一句纯属重复
        if (strDigest != buildDigest(m_params, currentSpec())) {   // 20260920 ZJH 单模板：currentSpec() 就是节点级那三个字段，指纹逐位不变
            m_bHasModel = false;  // 20261031 ZJH 盘上模型作废
            // 20261031 ZJH 原因：摘要不匹配，要重训
            if (pErr) *pErr = QCoreApplication::translate("ShapeMatchTool", "磁盘上的模型是按另一组建模参数训练的（摘要不匹配），请填 refImage 或递增 trainRequest 重训");
            return false;         // 20261031 ZJH 读不了
        }
        // 20260909 ZJH C1/C2 修复轮 1（Important 1）：**换了参考图**同样不许静默复用。摘要（buildInputsJson）里
        // 故意**不含** refImage —— 它是「模型来源」而不是建模输入，含进去会把「第一个实例训、第二个实例只给
        // modelFile 直接读盘复用」这条既有能力废掉（消费侧的 refImage 本来就是空的）。于是漏了这条路：
        //   · 新实例：applyParams 里 bSourceChanged 带 `m_bParamsEverSet &&`，首次调用恒为 false，根本不比来源
        //   · 老实例：bSourceChanged 为真也只是把它路由到 loadModel()，而 loadModel 只看摘要，摘要又不含 refImage
        // 结果是「换了参考图、建模参数没动」时照旧读回按**旧参考图**训的模型，一条错都不报。这里补上：
        // **仅当当前 refImage 非空**（用户确实指定了参考图）才要求它与摘要里记的那张一致；refImage 为空时
        // 直接跳过（消费侧只给 modelFile 的复用路径原样不动）。
        // 比的是两边**解析后**的路径（abi::resolveRecipePath + normalizePathKey）而不是原始串：同一张图在方案里
        // 可以写成相对 recipes 的相对路径、绝对路径或 ${HALCONEXAMPLES}/… 三种写法，比原始串会把同一张图判成
        // 「换了参考图」而白重训一次；规范化还顺手抹平 `a/./x`、反斜杠与 Windows 大小写（详见 normalizePathKey）
        if (!m_params.refImage().isEmpty()
            && normalizePathKey(abi::resolveRecipePath(strTrainedRef)) != normalizePathKey(abi::resolveRecipePath(m_params.refImage()))) {
            m_bHasModel = false;  // 20261031 ZJH 盘上模型作废
            // 20261031 ZJH 原因：两张参考图对不上，要重训
            if (pErr) *pErr = QCoreApplication::translate("ShapeMatchTool", "参考图与训练时不同（%1 ≠ %2），请重训").arg(strTrainedRef, m_params.refImage());
            return false;         // 20261031 ZJH 读不了
        }
        // 20260922 ZJH **装这一份之前先把槽清空**。本函数只在单模板路径被调（上面 applyParams 里
        // `templateList().isEmpty() && loadModel()`），装的是「一份」模型；而 m_slots 若还留着上一轮多模板
        // 训出来的 N 份，applySearchParams 与 run() 都是「槽非空就用槽、否则才用 m_model」——
        // 刚装进来的这一份会被整个晾在一边，节点拿一套**已经不在配置里**的模板在跑，一条错都不报。
        //
        // **具体是怎么错的**（第一版注释我把机理写反了，订正如下）：run() 分支判的是
        // `!m_params.templates().trimmed().isEmpty()`，即**当前参数**而不是 m_slots 是否为空——
        // 所以清空模板之后 run() 本来就走单模型路径，陈旧的槽它碰都不碰。真正出事的是
        // **applySearchParams()**：它判的恰恰是 m_slots.isEmpty()（就在它开头那句），
        // 而本函数末尾就调了它一次。于是——
        //   ① 配 2 个模板训一次，m_slots = 2；
        //   ② 清空模板清单，而节点级 refImage 为空（只有 modelFile 的复用型节点）
        //      → 落到「没有参考图可重训」那条死路，m_bHasModel = false，槽原封不动；
        //   ③ 下次只改了查找期键 → !m_bHasModel → 走到这里装回单模板模型，
        //      随后的 applySearchParams() 把相似度/角度窗/个数/重叠/贪婪度/亚像素/超时
        //      **全写进那 2 份陈旧的槽**，刚装进来的 m_model 一个字都没收到——
        //      它带着训练时烘进去的那套参数在跑，用户改了参数却毫无反应，一条错都不报。
        // 清空即"以 m_model 为准"，正是这条路要的语义。
        // 注意只能清在**不会再去 trainAll** 的地方：trainAll 自己有一条"中途失败原封不动还原 m_slots"的保证，
        // 提前清会把它的快照变成空的，反而弱化既有承诺
        m_slots.clear();
        m_model.ReadShapeModel(strModel.toStdString().c_str());  // 20261031 ZJH read_shape_model：从盘上读回
        // 20260907 ZJH 修复轮 1（Minor）：m_bClutter 是「这份模型训练时是否带了负区域」的事实位，应该问模型本身（use_clutter），
        // 不能只从当前 clutterFile 是否非空推断——旧写法在 clutterFile 为空但模型其实带了负区域时会把 m_bClutter 错记成 false，
        // run() 就会跳过 clutter_score 读取、把它当成 NaN 输出，实际上模型里这个字段是有意义的
        const HalconCpp::HTuple htUseClutter = m_model.GetGenericShapeModelParam(HalconCpp::HTuple("use_clutter"));
        // 20261031 ZJH 模型的 use_clutter 为 true 即训练时带了负区域
        m_bClutter = QString::fromUtf8(htUseClutter[0].S().Text()) == QStringLiteral("true");
        // 20261031 ZJH 参数里有负区域、模型却没带
        // 20261105 ZJH P6 评审 1：训练时负区域整块让掉了（摘要 clutterDropped）——模型本来就不带，照认
        if (!m_params.clutterFile().isEmpty() && !m_bClutter && !clutterDroppedOf(assetStem())) {
            // 20260907 ZJH V1 兜底（spec §5.4）：读回的模型若没带负区域，宁可重训也不能带着「以为有负区域」的模型跑
            if (pErr) *pErr = QCoreApplication::translate("ShapeMatchTool", "模型文件未保存负区域，请重新训练");
            return false;  // 20261031 ZJH 读不了，要重训
        }
        // 20261103 ZJH 模型自己的缺省参考点：从轮廓训的摘要里记了外接矩形中心，从图像训的（与老资产）就是训练域重心——原点偏移相对它下发，
        // 参考点仍是「重心 + 偏移」（与 applyOriginTo 同一口径；从轮廓的模型原来按重心下发，参考点偏到外接矩形中心那边）
        setParam(m_model, "origin_row", HalconCpp::HTuple(dCentRow + m_params.originRow() - dDefRow));  // 20261031 ZJH 下发原点偏移：行（20261103 ZJH 相对模型缺省参考点）
        setParam(m_model, "origin_column", HalconCpp::HTuple(dCentCol + m_params.originCol() - dDefCol));  // 20261031 ZJH 原点偏移：列（同上）
        m_contours = m_model.GetShapeModelContours(1);  // 20261031 ZJH 取第 1 层（原分辨率）的模型轮廓
        applySearchParams();                 // 20261031 ZJH 查找期参数写进模型
        m_dRefRow = dCentRow + m_params.originRow();    // 20261031 ZJH 参考原点行 = 训练域重心加偏移
        m_dRefCol = dCentCol + m_params.originCol();    // 20261031 ZJH 参考原点列
        m_nSmoothApplied = nSmoothApplied;   // 20260917 ZJH 与模型同生同死
        m_bTextureMode = false;              // 只从盘上读时不知道当初走没走纹理模式；摘要里的 textureMode 只给检视看
        m_strNoModelReason.clear();          // 20261031 ZJH 清掉作废原因
        m_bHasModel = true;                  // 20261031 ZJH 标记模型可用
        return true;  // 20261031 ZJH 读回成功
    } catch (HalconCpp::HException& e) {     // 20261031 ZJH 读模型或下发参数抛异常
        m_bHasModel = false;                 // 20261031 ZJH 没有可用模型
        // 20261031 ZJH 原因带上模型路径与 HALCON 原文
        if (pErr) *pErr = QCoreApplication::translate("ShapeMatchTool", "读模型失败（%1）：%2").arg(strModel, QString::fromUtf8(e.ErrorMessage().Text()));
        return false;                        // 20261031 ZJH 读不了
    }
}
// 20261031 ZJH 应用一组参数：先整体校验成新参数，再按变了什么决定重训、读盘或只下发查找期参数。参数非法或训练失败返回假
bool ShapeMatchTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    ShapeMatchParams next;  // 20261031 ZJH 新的一组参数（校验过了才替换）
    if (!next.fromSet(params, pErr)) return false;  // 20261031 ZJH 校验不过：拒绝，当前参数不动
    // 20261031 ZJH 训练计数变了：用户点了「训练」（首次应用不算）
    const bool bTrainRequested = m_bParamsEverSet && next.trainRequest() != m_params.trainRequest();
    const bool bSourceChanged = m_bParamsEverSet && next.modelSourceDiffers(m_params);  // 20261031 ZJH 模型来源变了（参考图、模型文件或训练计数）
    // 20261031 ZJH 建模输入变了（区域、掩模、对比度等训练期参数）
    const bool bBuildInputsChanged = m_bParamsEverSet && next.modelBuildInputsDiffer(m_params);
    m_params = next;  // 20261031 ZJH 换上新参数
    m_bParamsEverSet = true;  // 20261031 ZJH 记下已应用过参数，之后才比变化
    QString strErr;           // 20261031 ZJH 训练或读盘的出错原因
    // 20261031 ZJH 用户点了训练：一律重训
    if (bTrainRequested) {
        if (!trainAll(&strErr)) { if (pErr) *pErr = strErr; return false; }  // 20261031 ZJH 训练失败：交出原因并拒绝
        return true;          // 20261031 ZJH 训好了，接受
    }
    // 20261031 ZJH 建模输入变了：盘上的旧模型不能再直接用
    if (bBuildInputsChanged) {
        // 20260907 ZJH 终审 C1 的正题（随 SM Task 3 扩到掩模/负区域/缩放/原点等全部训练期键）：建模输入改了，磁盘上那份模型是按
        // **旧输入**训的，读回来必错。有参考图就当场重训（属性表拖 ROI/改建模参数的默认路径，用户不必再记得点「训练」）；
        // 没有参考图就让模型作废，让 run() 明明白白报 ConfigError —— 宁可停线，也绝不能带着一个「像个数」的系统偏移继续判合格
        m_bHasModel = false;
        // 20261011 ZJH Q2c-T1：**参考图路径也一起换了**（模板制作页的候选生效、撤回到某一版）——先试读盘。
        // 候选在离线实例里已按这组建模输入训好、写在它自己的主干名下（参考图是新名字，从不覆盖），
        // 产线这里再训一遍纯属浪费，20 MP 要卡住工位线程 4–26 秒。loadModel 只在摘要与参考图路径都对得上时才认，
        // 对不上照旧往下重训——与「只改建模输入、路径不变」那条老路（不读盘、一律重训）互不相干。
        // 只管单模板：多模板的 trainAll 本来就逐份 tryLoadSlot
        if (bSourceChanged && m_params.templateList().isEmpty() && loadModel(&strErr)) return true;
        // 20260920 ZJH 同上：多模板时参考图在条目里，节点级 refImage 为空也照样有东西可训
        if (!m_params.templateList().isEmpty() || !m_params.refImage().isEmpty()) {
            if (!trainAll(&strErr)) { if (pErr) *pErr = strErr; return false; }  // 20261031 ZJH 训练失败：交出原因并拒绝
            return true;  // 20261031 ZJH 训好了，接受
        }
        // 20260922 ZJH 模型在这里已被判作废（m_bHasModel = false），槽也必须一起作废——
        // 留着的话，下一次 applyParams 只要走到 loadModel 之外的任何一条"成功"路径，
        // run() 就会拿这批陈旧的槽接着跑。与 loadModel 里那次清空是同一条不变式：
        // **m_slots 永远描述当前真正装着的那套模型**
        m_slots.clear();
        // 20261031 ZJH 作废原因：说清为什么不能复用、该怎么做
        m_strNoModelReason = QCoreApplication::translate("ShapeMatchTool", "未训练：模型区域/建模参数已改，而磁盘上的模型是按旧输入训的（不能复用），又没有参考图可重训 —— 请填 refImage 或递增 trainRequest 重训");
        return true;   // 20260904 ZJH 参数本身合法，applyParams 不算失败；不合格的是「当前没有可用模型」这个状态，由 run() 报
    }
    // 20261031 ZJH 当前没有模型或模型来源变了：先读盘，读不了再训
    if (!m_bHasModel || bSourceChanged) {
        m_bHasModel = false;  // 20261031 ZJH 先按没有模型算
        // 20260920 ZJH 多模板时**不走 loadModel**：它读的是「一份」模型（按节点级 modelFile/refImage 推的那一份），
        // 而多模板的资产是 N 份、各按自己的参考图命名。让它去读只会读到其中某一份，然后以为整个节点已经就绪——
        // 那是「只装上了一个模板却当成全都在」的静默错。多模板一律重训
        if (m_params.templateList().isEmpty() && loadModel(&strErr)) return true;
        // 20260920 ZJH 多模板：参考图在**每个条目里**，节点级的 refImage 是空的——
        // 只判 refImage 非空的话，配了模板列表的节点会一路掉到下面报「没有模型文件也没有参考图」，
        // 而它明明有两个模板等着训。这里把「有模板列表」也算成"有东西可训"
        if (!m_params.templateList().isEmpty() || !m_params.refImage().isEmpty()) {
            if (!trainAll(&strErr)) { if (pErr) *pErr = strErr; return false; }  // 20261031 ZJH 逐个模板训练，失败就交出原因并拒绝这组参数
            return true;  // 20261031 ZJH 训好了，接受
        }
        // 20260922 ZJH 同上那条不变式：走到这里就是"当前没有可用模型"，槽不能留
        m_slots.clear();
        // 20261031 ZJH 填的是旧版 .shm 经典模型：作废原因说清本版本不再读、要重训
        if (isLegacyModelFile()) m_strNoModelReason = QCoreApplication::translate("ShapeMatchTool", "未训练：模型文件 %1 是旧版经典模型（.shm），本版本不再读取，请填 refImage 并点「训练」重建").arg(m_params.modelFile());
        // 20261031 ZJH 否则读盘时报过错：作废原因写成「未训练：」加那条错误
        else if (!strErr.isEmpty()) m_strNoModelReason = QCoreApplication::translate("ShapeMatchTool", "未训练：%1").arg(strErr);
        return true;  // 20261031 ZJH 参数照收，run 会按作废原因报配置错
    }
    // 20260907 ZJH 只改了查找期键：经典 API 每次 find 传参，通用 API 的参数住在模型里，不写进去等于没改
    try {
        applySearchParams();  // 20261031 ZJH 查找期参数逐个写进全部模型
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 取值非法时 HALCON 会抛
        // 20260907 ZJH 修复轮 1（Minor）：这条路径不重训、不过 train()/loadModel() 的 try/catch，`SetGenericShapeModelParam`
        // 本身也可能因为非法取值（如 angle_start>angle_end）抛异常；不接住会直接终止进程，必须转成 applyParams 失败返回
        if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text());
        return false;  // 20261031 ZJH 拒绝这组参数
    }
    return true;       // 20261031 ZJH 接受
}
// 20261031 ZJH 跑一帧形状匹配：先清输出，再在输入图（或搜索框）里查找，写位姿、基准、检查项与叠加。找不到与超时是业务结果（状态 Ok），HALCON 其他异常才记 Failed
abi::ToolStatus ShapeMatchTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧的结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 「没找到」的数值占位
    // 20261031 ZJH 每轮开头先把输出写成缺省：没找到或早退时下游读到的就是这一套
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});  // 20261031 ZJH 判定先记不通过
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});    // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    table.setScalar(ctx.strNode, QStringLiteral("found"), {false});       // 20261031 ZJH 先记没找到
    table.setScalar(ctx.strNode, QStringLiteral("count"), {0});           // 20261031 ZJH 找到个数先记 0
    table.setScalar(ctx.strNode, QStringLiteral("score"), {0.0});         // 20261031 ZJH 分数先记 0
    // 20261031 ZJH 位置、角度、缩放与杂波分数先记 NaN
    for (const char* szKey : {"row", "col", "angle", "scaleRow", "scaleCol", "clutterScore"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    // 20260928 ZJH ⑤b P5b：穴位三项一并清（变长模式不写；单跑沿用上一轮的表时不留上一轮穴位模式的值）
    for (const char* szKey : {"rows", "cols", "angles", "scores", "scaleRows", "scaleCols", "templateNames", "bases", "clutterScores",
                              "cavityFilled", "filled", "outside"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {});
    // 20260920 ZJH 多模板：模板名与其余标量一样，每轮开头先清成空串——上一轮的值留在表里，
    // 这一轮没找到时下游会读到上一件的模板名
    table.setScalar(ctx.strNode, QStringLiteral("templateName"), {QString()});
    // 20261031 ZJH 没有可用模型：报配置错
    if (!m_bHasModel) {
        // 20261031 ZJH 有作废原因就原样报出，否则说没有模型文件也没有参考图
        ctx.strError = m_strNoModelReason.isEmpty() ? QCoreApplication::translate("ShapeMatchTool", "未训练：没有模型文件也没有参考图") : m_strNoModelReason;
        return abi::ToolStatus::ConfigError;  // 20261031 ZJH 配置错
    }
    // 20261031 ZJH 表里没有输入图：接线错误，报 BadInput
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QCoreApplication::translate("ShapeMatchTool", "没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {  // 20261031 ZJH HALCON 调用全包在里面
        HalconCpp::HImage img = table.image(m_params.imageFrom());  // 20261031 ZJH 取本帧输入图（下面可能就地换成灰度或平滑后的图）
        // 20260929 ZJH 讲义精读 P2（TDD）：与训练端同一条规矩——多通道先 Rgb1ToGray。
        // 本节点的三种度量（use_polarity / ignore_global / ignore_local）只认单通道，HALCON 对多通道搜索图
        // 「只用第 1 通道且不报错」（create_shape_model 文档原文）：训练看亮度、查找看红通道，两边不是同一张图，
        // 红通道对比度差的零件静默丢分乃至找不到（用例：红通道平、绿蓝有零件，修复前 found=false）。
        // 放在平滑之前：训练端也是先转灰度再平滑
        if (img.CountChannels()[0].L() > 1) img = img.Rgb1ToGray();
        // 20260917 ZJH 纹理模板：模型是在平滑过的参考图上训的，输入图要做同样的平滑，边缘剖面才对得上（20 MP 高斯 7 实测 6 ms）
        if (m_nSmoothApplied > 0) img = img.GaussFilter(static_cast<Hlong>(m_nSmoothApplied));
        // 20260912 ZJH A3-T1 搜索区域：此前对**整幅图**做 FindGenericShapeModel。在半导体这类超高分辨率
        // 相机上（29 MP / 150 MP）这是纯浪费——零件只占视野一小块，金字塔顶层仍要把整幅扫一遍。
        // searchMode=roi 时先 ReduceDomain 再查找，HALCON 只在 domain 内找候选。
        // 两点契约写在这里，免得日后被当成 bug：
        //   · 判据是**实例中心（模型参考点）**落在 domain 内，轮廓可以探出框外——这是 HALCON 的既有语义，
        //     所以参数提示里要求用户给框留余量，算子不替他外扩（外扩多少只有现场知道）；
        //   · 区域过基准坐标系，与其余八个带 ROI 的算子同一套（像素口径 + 旋转 + A1-T4 的尺度）。
        //     形状匹配通常是基准的**生产者**、此时 hoBase 是单位阵、这段等于恒等变换；但它也可以接在
        //     另一个定位之后做二级精定位，那时就该跟随，不该在这里破例
        HalconCpp::HImage imgSearch = img;
        QVector<abi::OverlayItem> ovPre;  // 20261031 ZJH 排在实例轮廓之前的叠加（搜索框）
        // 20261031 ZJH 只在搜索框里找
        if (m_params.searchMode() == QStringLiteral("roi")) {
            const Rect1 sr = m_params.searchRoi();  // 20261031 ZJH 参考图坐标下的搜索框（轴对齐）
            const double dRow0 = (sr.dR1 + sr.dR2) * 0.5, dCol0 = (sr.dC1 + sr.dC2) * 0.5;  // 20261031 ZJH 搜索框中心
            // rect1 折成 rect2 再过基准系：基准系带旋转时轴对齐框会变成旋转框，按 r1c1r2c2 直接生成方向是错的
            // （与八个 ROI 算子 placeRoi 的 else 分支同一套折算：列差配 Len1、行差配 Len2）
            double dLen1 = std::abs(sr.dC2 - sr.dC1) * 0.5;
            double dLen2 = std::abs(sr.dR2 - sr.dR1) * 0.5;  // 20261031 ZJH 行差的一半配 Len2
            const abi::BaseLengthScale scBase = abi::lengthScaleOfBase(ctx.hoBase, 0.0);  // 20261031 ZJH 基准系在两个轴向上的尺度
            dLen1 *= scBase.dAlongLen1;                      // 20261031 ZJH Len1 按尺度缩放
            dLen2 *= scBase.dAlongLen2;                      // 20261031 ZJH Len2 按尺度缩放
            const abi::BasePoint ptBase = abi::transformBasePoint(ctx.hoBase, dRow0, dCol0);  // 20261031 ZJH 框中心过基准系（像素口径）
            const double dPhi = abi::rotationOfBase(ctx.hoBase);  // 20261031 ZJH 基准系的旋转角
            HalconCpp::HRegion regSearch;                    // 20261031 ZJH 当前图上的搜索框区域
            regSearch.GenRectangle2(ptBase.dRow, ptBase.dCol, dPhi, dLen1, dLen2);            // 20261031 ZJH 生成旋转矩形
            imgSearch = img.ReduceDomain(regSearch);         // 20261031 ZJH 把输入图的定义域缩到框里
            // 搜索框照常画出来（Info 色）：现场一眼看得出"只在这块找"，也看得出框是不是画偏了
            abi::OverlayItem itSearch; itSearch.kind = abi::OverlayKind::Rect; itSearch.color = abi::OverlayColor::Info;
            const double dCos = std::cos(dPhi), dSin = std::sin(dPhi);  // 20261031 ZJH 旋转角的余弦与正弦
            // 20261031 ZJH 两条半轴的列、行分量（与 rectOverlay 同一套几何）
            const double dAx = dLen1 * dCos, dAy = -dLen1 * dSin, dBx = dLen2 * dSin, dBy = dLen2 * dCos;
            // 20261031 ZJH 四个角依次为左上、右上、右下、左下（x 为列、y 为行）
            itSearch.pts = {QPointF(ptBase.dCol - dAx - dBx, ptBase.dRow - dAy - dBy), QPointF(ptBase.dCol + dAx - dBx, ptBase.dRow + dAy - dBy),
                            QPointF(ptBase.dCol + dAx + dBx, ptBase.dRow + dAy + dBy), QPointF(ptBase.dCol - dAx + dBx, ptBase.dRow - dAy + dBy)};
            ovPre.push_back(itSearch);  // 20261031 ZJH 搜索框排进叠加
        }
        Hlong nCount = 0;               // 20261031 ZJH 找到的实例个数
        // 20260920 ZJH 多模板（用户 09-20）：把**启用的那些模型一起**丢给 HALCON，而不是逐个查再自己合并。
        // 20260920 ZJH **更正一条我先前写错的注释**：数组查找**默认并不跨模型**去重。
        // set_generic_shape_model_param 的文档写明——'max_overlap_global_enable' 决定重叠是否
        // 「对所有找到的实例、不分模型」计算；'num_matches_global_enable' 决定 num_matches 限的是
        // **总数**还是每个模型各自的数。两者缺省都是按模型算，于是 N 个模板时：
        //   · 「查找个数 = 1」会变成每个模板各返回 1 个、总共 N 个；
        //   · 同一个实物被两个相近模板各匹一次，会报成两个重叠的实例 → count 翻倍、
        //     rows/cols 列表也翻倍，下游按 count 取坐标会把同一个零件处理两遍。
        // 所以多模板时必须把这两个开关打开，让 numMatches / maxOverlap 保持用户预期的
        // 「整节点总数 / 跨模板去重」口径。单模板时一个字都不下发（那两个键对单模型没有意义）。
        // 文档另有两条硬要求，都已在别处落地：各模型的 model_identifier 必须互不相同（否则抛异常，
        // 由 ShapeMatchParams::fromSet 的跨键校验拦住）；各模型的 min_contrast 应当相同
        // （我们本来就是全节点一个 minContrast 参数，天然满足；TrainSpec 的注释里写明了别把它挪进模板）
        HalconCpp::HGenericShapeModelResult res;
        // 20260920 ZJH 判据是「**配没配模板列表**」，不是「模型个数 > 1」。
        // 用个数判的后果：两个模板的节点被现场临时取消勾选一个、只剩一个模型时会落回单模型分支，
        // templateName 变成空串——而下游「按模板名走不同上下限」那条分支会整条落空、用错限，
        // 不报错也不落日志。配了列表就一直走多模板口径，哪怕此刻只启用了一个
        const bool bMultiTpl = !m_params.templates().trimmed().isEmpty();
        // 20261031 ZJH 多模板：把全部模型一起交给 HALCON 查一次
        if (bMultiTpl) {
            QVector<HalconCpp::HShapeModel> vecModels;  // 20261031 ZJH 参与查找的模型
            vecModels.reserve(m_slots.size());          // 20261031 ZJH 按槽数预留
            // 20261031 ZJH 逐个已训好的模板
            for (const ModelSlot& sl : m_slots) {
                // 20260920 ZJH 两个 global 开关逐模型下发（通用 API 的参数住在模型里，不写进去等于没设）
                setParam(sl.model, "num_matches_global_enable", HalconCpp::HTuple("true"));
                setParam(sl.model, "max_overlap_global_enable", HalconCpp::HTuple("true"));  // 20261031 ZJH 重叠去重跨模板算
                vecModels.push_back(sl.model);  // 20261031 ZJH 收进模型数组
            }
            // 20261031 ZJH 包成 HALCON 的模型数组
            const HalconCpp::HShapeModelArray arrModels(vecModels.constData(), vecModels.size());
            // 20261031 ZJH find_generic_shape_model：一次查全部模型，出结果句柄与实例个数
            res = HalconCpp::HShapeModel::FindGenericShapeModel(imgSearch, arrModels, &nCount);
        } else {  // 20261031 ZJH 单模板
            // 单模板：原样走老路。不为了"代码统一"把跑了几个月的既有路径也改道
            res = m_model.FindGenericShapeModel(imgSearch, &nCount);
        }
        // 20260928 ZJH ⑤b P5b（R9）：示教了穴位 = 固定穴位模式（一个都没找到也走它：各穴都算空，列表照样按穴对齐）
        const QVector<QPointF> vecCavRef = cavity::parseCavities(m_params.cavities());
        // 20261031 ZJH 一个都没找到
        if (nCount <= 0) {
            if (!vecCavRef.isEmpty()) return runCavities(ctx, table, vecCavRef, {}, ovPre);  // 20261031 ZJH 固定穴位模式：各穴都算空，交给穴位分支写表
            // 20260912 ZJH A3-T1：没找到时也要把搜索框画出来——"框画偏了导致找不到"是最常见的现场情形，
            // 看不见框就只能猜。与八个 ROI 算子「出图分支也照画框」同一条约定
            if (!ovPre.isEmpty()) table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ovPre));
            ctx.strError = cavity::notFoundText(m_params.minScore());  // 20261031 ZJH 提示「未找到」，带上查找最低分数
            return abi::ToolStatus::Ok;   // 找不到是业务结果
        }
        // 20260920 ZJH 多模板：模板名跟着实例走。放进 Inst 而不是另存一个并行数组——
        // 下面有三种排序（分数/行/列），并行数组排完就与实例对不上了，而这种错位不会报错、
        // 只会让"这个件是哪个模板匹到的"静默张冠李戴
        // 20260920 ZJH nSlot：这一实例是**哪一份模板**匹到的（m_slots 的下标；-1 = 单模板，用老成员）。
        // 用户 09-20 纠正了一件要紧的事：多模板不是"一个节点找几种不同的东西"，而是**同一个目标的几种长相**
        // （不同批次/光照/产品版本），模板1 匹不上就让模板2 顶上，省得产品一变就回去重做模板。
        // 于是 N 份模板必须落在**同一个坐标系**里、对下游表现得跟单模板一模一样。
        // 做不到这一点的根子就是这个下标：不知道是谁匹到的，就只能拿第一个槽的参考点/轮廓/负区域位去顶，
        // 而那三样在 base、叠加、clutter_score 三处**都**被用到了（详见下面三处的注释）
        // 20260928 ZJH ⑤b P5b：Inst 挪到类里（定义在本文件末尾之前的 ShapeMatchTool::Inst），runCavities 要用同一个结构
        QVector<Inst> vec;
        // 20260920 ZJH 标识串 → 槽下标。建一次查 N 次，别在每个实例上线性扫 m_slots
        QHash<QString, int> mapSlot;
        if (bMultiTpl) {  // 20261031 ZJH 多模板才要这张表
            // 20261031 ZJH 逐槽登记：模板名对应槽下标
            for (int i = 0; i < m_slots.size(); ++i) mapSlot.insert(m_slots.at(i).strName, i);
        }
        // 20261031 ZJH 逐个实例读出位姿、分数与所属模板
        for (Hlong i = 0; i < nCount; ++i) {
            const HalconCpp::HTuple sel(i);   // 裁定 R7：0 起下标
            Inst in;  // 20261031 ZJH 这一实例
            in.dRow = res.GetGenericShapeModelResult(sel, "row")[0].D();  // 20261031 ZJH 行（HALCON 位姿口径，下面换成实际像素位置）
            in.dCol = res.GetGenericShapeModelResult(sel, "column")[0].D();  // 20261031 ZJH 列（同上）
            in.dAngle = res.GetGenericShapeModelResult(sel, "angle")[0].D();  // 20261031 ZJH 角度（弧度）
            in.dSr = res.GetGenericShapeModelResult(sel, "scale_row")[0].D();  // 20261031 ZJH 行方向缩放
            in.dSc = res.GetGenericShapeModelResult(sel, "scale_column")[0].D();  // 20261031 ZJH 列方向缩放
            in.dScore = res.GetGenericShapeModelResult(sel, "score")[0].D();      // 20261031 ZJH 匹配分数
            // 20260920 ZJH 负区域位要按**这一实例所属的模板**判。用第一个槽的会错两头：
            // 模板1 没带负区域而模板2 带了 → 模板2 的实例明明有 clutter_score 却被写成 NaN，判定那条线整条失效；
            // 反过来模板1 带了而模板2 没带 → 向一个没有 clutter 的模型读 clutter_score，HALCON 直接抛。
            // 这一句要排在读标识之后，所以下面把它挪了位置（nSlot 那时才算得出来）
            in.dClutter = dNaN;
            // 20261031 ZJH 这一实例的 hom_mat_2d：模型坐标到当前图的变换
            in.hoHom = HalconCpp::HHomMat2D(res.GetGenericShapeModelResult(sel, "hom_mat_2d"));
            // 20261029 ZJH 全仓审核 P3a：上面读的 row/column 是 HALCON 位姿口径（hom_mat_2d 把模型原点按 point_2d 搬过去的位置），
            // 带旋转时与参考点（模型原点 / 原点十字）此刻的实际像素位置差 (A − I)·(0.5, 0.5)，180° 约 1.41 px；下游位置修正、几何运算、
            // 像素转物理都把 row/col 当「点」用。这里换成实际像素位置，后面的输出、排序、穴位归位、叠加全用它；base 仍用 hoHom 建（不受影响）
            const abi::BasePoint ptPx = abi::poseOriginPixel(in.hoHom);   // 20261029 ZJH 模型原点经 hom_mat_2d 按像素口径的落点
            in.dRow = ptPx.dRow;                                           // 20261029 ZJH 实际像素位置：行
            in.dCol = ptPx.dCol;                                           // 20261029 ZJH 实际像素位置：列
            // 20260920 ZJH 多模板才读标识：单模板时根本没设 model_identifier，读它会抛异常。
            // 用 m_slots.size() 判而不是"试着读一下看会不会抛"——用异常做分支在热路径上代价高得离谱
            if (bMultiTpl) {
                // 20261031 ZJH 读这一实例的模型标识（即模板名）
                const HalconCpp::HTuple htId = res.GetGenericShapeModelResult(sel, "model_identifier");
                // 20261031 ZJH 读到了就转成模板名
                if (htId.Length() > 0) in.strTpl = QString::fromUtf8(htId[0].S().Text());
                // 20260920 ZJH 查不到就**留 -1**（回落到老成员），不要默认成 0。
                // 默认 0 等于"不知道是谁匹到的就当成模板1"——那正是本次要修的错，只不过换了个地方发生
                in.nSlot = mapSlot.value(in.strTpl, -1);
            }
            // 20260920 ZJH 现在 nSlot 有了，按这一实例自己的模板决定读不读 clutter_score
            const bool bInstClutter = in.nSlot >= 0 ? m_slots.at(in.nSlot).bClutter : m_bClutter;
            // 20261031 ZJH 这一实例的模板训练时带了负区域，才读杂波分数
            if (bInstClutter) in.dClutter = res.GetGenericShapeModelResult(sel, "clutter_score")[0].D();
            vec.push_back(in);  // 20261031 ZJH 收进实例列表
        }
        // 20260907 ZJH 排序：score 保持 HALCON 顺序（分数降序）；row/col 按位置，stable 保证并列时仍按分数
        if (m_params.sortBy() == QStringLiteral("row")) std::stable_sort(vec.begin(), vec.end(), [](const Inst& a, const Inst& b) { return a.dRow != b.dRow ? a.dRow < b.dRow : a.dCol < b.dCol; });
        // 20261031 ZJH 按列排：列相同再比行
        else if (m_params.sortBy() == QStringLiteral("col")) std::stable_sort(vec.begin(), vec.end(), [](const Inst& a, const Inst& b) { return a.dCol != b.dCol ? a.dCol < b.dCol : a.dRow < b.dRow; });
        if (!vecCavRef.isEmpty()) return runCavities(ctx, table, vecCavRef, vec, ovPre);   // 20260928 ZJH ⑤b P5b：按穴归位
        const Inst& first = vec.front();  // 20261031 ZJH 排序后的第一个实例：标量与 base 都取它
        // 20260907 ZJH base：参考图坐标 → 当前图坐标 = 先把参考图点平移到模型坐标系（原点在 refRow/refCol），再套 HALCON 的 hom_mat_2d（含尺度）
        // 20260920 ZJH **这里一律减第一份模板的参考点，不是"匹到的那一份"的**。
        // 我一度改成后者（理由是「谁匹到的就用谁的参考点」），评审把代数摊开之后证明方向是反的，现已退回。
        // 记 d_k = 零件在第 k 张参考图里的位置，e_k = 模型区质心相对零件的偏移，于是 ref_k = d_k + e_k。
        // 下游 ROI 的坐标 q 活在**示教那张图**（第一份模板的参考图）的坐标系里，所以正确的映射是
        // hom_k(q − d_1 − e_k)：
        //   · 减 ref_k（"谁匹到用谁的"）→ 残差 d_1 − d_k，即「零件在两张参考照片里分别停在哪」。
        //     不同批次重拍、夹具挪过，差几十上百像素是常态，**用户无从控制**；
        //   · 减 ref_1（本行）→ 残差 e_1 − e_k，即「两次框得一不一样」，**用户能控制**。
        // 所以减 ref_1 才是可救的那一种。
        //
        // 而真正把残差归零的是**每份模板自己的原点十字**（用户 09-20：「增加一个可以拖动的十字架，
        // 定位成功了输出十字架的坐标就好了，这样不管几个模板只要定位成功都能输出同一个像素坐标」）：
        // 十字架落在同一个物理点 → 各模板的 hom_k 锚的是同一个点、彼此重合 → 本行减谁都一样，
        // 残差恒为 0。见 TrainSpec::bHasOrigin 与 applyOriginTo()
        HalconCpp::HHomMat2D toModel; toModel.HomMat2dIdentity(); toModel = toModel.HomMat2dTranslate(-m_dRefRow, -m_dRefCol);
        const HalconCpp::HHomMat2D base = first.hoHom.HomMat2dCompose(toModel);  // 20261031 ZJH base = 先平移到模型坐标系，再套第一个实例的变换
        table.setFrameMat(ctx.strNode, QLatin1String(abi::kFieldBase), base);    // 20261031 ZJH 发布基准坐标系，下游 ROI 跟着它走
        // 20260928 ZJH ⑤a P5：逐实例位姿——每个实例自己的 hom_mat_2d 接同一个平移（多模板也一律减第一份模板的参考点，理由见上），
        // 所以 bases[i] 精确、bases[0] 与 base 取自同一个变换
        QVariantList bases;
        // 20261031 ZJH 每个实例自己的基准，转成元组收进列表
        for (const Inst& in : vec) bases << QVariant(abi::homToTuple(in.hoHom.HomMat2dCompose(toModel)));
        table.setScalar(ctx.strNode, QStringLiteral("bases"), bases);  // 20261031 ZJH 逐实例基准写进结果表
        QVariantList rows, cols, angles, scores, srs, scs, tpls;       // 20261031 ZJH 逐实例的各项列表
        QVariantList clutters;   // 20260928 ZJH ⑤b：逐实例杂波分数
        // 20261031 ZJH 按当前排序逐个收集位置、角度（转成度）、分数、缩放、模板名与杂波分数
        for (const Inst& in : vec) { rows << in.dRow; cols << in.dCol; angles << in.dAngle * 180.0 / kPi; scores << in.dScore; srs << in.dSr; scs << in.dSc; tpls << in.strTpl; clutters << in.dClutter; }
        table.setScalar(ctx.strNode, QStringLiteral("row"), {first.dRow});  // 20261031 ZJH 第一个实例的行
        table.setScalar(ctx.strNode, QStringLiteral("col"), {first.dCol});  // 20261031 ZJH 列
        table.setScalar(ctx.strNode, QStringLiteral("angle"), {first.dAngle * 180.0 / kPi});  // 20261031 ZJH 角度（度）
        table.setScalar(ctx.strNode, QStringLiteral("score"), {first.dScore});                // 20261031 ZJH 分数
        table.setScalar(ctx.strNode, QStringLiteral("scaleRow"), {first.dSr});                // 20261031 ZJH 行方向缩放
        table.setScalar(ctx.strNode, QStringLiteral("scaleCol"), {first.dSc});                // 20261031 ZJH 列方向缩放
        table.setScalar(ctx.strNode, QStringLiteral("clutterScore"), {first.dClutter});       // 20261031 ZJH 杂波分数（没带负区域为 NaN）
        // 20260920 ZJH 多模板：第一个实例是哪个模板匹到的（标量，按当前排序的第一条），以及全部实例的模板名。
        // 单模板时两者是空串与一串空串——不省略这两个字段：下游（判定、输出分配表）按字段名取值，
        // 少一个字段会让它们读到"没有这个键"，那与"有键但为空"在界面上是两种表现
        table.setScalar(ctx.strNode, QStringLiteral("templateName"), {first.strTpl});
        table.setScalar(ctx.strNode, QStringLiteral("templateNames"), tpls);       // 20261031 ZJH 全部实例的模板名
        table.setScalar(ctx.strNode, QStringLiteral("clutterScores"), clutters);   // 20260928 ZJH ⑤b
        table.setScalar(ctx.strNode, QStringLiteral("count"), {static_cast<int>(nCount)});  // 20261031 ZJH 找到的实例个数
        table.setScalar(ctx.strNode, QStringLiteral("found"), {true});                      // 20261031 ZJH 找到了
        // 20261031 ZJH 逐实例的行与列
        table.setScalar(ctx.strNode, QStringLiteral("rows"), rows); table.setScalar(ctx.strNode, QStringLiteral("cols"), cols);
        // 20261031 ZJH 逐实例的角度与分数
        table.setScalar(ctx.strNode, QStringLiteral("angles"), angles); table.setScalar(ctx.strNode, QStringLiteral("scores"), scores);
        // 20261031 ZJH 逐实例的两个缩放
        table.setScalar(ctx.strNode, QStringLiteral("scaleRows"), srs); table.setScalar(ctx.strNode, QStringLiteral("scaleCols"), scs);
        // 20260928 ZJH ⑤a P3：找多个时「分数」项看**全部**实例——取最低分。原先只判第 1 个，缺省按分数排 = 最好的那个：
        // 料盘上第 6 个 0.6 分（高于搜索下限 0.5、低于相似度 0.7）节点照样 OK。只找一个（numMatches=1）时逐字不变
        const bool bMultiCfg = m_params.numMatches() != 1;
        double dMinScore = first.dScore;  // 20261031 ZJH 全部实例里的最低分，先取第一个
        for (const Inst& in : vec) dMinScore = std::min(dMinScore, in.dScore);  // 20261031 ZJH 逐个取更小的
        // 20261031 ZJH 最低分不低于相似度下限才算分数合格
        const bool bScoreOk = abi::CheckItem::inRange(dMinScore, m_params.scoreMin(), 1e9);
        const bool bCountOk = m_params.countMin() <= 0 || nCount >= m_params.countMin();  // 20261031 ZJH 个数下限为 0 不判，否则找到的个数要够
        const bool bOk = bScoreOk && bCountOk;  // 20261031 ZJH 分数与个数都过才合格
        QVector<abi::CheckItem> items;          // 20261031 ZJH 检查项
        // 20260928 ZJH ⑤a P3：项名不变（SPC 序列键靠名字）；来源键按配置定（找多个 → 全部分数），同一配置下每帧稳定
        abi::CheckItem itScore; itScore.strName = QStringLiteral("分数");
        // 20261031 ZJH 来源：找多个时指全部分数，只找一个时指单个分数
        itScore.strSource = abi::ResultTable::keyOf(ctx.strNode, bMultiCfg ? QStringLiteral("scores") : QStringLiteral("score"));
        // 20261031 ZJH 值取最低分、下限是相似度下限，收进检查项
        itScore.dValue = dMinScore; itScore.dMin = m_params.scoreMin(); itScore.bOk = bScoreOk; items.push_back(itScore);
        // 20261031 ZJH 设了个数下限才出「个数」这一项
        if (m_params.countMin() > 0) {
            // 20261031 ZJH 名称与来源字段
            abi::CheckItem itCount; itCount.strName = QStringLiteral("个数"); itCount.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("count"));
            // 20261031 ZJH 值、下限、单位与判定，收进检查项
            itCount.dValue = static_cast<double>(nCount); itCount.dMin = m_params.countMin(); itCount.strUnit = QStringLiteral("个"); itCount.bOk = bCountOk; items.push_back(itCount);
        }
        // 20261031 ZJH 检查项写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(items));
        QVector<abi::OverlayItem> ov = ovPre;   // 20260912 ZJH A3-T1：搜索框排在实例轮廓之前
        // 20261031 ZJH 逐个实例画轮廓与序号
        for (int i = 0; i < vec.size(); ++i) {
            // 20260928 ZJH ⑤a P3：找多个时每个轮廓按**自己的分数**着色（原先第 1 个按节点结论、其余一律 Info 色——不合格的那一个在图上看不出来）；
            // 只找一个时同原先（那一个的颜色就是节点结论）
            const bool bInstOk = bMultiCfg ? abi::CheckItem::inRange(vec[i].dScore, m_params.scoreMin(), 1e9) : bOk;
            const abi::OverlayColor color = bInstOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;  // 20261031 ZJH 轮廓按这一实例的结论上色
            // 20260920 ZJH 画**这一实例自己那份模板**的轮廓。原先一律用 m_contours（第一个槽），
            // 于是模板2 匹到的件上画的是模板1 的形状——用户看到的是"轮廓和零件对不上"，
            // 而分数、坐标全都正常，极易被当成匹配不准去调参数，实际上匹配本身没问题
            const HalconCpp::HXLDCont& contInst = vec[i].nSlot >= 0 ? m_slots.at(vec[i].nSlot).contours : m_contours;
            // 20261031 ZJH 把模型轮廓按这一实例的变换搬到当前图上画出来
            ov += contoursToOverlay(contInst.AffineTransContourXld(vec[i].hoHom), color);
            // 20260928 ZJH ⑤a P3：找到不止一个时标序号 1..N（与结果页悬停的序号、「每个都在限内」点名的第几个对上）
            // 20260928 ZJH ⑤b P3a：写成「#k」（R1：原因、判定、导出、图上标签同一记法）；开了逐个检测只找到一个也标
            if (vec.size() > 1 || m_params.perInstance()) {
                abi::OverlayItem tag;  // 20261031 ZJH 序号标签
                tag.kind = abi::OverlayKind::Text;               // 20261031 ZJH 文字叠加
                tag.color = color;     // 20261031 ZJH 与轮廓同色
                tag.pts = {QPointF(vec[i].dCol, vec[i].dRow)};   // 锚点：col = x、row = y
                tag.strText = QStringLiteral("#%1").arg(i + 1);  // 20261031 ZJH 序号从 1 起，写成「#k」
                ov.push_back(tag);     // 20261031 ZJH 加进叠加
            }
        }
        // 20261031 ZJH 第一个实例的原点画十字，按节点结论上色
        ov += originCross(first.dRow, first.dCol, bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng);
        // 20261031 ZJH 叠加写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});  // 20261031 ZJH 本节点判定
        return abi::ToolStatus::Ok;  // 20261031 ZJH 找到了就回 Ok，合不合格看判定
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 查找中 HALCON 抛异常
        // 20261031 ZJH 查找超时（错误码 9400）
        if (e.ErrorCode() == kErrOperatorTimeout) {
            // 20260907 ZJH 裁定 R4：超时是业务「未找到」，不是设备故障；表里的缺省值（found=false、count=0）已经在函数头写好
            // 20260921 ZJH 光说"超时"没用，用户下一步要知道**该动哪个钮**。按代价从大到小点名：
            // 各向异性把尺度搜索变成二维网格（行、列各扫一遍）、相似度太低几乎剪不掉候选、搜索区越大位置越多。
            // 这三项正是用户 09-21 那次 55 秒不返回的三个乘数
            ctx.strError = QCoreApplication::translate("ShapeMatchTool", "超时（%1 ms）——按代价排：缩放模式=各向异性最贵，其次相似度过低（现 %2），再次搜索区过大")
                               .arg(m_params.timeoutMs() > 0 ? m_params.timeoutMs() : 10000)
                               .arg(m_params.minScore(), 0, 'f', 2);
            return abi::ToolStatus::Ok;      // 20261031 ZJH 按业务「未找到」处理
        }
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;      // 20261031 ZJH 其他异常记故障
    }
}

// 20260928 ZJH ⑤b P5b：模型轮廓外接框的短边（模型坐标系里量，与位置无关）；没有轮廓 / 读不出给 40（单穴时自动容差 20）
double ShapeMatchTool::modelShortSide() const {
    try {  // 20261031 ZJH 读轮廓外接框要碰 HALCON，异常时回落缺省值
        HalconCpp::HTuple htR1, htC1, htR2, htC2;                       // 20261031 ZJH 外接框的四个坐标（每条轮廓一组）
        m_contours.SmallestRectangle1Xld(&htR1, &htC1, &htR2, &htC2);   // 每条轮廓一个外接框
        if (htR1.Length() == 0) return 40.0;          // 20261031 ZJH 没有轮廓：按缺省 40
        // 20261031 ZJH 先取第一条轮廓的外接框
        double dMinR = htR1[0].D(), dMinC = htC1[0].D(), dMaxR = htR2[0].D(), dMaxC = htC2[0].D();
        for (Hlong i = 1; i < htR1.Length(); ++i) {   // 并成一个总框
            // 20261031 ZJH 合并左上角
            dMinR = std::min(dMinR, htR1[i].D()); dMinC = std::min(dMinC, htC1[i].D());
            // 20261031 ZJH 合并右下角
            dMaxR = std::max(dMaxR, htR2[i].D()); dMaxC = std::max(dMaxC, htC2[i].D());
        }
        return std::max(1.0, std::min(dMaxR - dMinR, dMaxC - dMinC));  // 20261031 ZJH 取短边，至少 1 像素
    } catch (HalconCpp::HException&) {  // 20261031 ZJH 读不出轮廓
        return 40.0;  // 20261031 ZJH 回落缺省 40
    }
}

// 20261031 ZJH 固定穴位模式的输出：穴位跟输入基准走，实例按最近的穴归位，逐实例列表按穴对齐，判分数、有料穴数与穴位外三项
abi::ToolStatus ShapeMatchTool::runCavities(abi::ToolContext& ctx, abi::ResultTable& table, const QVector<QPointF>& vecCavRef, const QVector<Inst>& vec,
                                            const QVector<abi::OverlayItem>& ovPre) const {
    // ① 穴位跟输入基准走（R9「有上游基准就跟」；没有上游基准时是单位阵，穴位就在示教的位置）。像素口径与卡尺 ROI 同一个助手
    QVector<QPointF> vecCav;   // 穴位在当前图的位置（x = 列、y = 行）
    // 20261031 ZJH 逐个示教穴位过基准系
    for (const QPointF& p : vecCavRef) {
        // 20261031 ZJH 像素口径变换（点的 x 为列、y 为行）
        const abi::BasePoint pt = abi::transformBasePoint(ctx.hoBase, p.y(), p.x());
        vecCav << QPointF(pt.dCol, pt.dRow);  // 20261031 ZJH 收进当前图的穴位
    }
    bool bClamped = false;   // 用户给的容差大于半间距、被钳住了
    // 20261031 ZJH 归位容差：用户值超过半间距就钳住，自动档按穴距或模型短边定
    const double dTol = cavity::toleranceOf(vecCavRef, m_params.cavityTol(), modelShortSide(), &bClamped);
    // ② 找到的个与逐个的值（按 run 排好的顺序）；位姿与变长模式同一个公式（一律减第一份模板的参考点，理由见 run）
    HalconCpp::HHomMat2D toModel;
    toModel.HomMat2dIdentity();  // 20261031 ZJH 先置单位阵
    toModel = toModel.HomMat2dTranslate(-m_dRefRow, -m_dRefCol);  // 20261031 ZJH 平移到第一份模板的参考点
    QVector<cavity::Hit> vecHits;  // 20261031 ZJH 找到的个（位置与分数），归位用
    QVariantList rows, cols, angles, scores, srs, scs, tpls, clutters, bases;  // 20261031 ZJH 逐实例的各项列表（与 vec 同序，即 run 排好的顺序）
    // 20261031 ZJH 逐个实例收集
    for (const Inst& in : vec) {
        vecHits.push_back(cavity::Hit{in.dRow, in.dCol, in.dScore});           // 20261031 ZJH 归位用的位置与分数
        // 20261031 ZJH 位置、角度（度）与分数
        rows << in.dRow; cols << in.dCol; angles << in.dAngle * 180.0 / kPi; scores << in.dScore;
        srs << in.dSr; scs << in.dSc; tpls << in.strTpl; clutters << in.dClutter;  // 20261031 ZJH 缩放、模板名与杂波分数
        // 20261031 ZJH 这一实例的基准
        bases << QVariant(abi::homToTuple(in.hoHom.HomMat2dCompose(toModel)));
    }
    // ③ 归位、按穴对齐写表（列表长度 = 穴位数，空穴无效值；另写 cavityFilled / filled / outside / count）
    const cavity::Assign a = cavity::assign(vecCav, vecHits, dTol);
    // 20261031 ZJH 逐个的列表按穴对齐写表，另写有料标记、有料穴数、穴位外与总个数
    cavity::writeAligned(table, ctx.strNode, a,
                         {{QStringLiteral("rows"), rows}, {QStringLiteral("cols"), cols}, {QStringLiteral("angles"), angles},
                          {QStringLiteral("scores"), scores}, {QStringLiteral("scaleRows"), srs}, {QStringLiteral("scaleCols"), scs},
                          {QStringLiteral("templateNames"), tpls}, {QStringLiteral("clutterScores"), clutters}, {QStringLiteral("bases"), bases}},
                         static_cast<int>(vec.size()));
    // ④ 标量与 base 取第一个有料的穴 k0（R9）；一个都没归上 = 照「没找到」（found 假、标量留 NaN、不发 base）
    const int nK0 = cavity::firstFilled(a);
    // 20261031 ZJH 有有料的穴：标量与 base 按它写
    if (nK0 >= 0) {
        const Inst& k0 = vec[a.vecHitOfCavity[nK0]];  // 20261031 ZJH 这个穴归上的那个实例
        // 20261031 ZJH 发布基准坐标系
        table.setFrameMat(ctx.strNode, QLatin1String(abi::kFieldBase), k0.hoHom.HomMat2dCompose(toModel));
        table.setScalar(ctx.strNode, QStringLiteral("row"), {k0.dRow});  // 20261031 ZJH 行
        table.setScalar(ctx.strNode, QStringLiteral("col"), {k0.dCol});  // 20261031 ZJH 列
        table.setScalar(ctx.strNode, QStringLiteral("angle"), {k0.dAngle * 180.0 / kPi});  // 20261031 ZJH 角度（度）
        table.setScalar(ctx.strNode, QStringLiteral("score"), {k0.dScore});                // 20261031 ZJH 分数
        table.setScalar(ctx.strNode, QStringLiteral("scaleRow"), {k0.dSr});                // 20261031 ZJH 行方向缩放
        table.setScalar(ctx.strNode, QStringLiteral("scaleCol"), {k0.dSc});                // 20261031 ZJH 列方向缩放
        table.setScalar(ctx.strNode, QStringLiteral("clutterScore"), {k0.dClutter});       // 20261031 ZJH 杂波分数
        table.setScalar(ctx.strNode, QStringLiteral("templateName"), {k0.strTpl});         // 20261031 ZJH 模板名
        table.setScalar(ctx.strNode, QStringLiteral("found"), {true});                     // 20261031 ZJH 找到了
    }
    // ⑤ 检查项（R9）：分数按归上穴的算最低分（一个都没归上 = NaN 判不合格）、有料穴数、穴位外；穴位模式不出「个数」
    double dMinScore = std::numeric_limits<double>::quiet_NaN();
    QVector<bool> vecCavOk;   // 各穴结论（有料且分数够）
    // 20261031 ZJH 逐穴：h 是归上的实例下标，-1 = 空穴
    for (int h : a.vecHitOfCavity) {
        const bool bFilled = h >= 0;  // 20261031 ZJH 这一穴有料
        // 20261031 ZJH 有料就参与最低分
        if (bFilled) dMinScore = std::isnan(dMinScore) ? vec[h].dScore : std::min(dMinScore, vec[h].dScore);
        // 20261031 ZJH 这一穴的结论：有料且分数够
        vecCavOk << (bFilled && abi::CheckItem::inRange(vec[h].dScore, m_params.scoreMin(), 1e9));
    }
    abi::CheckItem itScore;  // 20261031 ZJH 分数那一项
    itScore.strName = QStringLiteral("分数");  // 20261031 ZJH 项名不变
    itScore.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("scores"));   // 20261031 ZJH 来源：按穴对齐的全部分数
    itScore.dValue = dMinScore; itScore.dMin = m_params.scoreMin();                       // 20261031 ZJH 值取最低分，下限是相似度下限
    itScore.bOk = abi::CheckItem::inRange(dMinScore, m_params.scoreMin(), 1e9);           // 20261031 ZJH 判定（NaN 判不合格）
    itScore.strNote = cavity::scoreNote(dMinScore, vec.isEmpty(), m_params.minScore());   // 20260929 ZJH 一个根因一行红：缺值时说清为什么
    // 20261031 ZJH 有料穴数那一项
    const abi::CheckItem itFilled = cavity::filledItem(a, abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("filled")));
    // 20261031 ZJH 穴位外那一项
    const abi::CheckItem itOutside = cavity::outsideItem(a, abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("outside")));
    const bool bOk = itScore.bOk && itFilled.bOk && itOutside.bOk;   // S 的 ok = 分数 ∧ 有料穴数 ∧ 穴位外
    // 20261031 ZJH 三项检查写进结果表
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({itScore, itFilled, itOutside}));
    // ⑥ 叠加：搜索框、找到的每一个画它自己那份模板的轮廓（按自己的分数着色）、第一个有料穴的原点十字，再加穴位圈与号码、「空」「外」（Ruling ⑤b-ah）
    QVector<abi::OverlayItem> ov = ovPre;
    // 20261031 ZJH 每个实例画它自己那份模板的轮廓
    for (const Inst& in : vec) {
        const bool bInstOk = abi::CheckItem::inRange(in.dScore, m_params.scoreMin(), 1e9);  // 20261031 ZJH 这一实例分数够不够
        // 20261031 ZJH 这一实例所属模板的轮廓（槽下标为 -1 用老成员）
        const HalconCpp::HXLDCont& contInst = in.nSlot >= 0 ? m_slots.at(in.nSlot).contours : m_contours;
        // 20261031 ZJH 按实例变换搬到当前图，按自己的分数上色
        ov += contoursToOverlay(contInst.AffineTransContourXld(in.hoHom), bInstOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng);
    }
    // 20261031 ZJH 有有料的穴：在它的实例原点画十字
    if (nK0 >= 0) {
        const Inst& k0 = vec[a.vecHitOfCavity[nK0]];  // 20261031 ZJH 那个实例
        // 20261031 ZJH 原点十字按节点结论上色
        ov += originCross(k0.dRow, k0.dCol, bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng);
    }
    QVariantList lstOverlay = abi::overlaysToList(ov);  // 20261031 ZJH 叠加转成列表
    lstOverlay += cavity::overlays(vecCav, a, vecHits, dTol, vecCavOk);  // 20261031 ZJH 追加穴位圈、号码与空 / 外标记
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), lstOverlay);  // 20261031 ZJH 叠加写进结果表
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});            // 20261031 ZJH 本节点判定
    // ⑦ 提示（Ok 状态下的一句话）：一个都没找到；容差被钳住
    QStringList lstHint;
    if (vec.isEmpty()) lstHint << cavity::notFoundText(m_params.minScore());   // 20260929 ZJH 与分数缺值说明同一处取
    // 20261031 ZJH 容差被钳住时说明按多少算
    if (bClamped) lstHint << QCoreApplication::translate("ShapeMatchTool", "穴位容差 %1 大于相邻穴间距的一半，按 %2 算").arg(m_params.cavityTol()).arg(dTol, 0, 'f', 1);
    // 20261031 ZJH 多条提示用分号拼成一句，写进错误串
    ctx.strError = lstHint.join(QCoreApplication::translate("ShapeMatchTool", "；"));
    return abi::ToolStatus::Ok;   // 缺料 / 穴位外是业务结果，不是运行失败
}
}

#include "CalibCodedBoard.h"
#include "CalibTable.h"
#include <QHash>
#include <QSet>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

using namespace HalconCpp;    // 20261031 ZJH 本文件大量用 HALCON 类型，省去命名空间前缀

namespace quartz::vision {
namespace {

// 20260913 ZJH 一次最多收多少个码。**这是本文件最容易栽的一个坑**：
// find_data_code_2d 的 stop_after_result_num 默认是 **1**——找到一个就收工。
// 实测那张图有 4 个码，不设这个参数只会回来 1 个，而且每次参数一变回来的还是**不同的**那一个，
// 看着像「检测不稳定」，实则是它压根没打算找第二个
constexpr Hlong kMaxCodes = 100;

// 20260913 ZJH 棋盘格角点在板坐标里的落点周期。相邻两格的公共角点每 1 格出现一次，
// 所以投回板坐标后应当落在整数格点上（差一个固定的半格偏置，由 ③ 自己量出来）
constexpr double kGridPeriodCell = 1.0;
// 20260913 ZJH 格距自检的两个门槛，**都是在四张真图上量出来的，不是拍的**：
//   · 加密一倍的收成比 = 半格格点数 / 整格格点数。填对时实测 1.21 / 1.24 / 1.34，
//     填大一倍时 2.62 / 3.50 / 3.70。取 2.0，两边各留 1.5 倍余量；
//   · 放粗一倍的收成比 = 双格格点数 / 整格格点数。填对时实测 0.23 / 0.26 / 0.29，
//     填小一倍时 0.74。取 0.5，同样两边有余量。
// 正方点阵加密一倍格点数应当变 4 倍、放粗一倍应当变 1/4，实测离这两个理想值有距离，
// 是因为视场边缘的点收不全、码内部的点又会混进来一些——所以门槛按实测取，不按理论取
constexpr double kHalfPeriodGain   = 2.0;
constexpr double kDoublePeriodKeep = 0.5;  // 20261031 ZJH 放粗一倍的收成比门槛
constexpr double kPi = 3.14159265358979323846;  // 20261031 ZJH 圆周率，算圆均值用

struct Vec2 { double x = 0.0, y = 0.0; };       // 20261031 ZJH 二维向量：装格坐标时是 X、Y，装像素坐标时 x 放 row、y 放 col

// 20260913 ZJH 解析码文本 → 板坐标。两种格式都要认（实测两块板各用一种）：
//   简式 `"80,10"`                 —— 只有一对数，单位是**格**
//   全式 `"75,95 V1 P2 MM"`        —— `X,Y` 之后跟 `V<版本>`、`P<符号跨几格>`、`<单位>`；
//                                     有单位字段时那对数**本身就是物理量**，不再乘格距
// 解析失败返回 false——**不猜**：码文本对不上约定时多半是拿错了板，
// 硬猜会得到一套看着能用的错标定，那是最难查的一种错
bool parseCodeText(const QString& strText, const QString& strSep, CalibBoardCode* pOut) {
    // 20261029 ZJH 审核 P3b1：入口先把本函数负责的解析出参复位成缺省。原先 bUnitFromCode 只在认出单位时置真、从不复位——
    // 同一个对象先解「… MM」再解简式码，单位标志与单位串沿用上一次的，简式格号被当毫米再除格距（0.5 mm 格距下 80 格 → 160 格）。
    // strText / dRow / dCol 不动：检测器把 code.strText 本身当 strText 传进来（同一个对象），码中心由调用方另填
    pOut->nCellX = 0;              // 20261029 ZJH 取整格号 X
    pOut->nCellY = 0;              // 20261029 ZJH 取整格号 Y
    pOut->dCodeX = 0.0;            // 20261029 ZJH 原值 X
    pOut->dCodeY = 0.0;            // 20261029 ZJH 原值 Y
    pOut->bUnitFromCode = false;   // 20261029 ZJH 缺省：没有单位字段
    pOut->strUnit.clear();         // 20261029 ZJH 缺省：单位串为空
    const QStringList lstComma = strText.trimmed().split(strSep);  // 20261031 ZJH 按分隔符切开：前段是 X，后段是 Y 加附加字段
    if (lstComma.size() != 2) return false;                        // 20261031 ZJH 不是恰好两段：不认
    bool bOkX = false;             // 20261031 ZJH X 是否解析成功
    const double dX = lstComma[0].trimmed().toDouble(&bOkX);       // 20261031 ZJH X 的数值
    if (!bOkX) return false;       // 20261031 ZJH X 不是数：不认
    // 逗号之后可能还跟着 " V1 P2 MM"，按空白切开，第一段是 Y，其余是附加字段
    const QStringList lstTail = lstComma[1].trimmed().split(QRegularExpression(QStringLiteral(R"re(\s+)re")),
                                                            Qt::SkipEmptyParts);
    if (lstTail.isEmpty()) return false;  // 20261031 ZJH 分隔符后面是空的：不认
    bool bOkY = false;                    // 20261031 ZJH Y 是否解析成功
    const double dY = lstTail[0].toDouble(&bOkY);  // 20261031 ZJH Y 的数值
    if (!bOkY) return false;                       // 20261031 ZJH Y 不是数：不认
    pOut->nCellX = static_cast<int>(std::lround(dX));  // 20261031 ZJH 取整的 X：给界面显示，简式码也直接当格号用
    pOut->nCellY = static_cast<int>(std::lround(dY));  // 20261031 ZJH 取整的 Y：用途同上
    pOut->dCodeX = dX;   // 20261029 ZJH 全仓审核 A2-17：原值留着（带单位时先除格距再用，不先按整毫米取整）
    pOut->dCodeY = dY;   // 20261029 ZJH 同上
    // 附加字段里找单位：不是 V…/P… 开头、且不是纯数字的那一段就是单位（实测是 "MM"）
    for (int i = 1; i < lstTail.size(); ++i) {
        const QString t = lstTail[i];  // 20261031 ZJH 当前附加字段
        // 20261031 ZJH V 开头是格式版本、P 开头是符号跨几格，都不是单位
        if (t.startsWith(QLatin1Char('V'), Qt::CaseInsensitive)
            || t.startsWith(QLatin1Char('P'), Qt::CaseInsensitive)) continue;
        bool bNum = false;             // 20261031 ZJH 是否纯数字
        t.toDouble(&bNum);             // 20261031 ZJH 试着按数字解析
        if (bNum) continue;            // 20261031 ZJH 纯数字不是单位
        pOut->strUnit = t.toUpper();   // 20261031 ZJH 单位统一成大写
        pOut->bUnitFromCode = true;    // 20261031 ZJH 标记码内容带单位
        break;  // 20261031 ZJH 只认第一个单位字段
    }
    return true;                       // 20261031 ZJH 解析成功
}

// 20260913 ZJH 板→像素的近似映射。**必须支持投影而不能只做仿射**：板是斜着拍的，
// 相机对一个倾斜平面成的像带透视，仿射装不下那一项。实测只用仿射时吸附残差 0.119 格（约 6 px），
// 换成投影 + 用已认的角点迭代重拟之后降到百分之几格
struct BoardMap {
    HHomMat2D hoMat;  // 20261031 ZJH 板到像素（或反向）的二维变换矩阵
    bool      bProjective = false;  // 20261031 ZJH 真为投影矩阵，假为仿射矩阵

    // 20261031 ZJH 把一个点按映射变换过去：板格坐标进、像素 row/col 出（反向映射则相反），失败返回假
    bool toPixel(double dBx, double dBy, double* pRow, double* pCol) const {
        try {                       // 20261031 ZJH HALCON 运算可能抛异常
            if (!bProjective) { *pRow = hoMat.AffineTransPoint2d(dBx, dBy, pCol); return true; }  // 20261031 ZJH 仿射：直接变换
            double dQy = 0.0, dQw = 0.0;  // 20261031 ZJH 齐次坐标的另外两个分量
            const double dQx = hoMat.ProjectiveTransPoint2d(dBx, dBy, 1.0, &dQy, &dQw);           // 20261031 ZJH 投影：按齐次坐标变换
            if (!(std::fabs(dQw) > 1e-12)) return false;  // 20261031 ZJH 齐次分量接近 0：点在无穷远，变换失败
            *pRow = dQx / dQw; *pCol = dQy / dQw;         // 20261031 ZJH 齐次坐标除回普通坐标
            return true;  // 20261031 ZJH 变换成功
        } catch (HException&) { return false; }           // 20261031 ZJH HALCON 抛异常时按失败处理
    }
};

// 20260913 ZJH 拟映射。点够多就走投影（4 点起），否则退回仿射（3 点起）。
// 同时把反向映射也拟出来——投影矩阵没法用 hom_mat2d_invert（那个只认 6 元仿射），
// 把点对反过来再拟一次是既正确又最省事的办法（与 CalibTable 里同一条做法）
bool fitBoardMap(const QVector<Vec2>& vecCell, const QVector<Vec2>& vecPx,
                 BoardMap* pFwd, BoardMap* pInv) {
    const qsizetype n = vecCell.size();   // 20260929 ZJH 点对个数；与容器的 size() 同型，不做收窄
    if (n < 3 || n != vecPx.size()) return false;  // 20261031 ZJH 点不够或两组点数不一致：拟不了
    try {  // 20261031 ZJH HALCON 拟合可能抛异常
        HTuple htCx, htCy, htPr, htPc, htOne;      // 20261031 ZJH 板格 X、板格 Y、像素 row、像素 col、齐次分量 1
        for (int i = 0; i < n; ++i) {              // 20261031 ZJH 逐对装进 HTuple
            htCx.Append(HTuple(vecCell[i].x));     // 20261031 ZJH 板格 X
            htCy.Append(HTuple(vecCell[i].y));    // 20261031 ZJH 板格 Y
            htPr.Append(HTuple(vecPx[i].x));      // 像素 row 放第一槽（与仓库其余部分同口径）
            htPc.Append(HTuple(vecPx[i].y));      // 20261031 ZJH 像素 col
            htOne.Append(HTuple(1.0));            // 20261031 ZJH 齐次分量恒为 1
        }
        const bool bProj = (n >= 4);              // 20261031 ZJH 4 对及以上走投影，否则仿射
        pFwd->bProjective = bProj;                // 20261031 ZJH 正向映射的类型
        pInv->bProjective = bProj;                // 20261031 ZJH 反向映射的类型
        if (bProj) {  // 20261031 ZJH 投影：正反两个方向各用 DLT 拟一次
            pFwd->hoMat.HomVectorToProjHomMat2d(htCx, htCy, htOne, htPr, htPc, htOne, "normalized_dlt");  // 20261031 ZJH 正向：板格到像素
            pInv->hoMat.HomVectorToProjHomMat2d(htPr, htPc, htOne, htCx, htCy, htOne, "normalized_dlt");  // 20261031 ZJH 反向：像素到板格
        } else {      // 20261031 ZJH 仿射：正反两个方向各拟一次
            pFwd->hoMat.VectorToHomMat2d(htCx, htCy, htPr, htPc);  // 20261031 ZJH 正向：板格到像素
            pInv->hoMat.VectorToHomMat2d(htPr, htPc, htCx, htCy);  // 20261031 ZJH 反向：像素到板格
        }
        return true;  // 20261031 ZJH 拟合成功
    } catch (HException&) {  // 20261031 ZJH HALCON 拟合失败
        return false;  // 20261031 ZJH 拟合失败返回假
    }
}

// 20260913 ZJH 两个码就能定姿态（相似变换：平移+旋转+尺度），够用来起步。
// 三个以上走仿射，能一并吃掉板的轻微透视
bool fitFromTwoCodes(const QVector<Vec2>& vecCell, const QVector<Vec2>& vecPx, BoardMap* pOut) {
    if (vecCell.size() < 2) return false;  // 20261031 ZJH 不足两个码：定不了姿态
    const double dDCellX = vecCell[1].x - vecCell[0].x, dDCellY = vecCell[1].y - vecCell[0].y;  // 20261031 ZJH 两个码在板格里的差向量
    const double dDPxR = vecPx[1].x - vecPx[0].x, dDPxC = vecPx[1].y - vecPx[0].y;              // 20261031 ZJH 两个码在像素里的差向量（row、col）
    const double dCellLen = std::hypot(dDCellX, dDCellY);  // 20261031 ZJH 两码在板格里的距离
    if (!(dCellLen > 1e-9)) return false;                  // 20261031 ZJH 两码板坐标重合：定不了尺度
    const double dScale = std::hypot(dDPxR, dDPxC) / dCellLen;  // 20261031 ZJH 尺度：像素距离除以板格距离
    const double dAng = std::atan2(dDPxR, dDPxC) - std::atan2(dDCellY, dDCellX);  // 20261031 ZJH 旋转角：像素方向角减去板格方向角
    const double c = std::cos(dAng) * dScale, s = std::sin(dAng) * dScale;        // 20261031 ZJH 带尺度的余弦与正弦
    // 板 (x, y) → 像素 (row, col)：row = s·x + c·y + tr，col = c·x − s·y + tc
    const double dTr = vecPx[0].x - (s * vecCell[0].x + c * vecCell[0].y);        // 20261031 ZJH row 方向的平移
    const double dTc = vecPx[0].y - (c * vecCell[0].x - s * vecCell[0].y);        // 20261031 ZJH col 方向的平移
    const double arr[6] = {s, c, dTr, c, -s, dTc};  // 20261031 ZJH 拼成 2 行 3 列的仿射矩阵
    try {  // 20261031 ZJH 构造矩阵可能抛异常
        pOut->hoMat = HHomMat2D(HTuple(arr, 6));    // 20261031 ZJH 用 6 个元素构造仿射矩阵
        pOut->bProjective = false;                  // 20261031 ZJH 相似变换是仿射
        return true;  // 20261031 ZJH 起步映射拟好了
    } catch (HException&) {  // 20261031 ZJH 构造失败
        return false;  // 20261031 ZJH 返回失败
    }
}

// 20260913 ZJH 按给定周期把原始角点吸到格点上，返回**去重后**的格点数。
// 只做计数，不产出角点——它是给「格距填错自检」用的对照量：同一批原始角点，
// 网格加密一倍之后能多站住多少个格点。去重是必须的，points_sojka 成簇出点，
// 不去重的话一个格点会被记好几次，两个周期下的数就没法比
int snapCount(const BoardMap& mapInv, const HalconCpp::HTuple& htRow, const HalconCpp::HTuple& htCol,
              double dPeriod, double dTolerance) {
    QSet<qint64> setCell;  // 20261031 ZJH 已吸到的格点编号，去重用
    for (Hlong i = 0; i < htRow.Length(); ++i) {  // 20261031 ZJH 逐个原始角点
        double dBx = 0.0, dBy = 0.0;              // 20261031 ZJH 角点映回的板格坐标
        if (!mapInv.toPixel(htRow[i].D(), htCol[i].D(), &dBx, &dBy)) continue;  // 20261031 ZJH 映射失败的角点跳过
        const double dGx = dBx / dPeriod, dGy = dBy / dPeriod;                  // 20261031 ZJH 按周期归一化
        const double dNx = std::round(dGx), dNy = std::round(dGy);              // 20261031 ZJH 最近的格点编号
        if (std::hypot(dGx - dNx, dGy - dNy) * dPeriod > dTolerance) continue;  // 20261031 ZJH 离格点太远：不算吸到
        // 格点编号做键。加密一倍时编号也翻倍，两套编号互不冲突，正是想要的
        const qint64 nKey = (static_cast<qint64>(std::llround(dNx)) << 32)
                            ^ static_cast<quint32>(static_cast<qint32>(std::llround(dNy)));
        setCell.insert(nKey);  // 20261031 ZJH 记下这个格点
    }
    // 20260929 ZJH 规范审查 P1-1：接口按 int 报数；格子数受标定板行列数所限（百级），显式转换不会越界
    return static_cast<int>(setCell.size());
}

}   // namespace

// 20261029 ZJH 全仓审核 A2-17：见头文件（原样转给本文件的 parseCodeText，检测器与用例走同一份）
bool calibParseBoardCode(const QString& strText, const QString& strSep, CalibBoardCode* pOut) {
    return parseCodeText(strText, strSep, pOut);   // 20261029 ZJH 解析成没成原样交回
}

// 20261029 ZJH 全仓审核 A2-17：见头文件
void calibBoardCodeCell(const CalibBoardCode& code, double dCellPitchMm, double* pCellX, double* pCellY) {
    // 20260913 ZJH 码内容自带单位（如 MM）时那对数字是**毫米**，要先折成「格」才能与棋盘格对齐；简式内容本来就是格
    if (code.bUnitFromCode) {   // 20261029 ZJH 全仓审核 A2-17：带单位——用不取整的原值除格距（原来先按整毫米取整，0.5 mm 板错一格）
        // 20261029 ZJH 除完不再取整：格距填错时（1 mm 板填 2 mm）商本来就是半格，取整会把几个码拉向不同方向、拟出歪的起步映射，
        // 格距自检（半格 / 双格收成比）就量不准了；填对时商本身就是整数，取不取整一样
        *pCellX = code.dCodeX / dCellPitchMm;   // 20261029 ZJH 格坐标 X
        *pCellY = code.dCodeY / dCellPitchMm;   // 20261029 ZJH 格坐标 Y
        return;                                 // 20261029 ZJH 折好了
    }
    *pCellX = code.nCellX;   // 20261029 ZJH 简式：数字本身就是格（整数格号，与原来同口径）
    *pCellY = code.nCellY;   // 20261029 ZJH 同上
}

// 20261031 ZJH 检出一张图上的角点并赋予板坐标：码定身份、鞍点定精度、映射吸附，失败时 strError 写原因
CalibBoardDetection CalibCodedBoardDetector::detect(const HImage& hoImage, const CalibCodedBoardSpec& spec) {
    CalibBoardDetection out;  // 20261031 ZJH 检测结果，缺省为失败
    if (!(spec.dCellPitchMm > 0.0)) {  // 20261031 ZJH 格距不是正数（含 NaN）：拒
        out.strError = QCoreApplication::translate("CalibCodedBoard", "格距必须是正数，收到 %1 mm").arg(spec.dCellPitchMm);  // 20261031 ZJH 报出收到的格距
        return out;                    // 20261031 ZJH 返回失败结果
    }

    try {  // 20261031 ZJH HALCON 运算可能抛异常，统一在末尾接住
        // ---------------- ① 码 → 身份 ----------------
        // 20260913 ZJH 按模块尺寸窗口逐档试，解出 ≥2 个码就停。**不能开一个大范围**：
        // 实测 2–100 在 3648×5472 的真图上一个码都解不出（搜索空间炸了），15–60 立刻解出 13 个
        QVector<Vec2> vecCodeCell, vecCodePx;
        for (int nWin = 0; nWin < spec.vecModuleWindows.size(); ++nWin) {  // 20261031 ZJH 按模块尺寸窗口逐档试
            const QPair<int, int>& win = spec.vecModuleWindows[nWin];      // 20261031 ZJH 本档的模块尺寸上下限（像素）
            out.vecCodes.clear();  // 20261031 ZJH 每档重来：清掉上一档的码
            vecCodeCell.clear();   // 20261031 ZJH 清掉上一档的码格坐标
            vecCodePx.clear();     // 20261031 ZJH 清掉上一档的码像素坐标
            HDataCode2D hoModel;   // 20261031 ZJH DataMatrix 码模型
            HTuple htCreateName, htCreateVal;  // 20261031 ZJH 建模型的参数名与参数值
            htCreateName.Append(HTuple("default_parameters"));  // 20261031 ZJH 用最大识别率的缺省参数组
            htCreateVal.Append(HTuple("maximum_recognition"));  // 20261031 ZJH 对应的参数值
            htCreateName.Append(HTuple("module_size_min"));     // 20261031 ZJH 模块尺寸下限
            htCreateVal.Append(HTuple(static_cast<Hlong>(win.first)));  // 20261031 ZJH 本档下限值
            htCreateName.Append(HTuple("module_size_max"));             // 20261031 ZJH 模块尺寸上限
            htCreateVal.Append(HTuple(static_cast<Hlong>(win.second)));  // 20261031 ZJH 本档上限值
            hoModel.CreateDataCode2dModel(HString("Data Matrix ECC 200"), htCreateName, htCreateVal);  // 20261031 ZJH 建 DataMatrix ECC200 模型
            // 20260913 ZJH 见 kMaxCodes 的注释：不给这个参数只会回来一个码
            HTuple htFindName, htFindVal;  // 20261031 ZJH 找码的参数名与参数值
            htFindName.Append(HTuple("stop_after_result_num"));  // 20261031 ZJH 找到多少个才停
            htFindVal.Append(HTuple(kMaxCodes));                 // 20261031 ZJH 最多收 kMaxCodes 个
            HTuple htHandles, htStrings;   // 20261031 ZJH 码句柄与解出的文字
            HXLDCont hoSymbols;            // 20261031 ZJH 码的符号轮廓
            try {  // 20261031 ZJH 这一档找码失败时换下一档
                hoSymbols = hoModel.FindDataCode2d(hoImage, htFindName, htFindVal, &htHandles, &htStrings);  // 20261031 ZJH 在整幅图上找码
            } catch (HException&) { continue; }  // 20261031 ZJH 这一档找码出错：试下一档
            for (Hlong i = 0; i < htStrings.Length(); ++i) {  // 20261031 ZJH 逐个解出的码
                CalibBoardCode code;  // 20261031 ZJH 当前码
                code.strText = QString::fromUtf8(htStrings[i].S().Text());  // 20261031 ZJH 码的原文
                if (!parseCodeText(code.strText, spec.strCodeSeparator, &code)) continue;  // 20261031 ZJH 码文对不上约定：不要这个码
                HTuple htR, htC;      // 20261031 ZJH 码轮廓的点列
                hoSymbols.SelectObj(i + 1).GetContourXld(&htR, &htC);                      // 20261031 ZJH 取第 i 个符号的轮廓
                if (htR.Length() < 1) continue;  // 20261031 ZJH 轮廓为空：不要这个码
                double dR = 0.0, dC = 0.0;       // 20261031 ZJH 轮廓点的累加和
                for (Hlong k = 0; k < htR.Length(); ++k) { dR += htR[k].D(); dC += htC[k].D(); }  // 20261031 ZJH 累加轮廓点的行列坐标
                code.dRow = dR / htR.Length();   // 20261031 ZJH 码中心行：轮廓点的平均
                code.dCol = dC / htR.Length();   // 20261031 ZJH 码中心列：轮廓点的平均
                out.vecCodes.push_back(code);    // 20261031 ZJH 收进结果
                // 20260913 ZJH 码内容自带单位（如 MM）时那对数字是**毫米**，要先折成「格」才能与棋盘格对齐；
                // 简式内容本来就是格。折在这一处，下游的吸附、去重、实测格距、物理坐标就只认一个坐标系
                // 20261029 ZJH 全仓审核 A2-17：折算收进 calibBoardCodeCell（用例同一份）
                Vec2 cell;   // 20261029 ZJH 这个码的格坐标
                calibBoardCodeCell(code, spec.dCellPitchMm, &cell.x, &cell.y);   // 20261029 ZJH 码坐标 → 格坐标
                vecCodeCell.push_back(cell);   // 20261029 ZJH 收进拟映射用的点对
                vecCodePx.push_back(Vec2{code.dRow, code.dCol});                 // 20261031 ZJH 码中心像素坐标
            }
            if (out.vecCodes.size() >= 2) { out.nModuleWindowUsed = nWin; break; }  // 20261031 ZJH 本档解出至少两个码：记下档位，不再试
        }
        if (out.vecCodes.size() < 2) {  // 20261031 ZJH 所有档都没解出两个码
            // 20261031 ZJH 报出只解出几个码，并提示检查视野、过曝或离焦
            out.strError = QCoreApplication::translate("CalibCodedBoard", "只解出 %1 个码（至少要 2 个才定得出板的姿态）："
                                          "检查码是否在视野内、是否过曝或离焦")
                               .arg(out.vecCodes.size());
            return out;  // 20261031 ZJH 返回失败结果
        }

        BoardMap mapFwd, mapInv;  // 20261031 ZJH 正向（板到像素）与反向映射
        bool bFitted = false;     // 20261031 ZJH 映射是否拟成
        if (out.vecCodes.size() >= 3) {  // 20261031 ZJH 三个码及以上：直接拟正反两个映射
            bFitted = fitBoardMap(vecCodeCell, vecCodePx, &mapFwd, &mapInv);  // 20261031 ZJH 4 个码起拟投影，恰好 3 个时拟仿射
        } else {                  // 20261031 ZJH 只有两个码
            // 20260913 ZJH 只有两个码时先用相似变换起步，反向由正向求逆（此时一定是仿射）
            bFitted = fitFromTwoCodes(vecCodeCell, vecCodePx, &mapFwd);       // 20261031 ZJH 相似变换起步
            if (bFitted) {  // 20261031 ZJH 正向拟成了才求逆
                try { mapInv.hoMat = mapFwd.hoMat.HomMat2dInvert(); mapInv.bProjective = false; }  // 20261031 ZJH 正向仿射求逆当反向映射
                catch (HException&) { bFitted = false; }                      // 20261031 ZJH 求逆失败：映射不成
            }
        }
        if (!bFitted) {  // 20261031 ZJH 映射没拟成
            // 20261031 ZJH 报出码数，提示多半是码排成了一条线
            out.strError = QCoreApplication::translate("CalibCodedBoard", "%1 个码拟不出板的姿态（多半是码全挤在一条线上）")
                               .arg(out.vecCodes.size());
            return out;  // 20261031 ZJH 返回失败结果
        }

        // ---------------- ② 鞍点 → 精度 ----------------
        HTuple htRow, htCol;  // 20261031 ZJH 原始角点的行列坐标
        // HALCON 偏差：SigmaW 只准落在 [2.0, 3.0]、SigmaD 只准落在 [0.6, 1.0]，
        // 越界报的是「控制参数 3 取值错误」这种看不出是哪一个的错。这里用文档缺省值组合，
        // 只把两个门槛开成参数（它们才是随现场成像变的）
        hoImage.PointsSojka(9, 2.5, 0.75, spec.dMinGrad, spec.dMinApparentness, 0.5,
                            HString("true"), &htRow, &htCol);
        out.nRawCorners = static_cast<int>(htRow.Length());  // 20261031 ZJH 原始角点数，诊断用
        if (out.nRawCorners < 4) {  // 20261031 ZJH 角点太少：图不对
            // 20261031 ZJH 报出角点数，提示离焦、过曝或不是棋盘格
            out.strError = QCoreApplication::translate("CalibCodedBoard", "只找到 %1 个角点：图可能离焦、过曝，或者根本不是棋盘格")
                               .arg(out.nRawCorners);
            return out;             // 20261031 ZJH 返回失败结果
        }

        // ---------------- ③ 投回板坐标、吸附到整格，并**迭代重拟** ----------------
        // 20260913 ZJH 起步的映射只由几个码中心拟出来，跨过整幅图就不够准（实测残差 0.119 格 ≈ 6 px，
        // 已经逼近 0.25 格的接受门槛，边缘上随时会错认一格）。认出一批角点之后立刻用它们重拟——
        // 几百个铺满全图的点比四个码中心强得多。迭代两轮即收敛
        double dOffX = 0.0, dOffY = 0.0;
        for (int nIter = 0; nIter < 3; ++nIter) {  // 20261031 ZJH 最多三轮：吸附、重拟、再吸附
            QVector<Vec2> vecBoard;                // 20261031 ZJH 角点映回的板格坐标
            vecBoard.reserve(out.nRawCorners);     // 20261031 ZJH 按上限预留容量，免得边收边扩容
            QVector<int> vecSrc;                   // 20261031 ZJH 对应的原始角点下标
            vecSrc.reserve(out.nRawCorners);       // 20261031 ZJH 按上限预留容量，免得边收边扩容
            for (Hlong i = 0; i < htRow.Length(); ++i) {  // 20261031 ZJH 逐个原始角点映回板坐标
                double dBx = 0.0, dBy = 0.0;              // 20261031 ZJH 映回的板格坐标
                if (!mapInv.toPixel(htRow[i].D(), htCol[i].D(), &dBx, &dBy)) continue;  // 20261031 ZJH 映射失败：跳过
                vecBoard.push_back(Vec2{dBx, dBy});       // 20261031 ZJH 记下板格坐标
                vecSrc.push_back(static_cast<int>(i));    // 20261031 ZJH 记下原始下标
            }
            if (vecBoard.isEmpty()) break;                // 20261031 ZJH 一个都映不回：不再迭代

            // 20260913 ZJH 棋盘格角点在板坐标里落在整格点上，但**整不整**取决于码内容标的是
            // 格心还是格角——这一点不猜，从数据里量：看小数部分的**圆均值**聚在 0 还是 0.5。
            // 用圆均值而不是算术平均：后者会被 0 与 1 附近的点撕成 0.5
            auto fracOffset = [&vecBoard](bool bUseX) {
                double dSumSin = 0.0, dSumCos = 0.0;  // 20261031 ZJH 小数部分换成角度后的正弦、余弦累加
                for (const Vec2& b : vecBoard) {      // 20261031 ZJH 逐个映回的角点
                    const double v = (bUseX ? b.x : b.y) / kGridPeriodCell;  // 20261031 ZJH 取 X 或 Y 的格坐标
                    const double a = 2.0 * kPi * (v - std::floor(v));        // 20261031 ZJH 小数部分换成 0 到 2π 的角度
                    dSumSin += std::sin(a);           // 20261031 ZJH 累加正弦
                    dSumCos += std::cos(a);           // 20261031 ZJH 累加余弦
                }
                double dA = std::atan2(dSumSin, dSumCos) / (2.0 * kPi);  // 20261031 ZJH 平均角度换回小数，落在 -0.5 到 0.5
                if (dA < 0.0) dA += 1.0;              // 20261031 ZJH 换到 0 到 1
                return dA * kGridPeriodCell;          // 20261031 ZJH 返回偏置（格）
            };
            dOffX = fracOffset(true);                 // 20261031 ZJH X 向偏置
            dOffY = fracOffset(false);                // 20261031 ZJH Y 向偏置

            QVector<CalibBoardCorner> vecAccept;      // 20261031 ZJH 本轮接受的角点
            QVector<Vec2> vecFitCell, vecFitPx;       // 20261031 ZJH 本轮用于重拟映射的点对
            double dSumSq = 0.0;                      // 20261031 ZJH 吸附残差平方和
            for (int k = 0; k < vecBoard.size(); ++k) {  // 20261031 ZJH 逐个映回的角点
                const double dGx = (vecBoard[k].x - dOffX) / kGridPeriodCell;  // 20261031 ZJH 去掉偏置后的格坐标 X
                const double dGy = (vecBoard[k].y - dOffY) / kGridPeriodCell;  // 20261031 ZJH 去掉偏置后的格坐标 Y
                const double dNx = std::round(dGx), dNy = std::round(dGy);     // 20261031 ZJH 最近的整格点
                const double dErr = std::hypot(dGx - dNx, dGy - dNy) * kGridPeriodCell;  // 20261031 ZJH 离整格点的距离（格）
                if (dErr > spec.dSnapToleranceCell) continue;   // 码内部的、噪声的、板外的角点在这里被滤掉
                CalibBoardCorner c;  // 20261031 ZJH 一个被接受的角点
                c.dRow = htRow[vecSrc[k]].D();                  // 20261031 ZJH 原始亚像素行坐标
                c.dCol = htCol[vecSrc[k]].D();                  // 20261031 ZJH 原始亚像素列坐标
                c.nCellX = static_cast<int>(std::lround(dNx * kGridPeriodCell + dOffX));  // 20261031 ZJH 板格坐标 X（含偏置后取整）
                c.nCellY = static_cast<int>(std::lround(dNy * kGridPeriodCell + dOffY));  // 20261031 ZJH 板格坐标 Y
                c.dXMm = c.nCellX * spec.dCellPitchMm;          // 20261031 ZJH 物理坐标 X：格坐标乘格距
                c.dYMm = c.nCellY * spec.dCellPitchMm;          // 20261031 ZJH 物理坐标 Y
                vecAccept.push_back(c);  // 20261031 ZJH 收进本轮结果
                vecFitCell.push_back(Vec2{static_cast<double>(c.nCellX), static_cast<double>(c.nCellY)});  // 20261031 ZJH 重拟用的板格坐标
                vecFitPx.push_back(Vec2{c.dRow, c.dCol});       // 20261031 ZJH 重拟用的像素坐标
                dSumSq += dErr * dErr;   // 20261031 ZJH 累加残差平方
            }
            if (vecAccept.isEmpty()) break;                     // 20261031 ZJH 一个都没接受：不再迭代
            out.vecCorners = vecAccept;  // 20261031 ZJH 本轮结果覆盖上一轮
            out.dSnapRmsCell = std::sqrt(dSumSq / vecAccept.size());  // 20261031 ZJH 吸附残差均方根（格）
            // 最后一轮不必再重拟（重拟出来也没人用了）
            if (nIter + 1 < 3 && vecFitCell.size() >= 4) {
                BoardMap f2, i2;  // 20261031 ZJH 重拟出的正反映射
                if (fitBoardMap(vecFitCell, vecFitPx, &f2, &i2)) { mapFwd = f2; mapInv = i2; }  // 20261031 ZJH 重拟成功才替换原映射
            }
        }
        if (out.vecCorners.isEmpty()) {  // 20261031 ZJH 迭代完一个角点都没认出
            // 20261031 ZJH 报出原始角点数与填写的格距，提示多半是格距填错
            out.strError = QCoreApplication::translate("CalibCodedBoard", "%1 个角点没有一个落在格点上：码与棋盘格对不上，"
                                          "多半是格距填错了（现填 %2 mm）")
                               .arg(out.nRawCorners).arg(spec.dCellPitchMm);
            return out;  // 20261031 ZJH 返回失败结果
        }

        // 实测格距：单位格向量在像素里的长度。
        // **必须在角点的质心处量，不能在板原点 (0,0) 处量**——映射是投影的，局部尺度随位置变，
        // 而板原点通常远在画面之外（这张图的原点在 (0,0) 格，实际拍到的是 80–90 格那一片），
        // 在那里取到的是一个没有意义的外插值。第一版就是这么写的，量出来 49.77 px 而实际是 52.49
        {
            double dSumX = 0.0, dSumY = 0.0;  // 20261031 ZJH 认出的角点的格坐标累加和
            for (const CalibBoardCorner& c : out.vecCorners) { dSumX += c.nCellX; dSumY += c.nCellY; }  // 20261031 ZJH 累加格坐标
            const double dCx = dSumX / out.vecCorners.size(), dCy = dSumY / out.vecCorners.size();      // 20261031 ZJH 角点格坐标的质心
            double dR0 = 0.0, dC0 = 0.0, dR1 = 0.0, dC1 = 0.0, dR2 = 0.0, dC2 = 0.0;                    // 20261031 ZJH 质心及其横向、纵向各挪一格处的像素坐标
            if (mapFwd.toPixel(dCx, dCy, &dR0, &dC0) && mapFwd.toPixel(dCx + 1.0, dCy, &dR1, &dC1)      // 20261031 ZJH 三点都映射成功才量
                && mapFwd.toPixel(dCx, dCy + 1.0, &dR2, &dC2)) {
                // 两个方向各量一次取平均：板有透视时横竖两向的像素格距本来就不等
                out.dCellPitchPx = 0.5 * (std::hypot(dR1 - dR0, dC1 - dC0) + std::hypot(dR2 - dR0, dC2 - dC0));
            }
        }

        // --------------------------------------------------------------
        // 20260913 ZJH 格距填错的自检：**半格网格是不是能多收一大批点**
        // --------------------------------------------------------------
        // 码内容自带单位（如 MM）时，码给的是板上的毫米，于是「一格几毫米」在图里是有答案的，
        // 那就必须查。不查会怎样——实测过，不是「少收几个点」而已：拿这块 1 mm 的板填 2 mm，
        // 吸附网格变成 2 mm 一格，真实格点有一半落在半格上；相位由圆均值定、落到哪边是随机的，
        // 于是 81 mm 处的角点被判成 82 mm，**读数差整整 1 mm，而检测「成功」、点数看着也合理**。
        // 这是现场最查不出的一类错。
        //
        // 怎么查：把网格加密一倍再吸一次。正方点阵加密一倍，格点数变 4 倍，多出来的 3/4
        // 若被真角点填满，说明原来那个周期漏掉了一多半真格点 —— 也就是格距填大了。
        // 若只是噪声，收成涨不上去。**用这个办法而不是去量最近邻间距**：量过，不行——
        // points_sojka 在强对比处成簇出点，773 个原始角点里一多半挤在几个像素内，
        // 最近邻中位数量出来是 0.0222 格（3.7 px），量到的是簇内间距不是格距。
        //
        // 反过来，简式内容（`"80,10"`）没有单位字段，数字本身就是格，
        // 「一格几毫米」在图里**根本没有答案**——那是板的制造参数，查不了。
        // 这不是偷懒，是信息量的边界；用例 ④ 钉的就是那一档的行为
        if (!out.vecCodes.isEmpty() && out.vecCodes.first().bUnitFromCode) {
            const int nAtFull   = snapCount(mapInv, htRow, htCol, kGridPeriodCell, spec.dSnapToleranceCell);  // 20261031 ZJH 按填写格距吸到的格点数
            const int nAtHalf   = snapCount(mapInv, htRow, htCol, 0.5 * kGridPeriodCell,                      // 20261031 ZJH 网格加密一倍吸到的格点数
                                            0.5 * spec.dSnapToleranceCell);
            const int nAtDouble = snapCount(mapInv, htRow, htCol, 2.0 * kGridPeriodCell,                      // 20261031 ZJH 网格放粗一倍吸到的格点数
                                            2.0 * spec.dSnapToleranceCell);
            out.nSnapAtFullPeriod   = nAtFull;  // 20261031 ZJH 三个对照数存进结果，排障时看得到判据
            out.nSnapAtHalfPeriod   = nAtHalf;  // 20261031 ZJH 半格对照数
            out.nSnapAtDoublePeriod = nAtDouble;  // 20261031 ZJH 双格对照数
            if (nAtFull > 0 && nAtHalf >= kHalfPeriodGain * nAtFull) {  // 20261031 ZJH 加密后多收一大批：格距填大了
                // 填大了：真格点有一多半落在半格上，读数会整体偏半格
                out.dMeasuredPitchMm = 0.5 * spec.dCellPitchMm;
                // 20261031 ZJH 报出多收的数量与该改成的格距
                out.strError = QCoreApplication::translate("CalibCodedBoard", "把网格加密一倍能多收出 %1 个格点（%2 → %3）："
                                              "说明填写的格距 %4 mm 比真实格距至少大了一倍。"
                                              "码内容里带了单位，这个错会让每个读数都偏半格而毫无提示——"
                                              "把格距改成 %5 mm 再试")
                                   .arg(nAtHalf - nAtFull).arg(nAtFull).arg(nAtHalf)
                                   .arg(spec.dCellPitchMm, 0, 'g', 3)
                                   .arg(out.dMeasuredPitchMm, 0, 'g', 3);
                out.vecCorners.clear();   // 不留半套结果：这些角点的物理坐标是错的
                return out;               // 20261031 ZJH 返回失败结果
            }
            if (nAtFull > 0 && nAtDouble >= kDoublePeriodKeep * nAtFull) {  // 20261031 ZJH 放粗后仍收得多：格距填小了
                // 填小了：网格比真格点密，多出来的格位会被噪声与码内部的点填上。
                // 这一档读数本身不错（实测同一个角点在 1 mm 与 0.5 mm 下都读 81.000 mm），
                // 但**会往标定里塞进一批凭空捏造的观测**（实测 133 个点里有 34 个是这么来的），
                // 而标定看不出哪些是捏的。所以同样要拦
                out.dMeasuredPitchMm = 2.0 * spec.dCellPitchMm;
                out.strError = QCoreApplication::translate("CalibCodedBoard", "把网格放粗一倍仍能收到 %1 个格点（整格 %2 个）："  // 20261031 ZJH 报出放粗后的收成与该改成的格距
                                              "说明填写的格距 %3 mm 比真实格距至少小了一倍。"
                                              "这个错不会让读数偏，但会把噪声当成格点收进来——"
                                              "把格距改成 %4 mm 再试")
                                   .arg(nAtDouble).arg(nAtFull)
                                   .arg(spec.dCellPitchMm, 0, 'g', 3)
                                   .arg(out.dMeasuredPitchMm, 0, 'g', 3);
                out.vecCorners.clear();  // 20261031 ZJH 不留半套结果
                return out;              // 20261031 ZJH 返回失败结果
            }
        }

        // 20260913 ZJH 同一个格点被两个角点抢到时只留一个：points_sojka 在强对比处偶尔出双点，
        // 留两个会让同一个板坐标对应两个像素坐标，标定那边看到的是自相矛盾的观测
        QHash<qint64, int> mapSeen;
        QVector<CalibBoardCorner> vecUnique;  // 20261031 ZJH 去重后的角点
        vecUnique.reserve(out.vecCorners.size());  // 20261031 ZJH 按上限预留容量，免得边收边扩容
        for (const CalibBoardCorner& c : out.vecCorners) {  // 20261031 ZJH 逐个角点按格坐标去重
            const qint64 nKey = (static_cast<qint64>(c.nCellX) << 32) ^ static_cast<quint32>(c.nCellY);  // 20261031 ZJH 格坐标拼成键
            if (mapSeen.contains(nKey)) continue;           // 20261031 ZJH 这个格点已有角点：丢掉后来的
            mapSeen.insert(nKey, 1);                        // 20261031 ZJH 记下这个格点
            vecUnique.push_back(c);  // 20261031 ZJH 收进去重结果
        }
        out.vecCorners = vecUnique;  // 20261031 ZJH 换成去重后的角点

        out.bOk = true;              // 20261031 ZJH 检测成功
        // 20260913 ZJH 吸附残差折成微米再报——现场看 µm 才有感觉，而这个数正是
        // 「投影模型装不下的那一份」，也就是非线性标定要消掉的量
        out.strHint = QCoreApplication::translate("CalibCodedBoard", "解出 %1 个码、%2 个角点（原始 %3 个），实测格距 %4 px，"
                                     "模块窗口第 %5 档，吸附残差 RMS %6 µm")
                          .arg(out.vecCodes.size()).arg(out.vecCorners.size()).arg(out.nRawCorners)
                          .arg(out.dCellPitchPx, 0, 'f', 2).arg(out.nModuleWindowUsed)
                          .arg(out.dSnapRmsCell * spec.dCellPitchMm * 1000.0, 0, 'f', 1);
        if (out.nSnapAtFullPeriod > 0) {  // 20261031 ZJH 做过格距自检才把三个对照数补进提示
            out.strHint += QCoreApplication::translate("CalibCodedBoard", "；格距自检 整格 %1 / 半格 %2 / 双格 %3")  // 20261031 ZJH 补上整格、半格、双格的收成
                               .arg(out.nSnapAtFullPeriod).arg(out.nSnapAtHalfPeriod)
                               .arg(out.nSnapAtDoublePeriod);
        }
        return out;  // 20261031 ZJH 返回成功结果
    } catch (HException& e) {  // 20261031 ZJH HALCON 运算抛了异常
        out.strError = QCoreApplication::translate("CalibCodedBoard", "编码板检测失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));  // 20261031 ZJH 报出 HALCON 原文
        return out;  // 20261031 ZJH 返回失败结果
    }
}

}   // namespace quartz::vision

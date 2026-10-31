// 20260923 ZJH 光度立体：见 PhotometricParams.h 头注
#include "PhotometricTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field() 的唯一出处
#include <QMetaType>
#include <limits>
#include <string>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {

// 20261031 ZJH 输出字段声明：反照率、高度场、法线行列两分量四张图与实际张数，加通用的通过 / 检查项 / 叠加
QVector<abi::FieldDesc> PhotometricTool::outputFields() const {
    // 20260923 ZJH albedo 排第一：它是**用户点名要的那一张**（把高低差造成的明暗抹平），
    // 下游检测节点的「输入图键」多半要指到它。其余几张是看形貌用的
    return {field("albedo", "反照率图", QMetaType::UnknownType),
            field("height", "高度场", QMetaType::UnknownType),
            field("nrow", "法线·行分量", QMetaType::UnknownType),
            field("ncol", "法线·列分量", QMetaType::UnknownType),
            field("usedImages", "实际用了几张图", QMetaType::Int),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

// 20261031 ZJH 每帧光度立体：逐张取图核图幅，拼成图像数组，按光向或免标定求解，把要了的结果图写进结果表
abi::ToolStatus PhotometricTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧的结果表
    clearStaleOutputImages(table, ctx.strNode, {"albedo", "height", "nrow", "ncol"});   // 20261029 ZJH 审核 P3b1：每轮开头清掉上一轮的输出图（失败早退不留旧图，见 ToolHelpers.h）
    const double dNaN = std::numeric_limits<double>::quiet_NaN();                       // 20261031 ZJH NaN：没量到的数值写它
    // 20260923 ZJH 在场性：每轮开头把读数预写成 NaN / false，任何一条提前 return 之后
    // 面板上都不会挂着上一帧的数字冒充这一帧的结论（同二值化/斑点的既有做法）
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});  // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    table.setScalar(ctx.strNode, QStringLiteral("usedImages"), {dNaN});   // 20261031 ZJH 实际张数缺省 NaN

    const QStringList& lstKeys = m_params.imageKeys();                    // 20261031 ZJH 按光源顺序的图键表
    // 20260923 ZJH 逐个点名缺的那张，不要笼统说"输入图不全"——现场四个光源接错一路是最常见的情形，
    // 说清楚是哪一个能直接省掉一轮排查
    for (const QString& strKey : lstKeys) {
        if (!table.hasImage(strKey)) {  // 20261031 ZJH 缺这一张就报
            // 20261031 ZJH 点名缺的图键与要几张
            ctx.strError = QCoreApplication::translate("PhotometricTool", "没有输入图：%1（光度立体要 %2 张，按「输入图键」里列的顺序）")
                               .arg(strKey).arg(lstKeys.size());
            return abi::ToolStatus::BadInput;  // 20261031 ZJH 输入错（不是业务 NG）
        }
    }

    try {  // 20261031 ZJH HALCON 调用都在 try 里
        // ---- 把 N 张图拼成 HALCON 要的**图像数组** ----
        // 20260923 ZJH 文档原文：「The input images must be provided in an image array」，
        // 而且**只吃单通道**（byte/uint2）。注意这里与景深融合**恰好相反**：那边要的是多通道图。
        // 两者不能共用同一套打包代码，这是抄错就会当场抛异常的一处
        HalconCpp::HImage imgArray;
        int nW = 0, nH = 0;  // 20261031 ZJH 第一张的图宽、图高（后面的都要与它一致）
        for (int i = 0; i < lstKeys.size(); ++i) {  // 20261031 ZJH 按光源顺序逐张取图
            HalconCpp::HImage one = table.image(lstKeys.at(i));  // 20261031 ZJH 取第 i 张
            // 20260923 ZJH 彩色先转灰：光度立体按灰度反解法线，三通道没有意义。
            // 与二值化/图像源的 toGray 同一个口径
            if (one.CountChannels() > 1) one = one.Rgb1ToGray();
            Hlong w = 0, h = 0;  // 20261031 ZJH 这一张的宽、高
            one.GetImageSize(&w, &h);  // 20261031 ZJH 取图幅
            if (i == 0) { nW = static_cast<int>(w); nH = static_cast<int>(h); }  // 20261031 ZJH 第一张：记下图幅
            else if (static_cast<int>(w) != nW || static_cast<int>(h) != nH) {   // 20261031 ZJH 后面几张：图幅与第一张不同就报
                // 20260923 ZJH 图幅不一致 HALCON 也会报错，但报出来的是算子层的原话；
                // 在这里拦住能说清楚是**哪两张**对不上——现场混用了两个相机/两个 ROI 时这句能直接定位
                ctx.strError = QCoreApplication::translate("PhotometricTool", "第 %1 张图「%2」是 %3×%4，与第一张的 %5×%6 不一致；"
                                              "光度立体要求 N 张同一视野、同一相机位置")
                                   .arg(i + 1).arg(lstKeys.at(i)).arg(w).arg(h).arg(nW).arg(nH);
                return abi::ToolStatus::BadInput;  // 20261031 ZJH 输入错
            }
            imgArray = (i == 0) ? one : imgArray.ConcatObj(one);  // 20261031 ZJH 第一张直接用，其余依次拼进图像数组
        }

        HalconCpp::HImage imgHeight, imgGradient, imgAlbedo;      // 20261031 ZJH 高度场、梯度、反照率
        if (m_params.uncalibrated()) {  // 20261031 ZJH 免标定档
            // 20260923 ZJH 免标定档：不给光向，从图像本身估。结果只有**相对**意义，不能当量测用，
            // 这一点已经写在参数提示里。ResultType 固定要 all——这个重载没有只取一样的口子
            imgHeight = imgArray.UncalibratedPhotometricStereo(&imgGradient, &imgAlbedo, "all");
        } else {  // 20261031 ZJH 按光向计算
            HalconCpp::HTuple htSlants, htTilts;  // 20261031 ZJH 天顶角、方位角数组
            for (const double d : m_params.slants()) htSlants.Append(d);  // 20261031 ZJH 天顶角按光源顺序放进去
            for (const double d : m_params.tilts()) htTilts.Append(d);    // 20261031 ZJH 方位角按光源顺序放进去
            // 20261031 ZJH 按光向解光度立体：产出哪些结果与重建方法取参数，返回高度场
            imgHeight = imgArray.PhotometricStereo(&imgGradient, &imgAlbedo, htSlants, htTilts,
                                                   m_params.resultType().toStdString().c_str(),
                                                   m_params.reconMethod().toStdString().c_str(),
                                                   HalconCpp::HTuple(), HalconCpp::HTuple());
        }

        // ---- 结果进表 ----
        // 20260923 ZJH 按 ResultType 的约定，没要的那几样 HALCON 会给**未初始化**的句柄，
        // 直接 setImage 进去会让下游取到一个一碰就抛的对象。逐个判 IsInitialized 再写——
        // 这正是 memory 里记着的「HALCON 空对象三种语义」那一条踩过的坑
        if (imgAlbedo.IsInitialized()) table.setImage(ctx.strNode, QStringLiteral("albedo"), imgAlbedo);
        // 20261031 ZJH 高度场要了才有，有就写进结果表
        if (imgHeight.IsInitialized()) table.setImage(ctx.strNode, QStringLiteral("height"), imgHeight);
        if (imgGradient.IsInitialized()) {  // 20261031 ZJH 梯度要了才有
            // 20260923 ZJH **梯度是 vector_field 像素类型**，不是普通两通道图（文档 Parameters 段明写
            // 「Gradient (output_object) image → (vector_field)」）。直接丢给下游没有算子认得，
            // 必须先 vector_field_to_real 拆成行/列两张 real 图
            HalconCpp::HImage imgNRow, imgNCol;
            imgNRow = imgGradient.VectorFieldToReal(&imgNCol);  // 20261031 ZJH 梯度拆成行、列两张实数图
            // 20261031 ZJH 行分量写进结果表
            if (imgNRow.IsInitialized()) table.setImage(ctx.strNode, QStringLiteral("nrow"), imgNRow);
            // 20261031 ZJH 列分量写进结果表
            if (imgNCol.IsInitialized()) table.setImage(ctx.strNode, QStringLiteral("ncol"), imgNCol);
        }
        table.setScalar(ctx.strNode, QStringLiteral("usedImages"), {lstKeys.size()});  // 20261031 ZJH 实际用了几张图
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {true});            // 20261031 ZJH 跑通即通过
        return abi::ToolStatus::Ok;  // 20261031 ZJH 跑通即 Ok
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH HALCON 报错：光向共面与授权两类翻成人话，其余原样透出，都报失败
        const QString strMsg = QString::fromUtf8(e.ErrorMessage().Text());             // 20261031 ZJH HALCON 原话
        // 20260923 ZJH 把两种最常见的失败翻译成人话，其余原样透出。
        // ① 光向共面：文档明写「the illumination directions must be independent, otherwise the
        //    computing fails and an exception is thrown」。现场把四个光摆成一条线就会撞上，
        //    而 HALCON 的原话是「奇异矩阵」之类，跟"光怎么摆"对不上号；
        // ② 没有 3D Metrology 模块授权：photometric_stereo 不在 Foundation 里，
        //    用 Foundation 授权跑会报一句看不懂的许可错误
        if (strMsg.contains(QStringLiteral("singular"), Qt::CaseInsensitive)
            || strMsg.contains(QStringLiteral("linear"), Qt::CaseInsensitive)) {
            // 20261031 ZJH 光向共面：说清该怎么摆光
            ctx.strError = QCoreApplication::translate("PhotometricTool", "光向共面，解不出法线：四个光不能摆成一条线，方位角要绕着工件分开"
                                          "（例如 0/90/180/270）。HALCON 原话：%1").arg(strMsg);
        } else if (isHalconLicenseError(e)) {  // 20261031 ZJH 授权类错误
            // 20260929 ZJH 讲义精读 P3：按错误码判，不在原文里找 "license"（措辞随版本、随语言设置会变）。
            // #2006 才是「这个算子不在授权里」；其余授权码（过期、找不到授权、服务器连不上）另说
            ctx.strError = (e.ErrorCode() == kErrNoLicenseForOperator)
                ? QCoreApplication::translate("PhotometricTool", "光度立体需要 HALCON **3D Metrology** 模块授权（不在 Foundation 里）。HALCON 原话：%1").arg(strMsg)
                : QCoreApplication::translate("PhotometricTool", "HALCON 授权出错（#%1：授权过期、找不到授权或连不上授权服务器）。HALCON 原话：%2")
                      .arg(static_cast<int>(e.ErrorCode())).arg(strMsg);
        } else {  // 20261031 ZJH 其余错误原样透出
            ctx.strError = QCoreApplication::translate("PhotometricTool", "光度立体失败：%1").arg(halconErrorText(e));   // 20260929 ZJH 带上出错的算子名
        }
        return abi::ToolStatus::Failed;  // 20261031 ZJH 运行失败（不是业务 NG）
    } catch (...) {                      // 20261031 ZJH 其余异常一律接住
        // 20260923 ZJH 兜底：run() 的契约是**绝不抛异常**（ITool::run 声明处原话）。
        // 任何没被上面接住的东西一旦穿出去就会一路穿过工位线程，那是未定义行为
        ctx.strError = QCoreApplication::translate("PhotometricTool", "光度立体失败：未知异常");
        return abi::ToolStatus::Failed;  // 20261031 ZJH 运行失败
    }
}

}   // namespace quartz::tools

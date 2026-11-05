// 20260915 ZJH M8-T4：见 AboutInfo.h 头注
#include "AboutInfo.h"
#include "BuildInfo.h"     // configure 生成
#include "Foundation.h"    // versionString()
#include "HalconEngine.h"  // 20260929 ZJH runtimeInfo / licenseText（讲义精读 P3）
#include "Paths.h"

#include <HalconCpp.h>
#include <QStringList>
#include <QtGlobal>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20261031 ZJH 收齐关于框要显示的信息，每项取不到时给「未取到」而不抛异常
AboutInfo collectAboutInfo() {
    AboutInfo info;  // 20261031 ZJH 逐项填的信息快照
    info.strVersion = QString::fromLatin1(foundation::versionString());  // 20261031 ZJH 软件版本「主.次」
    info.strGitHash = QStringLiteral(QUARTZ_GIT_HASH);                   // 20261031 ZJH 构建时取的 git 短哈希
    info.strBuildDate = QStringLiteral(QUARTZ_BUILD_DATE);               // 20261031 ZJH 构建配置时间
    info.strQt = QString::fromLatin1(qVersion());                        // 20261031 ZJH 运行时实际加载的 Qt 版本
    // 20260915 ZJH HALCON 版本：HSystem::GetSystem("version")。HALCON 没装好时抛异常——关于框不能因为它打不开
    // 20260929 ZJH 讲义精读 P3：改走 HalconEngine::runtimeInfo（每一项各自 try、不抛），顺带带出文件版本、XL、授权与库路径
    const vision::HalconRuntimeInfo rt = vision::HalconEngine::runtimeInfo();
    // 20261031 ZJH HALCON 版本：取不到说未取到，取到了带文件版本与 XL / 标准版
    info.strHalcon = rt.strVersion.isEmpty()
        ? QCoreApplication::translate("quartz::ui::AboutInfo", "（未取到）")
        : QCoreApplication::translate("quartz::ui::AboutInfo", "%1（文件版本 %2，%3）")
              .arg(rt.strVersion, rt.strFileVersion,
                   rt.bXl ? QCoreApplication::translate("quartz::ui::AboutInfo", "XL 版") : QCoreApplication::translate("quartz::ui::AboutInfo", "标准版"));
    info.strHalconLicense = vision::HalconEngine::licenseText(rt);  // 20261031 ZJH HALCON 授权类型、最高版本与到期日
    info.strHalconLibrary = rt.strLibrary.isEmpty() ? QCoreApplication::translate("quartz::ui::AboutInfo", "（未取到）") : rt.strLibrary;  // 20261031 ZJH 实际加载的 HALCON 库全路径
    info.strLicense = QCoreApplication::translate("quartz::ui::AboutInfo", "未启用（开发版，许可模块见 M8-T5）");  // 20261031 ZJH Quartz 自己的许可，开发版未启用
    info.strRoot = foundation::Paths::root();                       // 20261031 ZJH 程序根目录
    return info;  // 20261031 ZJH 交回填好的快照
}

// 20261031 ZJH 顶栏版本 chip 的文字「v版本 · 哈希」
QString versionChipText(const AboutInfo& info) {
    return QStringLiteral("v%1 · %2").arg(info.strVersion, info.strGitHash);  // 20261031 ZJH 版本与短哈希用点隔开
}

// 20261031 ZJH 关于框正文：一项一行，复制按钮也用这一份
QString aboutText(const AboutInfo& info) {
    QStringList lst;  // 20261031 ZJH 逐行收集
    lst << QCoreApplication::translate("quartz::ui::AboutInfo", "Quartz 工业视觉  v%1").arg(info.strVersion);  // 20261031 ZJH 产品名与版本
    lst << QCoreApplication::translate("quartz::ui::AboutInfo", "构建：%1 · %2").arg(info.strGitHash, info.strBuildDate);  // 20261031 ZJH 构建哈希与时间
    lst << QCoreApplication::translate("quartz::ui::AboutInfo", "Qt：%1").arg(info.strQt);                     // 20261031 ZJH Qt 版本
    lst << QCoreApplication::translate("quartz::ui::AboutInfo", "HALCON：%1").arg(info.strHalcon);             // 20261031 ZJH HALCON 版本
    lst << QCoreApplication::translate("quartz::ui::AboutInfo", "HALCON 授权：%1").arg(info.strHalconLicense);   // 20260929 ZJH 讲义精读 P3
    lst << QCoreApplication::translate("quartz::ui::AboutInfo", "HALCON 库：%1").arg(info.strHalconLibrary);     // 20260929 ZJH 讲义精读 P3
    lst << QCoreApplication::translate("quartz::ui::AboutInfo", "许可：%1").arg(info.strLicense);                 // 20261031 ZJH Quartz 许可状态
    lst << QCoreApplication::translate("quartz::ui::AboutInfo", "根目录：%1").arg(info.strRoot);                   // 20261031 ZJH 根目录
    return lst.join(QLatin1Char('\n'));  // 20261031 ZJH 按换行拼成多行正文
}

}

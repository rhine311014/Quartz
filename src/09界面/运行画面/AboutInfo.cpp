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

AboutInfo collectAboutInfo() {
    AboutInfo info;
    info.strVersion = QString::fromLatin1(foundation::versionString());
    info.strGitHash = QStringLiteral(QUARTZ_GIT_HASH);
    info.strBuildDate = QStringLiteral(QUARTZ_BUILD_DATE);
    info.strQt = QString::fromLatin1(qVersion());
    // 20260915 ZJH HALCON 版本：HSystem::GetSystem("version")。HALCON 没装好时抛异常——关于框不能因为它打不开
    // 20260929 ZJH 讲义精读 P3：改走 HalconEngine::runtimeInfo（每一项各自 try、不抛），顺带带出文件版本、XL、授权与库路径
    const vision::HalconRuntimeInfo rt = vision::HalconEngine::runtimeInfo();
    info.strHalcon = rt.strVersion.isEmpty()
        ? QCoreApplication::translate("quartz::ui::AboutInfo", "（未取到）")
        : QCoreApplication::translate("quartz::ui::AboutInfo", "%1（文件版本 %2，%3）")
              .arg(rt.strVersion, rt.strFileVersion,
                   rt.bXl ? QCoreApplication::translate("quartz::ui::AboutInfo", "XL 版") : QCoreApplication::translate("quartz::ui::AboutInfo", "标准版"));
    info.strHalconLicense = vision::HalconEngine::licenseText(rt);
    info.strHalconLibrary = rt.strLibrary.isEmpty() ? QCoreApplication::translate("quartz::ui::AboutInfo", "（未取到）") : rt.strLibrary;
    info.strLicense = QCoreApplication::translate("quartz::ui::AboutInfo", "未启用（开发版，许可模块见 M8-T5）");
    info.strRoot = foundation::Paths::root();
    return info;
}

QString versionChipText(const AboutInfo& info) {
    return QStringLiteral("v%1 · %2").arg(info.strVersion, info.strGitHash);
}

QString aboutText(const AboutInfo& info) {
    QStringList lst;
    lst << QCoreApplication::translate("quartz::ui::AboutInfo", "Quartz 工业视觉  v%1").arg(info.strVersion);
    lst << QCoreApplication::translate("quartz::ui::AboutInfo", "构建：%1 · %2").arg(info.strGitHash, info.strBuildDate);
    lst << QCoreApplication::translate("quartz::ui::AboutInfo", "Qt：%1").arg(info.strQt);
    lst << QCoreApplication::translate("quartz::ui::AboutInfo", "HALCON：%1").arg(info.strHalcon);
    lst << QCoreApplication::translate("quartz::ui::AboutInfo", "HALCON 授权：%1").arg(info.strHalconLicense);   // 20260929 ZJH 讲义精读 P3
    lst << QCoreApplication::translate("quartz::ui::AboutInfo", "HALCON 库：%1").arg(info.strHalconLibrary);     // 20260929 ZJH 讲义精读 P3
    lst << QCoreApplication::translate("quartz::ui::AboutInfo", "许可：%1").arg(info.strLicense);
    lst << QCoreApplication::translate("quartz::ui::AboutInfo", "根目录：%1").arg(info.strRoot);
    return lst.join(QLatin1Char('\n'));
}

}

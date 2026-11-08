#pragma once
// 20261108 ZJH T3 内置板描述文件（用户 11-08 21:10「这个描述文件你怎么还在加载 halcon 文件夹下面的，应该是软件内置」）。
//
// HALCON 官方标定板（MVTec 实物板）的 22 个板描述文件（10 个 caltab_*.descr + 12 个 calplate_*.cpd，约 664 KB）收在仓库 resources/calib/，
// 构建时拷到 exe 旁的 calib/（quartz 与 quartz_tests 两个目标的 POST_BUILD 都拷）。现场机器只装 HALCON 运行时、多半没有 %HALCONROOT%\calib\，
// 原来缺省填 ${HALCONROOT}/calib/caltab_100mm.descr 在那里就是「板描述文件不存在」。
//
// 写法：内置的记成 ${APPDIR}/calib/<名>（abi::expandEnv 把 ${APPDIR} 换成程序目录，不依赖装机目录）；
// 老方案 / 老参数里的 ${HALCONROOT}/calib/<名>、标定文件里只记的文件名 <名>，名字是内置那 22 个之一就按内置的用，否则照原路径
#include <QString>
#include <QStringList>

namespace quartz::vision {

// 20261108 ZJH 内置的 22 个板描述文件名（与 resources/calib/ 一一对应；caltab 在前、calplate 在后，各按名字排）
const QStringList& calibBuiltinPlateNames();
// 20261108 ZJH 内置板描述文件所在目录（绝对路径）：程序目录 / calib
QString calibBuiltinPlateDir();
// 20261108 ZJH 内置那一个的写法（存进参数 / 方案的形式）：${APPDIR}/calib/<名>
QString calibBuiltinPlateRef(const QString& strName);
// 20261108 ZJH 缺省板描述文件的写法：${APPDIR}/calib/caltab_100mm.descr（同原来的缺省板）
QString calibDefaultPlateRef();
// 20261108 ZJH 一个写法指的是不是内置的某一个：${APPDIR}/calib/<名>、${HALCONROOT}/calib/<名>（老写法）、只有文件名 <名>，
// 名字是内置之一（不分大小写）就交回内置的规范名，否则交回空
QString calibBuiltinPlateNameOf(const QString& strRef);
// 20261108 ZJH 写法规整：指内置的一律改成 ${APPDIR}/calib/<名>（老方案读进来、向导还原用），别的原样（去首尾空白）
QString calibNormalizePlateRef(const QString& strRef);
// 20261108 ZJH 找板 / 求解用的全路径：指内置的且内置文件在 → 内置文件；否则按原规矩（展开 ${环境变量}、相对 recipes/）；
// 原路径不存在而文件名是内置之一（别的机器上 HALCON 目录的绝对路径）也用内置的。空串交回空
QString calibResolvePlateDescr(const QString& strRef);
// 20261108 ZJH 板描述文件的一句人话（从文件内容读）：.descr「7×7 圆点、圆心距 12.5 mm、板 100×100 mm、黑点白底」；
// .cpd「六边形排布 31×27 圆点、圆心距 0.6452 mm、板 21.29×16.14 mm、白点黑底（light_on_dark）」。读不出交回空（界面只显示文件名）
QString calibPlateDescrSummary(const QString& strPath);

}   // namespace quartz::vision

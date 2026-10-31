// 20261005 ZJH BetterVision 对位复刻 P1-3（A 阶段）：对位运行数据存储的实现（目录、线程契约与失败语义见 AlignDataStore.h）
#include "AlignDataStore.h"
#include <QCoreApplication>   // QCoreApplication::translate：报错原因在产生处翻译
#include <QDir>               // 目录改名、建立、列文件
#include <QFileInfo>          // 路径拼接、是否存在
#include <QJsonArray>         // BV 导入对换日志的工位表
#include <chrono>             // 20261029 ZJH std::chrono::milliseconds：重算指纹的重试间隔
#include <thread>             // 20261029 ZJH std::this_thread::sleep_for：重算指纹的重试间隔
#include <utility>            // std::move
#include "Logger.h"           // 20261029 ZJH QZ_LOGW：重算指纹一直读不到时告警

namespace quartz::align {

namespace {

constexpr const char* kLogTag = "AlignData";   // 20261029 ZJH 日志模块名
constexpr int kPrintAttempts = 10;             // 20261029 ZJH 全仓审核 A1-5：写后重算指纹最多取几次（文件被短暂独占时）
constexpr int kPrintRetryGapMs = 50;           // 20261029 ZJH 两次之间等多久（ms）：总共最多多等约 0.45 s，只在读不到时才付

// 20261005 ZJH 写报错（pErr 可空），统一返回假
bool fail(QString* pErr, const QString& strMsg) {
    if (pErr != nullptr) {   // 20261005 ZJH 调用方要原因才写
        *pErr = strMsg;      // 20261005 ZJH 写入报错原文
    }
    return false;            // 20261005 ZJH 恒返回假
}

// 20261005 ZJH 给原因加上文件路径前缀（读写失败时现场要知道是哪一份）
QString withPath(const QString& strPath, const QString& strReason) {
    return QCoreApplication::translate("AlignData", "%1：%2").arg(strPath, strReason);   // 20261005 ZJH 返回「路径：原因」
}

// 20261005 ZJH 整套写的旁路目录后缀
const QString kStagingSuffix = QStringLiteral(".staging");   // 20261005 ZJH 新的整套先写在这里
const QString kOldSuffix = QStringLiteral(".old");           // 20261005 ZJH 对换时旧的整套暂存在这里

// 20261005 ZJH 某根目录下的三类文件路径（store 与 writeAll 共用，保证同一口径）
QString productsPathIn(const QString& strRoot) {
    return strRoot + QStringLiteral("/products.json");   // 20261005 ZJH 返回品种表路径
}
// 20261031 ZJH 某根目录下第 nProduct 个品种的标定文件路径
QString calibPathIn(const QString& strRoot, int nProduct) {
    return strRoot + QStringLiteral("/calib/") + alignProductFileStem(nProduct) + QStringLiteral(".json");   // 20261005 ZJH 返回标定路径
}
// 20261031 ZJH 某根目录下第 nProduct 个品种的搜索数据文件路径
QString searchPathIn(const QString& strRoot, int nProduct) {
    return strRoot + QStringLiteral("/search/") + alignProductFileStem(nProduct) + QStringLiteral(".json");  // 20261005 ZJH 返回 SearchData 路径
}

// 20261005 ZJH 校验并原子写一个数据对象：toJson 一次 → fromJson 读回（能写出的就一定读得回：NaN、越界、长度不对都在这里拦下）→ 落盘
template <typename T>
bool validateAndWrite(const T& value, const QString& strPath, QString* pErr) {
    const QJsonObject o = value.toJson();        // 20261005 ZJH 序列化一次，校验与落盘用同一份
    T tmp;                                       // 20261005 ZJH 读回的副本（只为校验）
    QString strErr;                              // 20261005 ZJH 校验原因
    if (!T::fromJson(o, &tmp, &strErr)) {        // 20261005 ZJH 读不回来：拒绝写
        return fail(pErr, withPath(strPath, strErr));  // 20261031 ZJH 报出路径与读回失败的原因
    }
    return alignWriteJsonFile(strPath, o, pErr);   // 20261005 ZJH 原子写（失败原文件不动）
}

// 20261005 ZJH 读一个必需格式的数据文件：不存在 → *pbExists=false；存在但坏 → 返回假并点名
template <typename T>
bool readDataFile(const QString& strPath, T* pOut, bool* pbExists, QString* pErr) {
    QJsonObject o;                                                   // 20261005 ZJH 文件内容
    if (!alignReadJsonFile(strPath, &o, pbExists, pErr)) return false;   // 20261005 ZJH 读不了 / 坏 JSON
    if (!*pbExists) {                                                // 20261005 ZJH 没有文件：交调用方按缺省
        return true;                                                 // 20261005 ZJH 不算错
    }
    QString strErr;                                                  // 20261005 ZJH 解析原因
    if (!T::fromJson(o, pOut, &strErr)) {                            // 20261005 ZJH 字段不对
        return fail(pErr, withPath(strPath, strErr));                // 20261031 ZJH 报出路径与字段不对的原因
    }
    return true;   // 20261005 ZJH 成功
}

}  // namespace

// ---------------------------------------------------------------------------
// 20261005 ZJH 构造与路径
// ---------------------------------------------------------------------------

AlignDataStore::AlignDataStore(const QString& strRootDir, const AlignStoreShape& shape)
    : m_strRootDir(QDir::cleanPath(strRootDir))   // 20261005 ZJH 规范化（去尾斜杠，旁路目录名才拼得对）
    , m_shape(shape) {                            // 20261005 ZJH 工位形状
    m_state.pProducts = std::make_shared<const AlignProductTable>();   // 20261005 ZJH 空表：products() 永不返回空指针
}

// 20261031 ZJH 某对位工位的数据根目录
QString AlignDataStore::dirFor(const QString& strRecipesDir, const QString& strWorkstation) {
    return QDir::cleanPath(strRecipesDir + QStringLiteral("/align/") + strWorkstation);   // 20261005 ZJH 返回 <recipes>/align/<工位>
}

// 20261031 ZJH 本工位的品种表路径
QString AlignDataStore::productsPath() const {
    return productsPathIn(m_strRootDir);   // 20261005 ZJH 品种表
}

// 20261031 ZJH 本工位第 nProduct 个品种的标定文件路径
QString AlignDataStore::calibPath(int nProduct) const {
    return calibPathIn(m_strRootDir, nProduct);   // 20261005 ZJH 标定
}

// 20261031 ZJH 本工位第 nProduct 个品种的搜索数据文件路径
QString AlignDataStore::searchPath(int nProduct) const {
    return searchPathIn(m_strRootDir, nProduct);   // 20261005 ZJH SearchData
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 读
// ---------------------------------------------------------------------------

AlignDataStore::State AlignDataStore::snapshot() const {
    std::lock_guard<std::mutex> lock(m_mutexState);   // 20261005 ZJH 短锁：只拷指针表
    return m_state;                                   // 20261005 ZJH 返回副本（指针共享，对象不可变）
}

// 20261031 ZJH 当前品种表快照，不会是空指针
std::shared_ptr<const AlignProductTable> AlignDataStore::products() const {
    std::lock_guard<std::mutex> lock(m_mutexState);   // 20261005 ZJH 短锁
    return m_state.pProducts;                         // 20261005 ZJH 返回快照
}

// 20261031 ZJH 第 nProduct 个品种的标定快照，越界返回空指针
std::shared_ptr<const AlignCalibRecord> AlignDataStore::calib(int nProduct) const {
    std::lock_guard<std::mutex> lock(m_mutexState);                            // 20261005 ZJH 短锁
    if (nProduct < 0 || nProduct >= static_cast<int>(m_state.vecCalib.size())) {   // 20261005 ZJH 越界
        return nullptr;                                                        // 20261005 ZJH 返回空指针
    }
    return m_state.vecCalib.at(nProduct);   // 20261005 ZJH 返回快照
}

// 20261031 ZJH 第 nProduct 个品种的搜索数据快照，越界返回空指针
std::shared_ptr<const AlignSearchData> AlignDataStore::searchData(int nProduct) const {
    std::lock_guard<std::mutex> lock(m_mutexState);                             // 20261005 ZJH 短锁
    if (nProduct < 0 || nProduct >= static_cast<int>(m_state.vecSearch.size())) {   // 20261005 ZJH 越界
        return nullptr;                                                         // 20261005 ZJH 返回空指针
    }
    return m_state.vecSearch.at(nProduct);   // 20261005 ZJH 返回快照
}

// 20261031 ZJH 同一时刻的品种表、标定、搜索数据三类快照
AlignStoreView AlignDataStore::view() const {
    const State st = snapshot();                                  // 20261005 ZJH 一次拷全部指针：三类数据来自同一时刻
    return AlignStoreView{st.pProducts, st.vecCalib, st.vecSearch};   // 20261005 ZJH 返回视图
}

// 20261031 ZJH 品种数
int AlignDataStore::productCount() const {
    return static_cast<int>(products()->vecProducts.size());   // 20261005 ZJH 返回品种数
}

// 20261031 ZJH 当前品种号
int AlignDataStore::currentIndex() const {
    return products()->nCurrentIndex;   // 20261005 ZJH 返回当前品种号
}

// ---------------------------------------------------------------------------
// 20261005 ZJH load
// ---------------------------------------------------------------------------

bool AlignDataStore::recoverInterruptedSwap(QStringList* pWarn, QString* pErr) const {
    const QString strOld = m_strRootDir + kOldSuffix;              // 20261005 ZJH 旧整套的暂存目录
    const QString strStaging = m_strRootDir + kStagingSuffix;      // 20261005 ZJH 新整套的旁路目录
    const bool bRoot = QFileInfo(m_strRootDir).isDir();            // 20261005 ZJH 正式目录在不在
    const bool bOld = QFileInfo(strOld).isDir();                   // 20261005 ZJH .old 在不在
    if (bOld) {                                                    // 20261005 ZJH 有旧整套暂存：看正式目录是什么状态
        const bool bRootHasProducts = QFileInfo::exists(productsPathIn(m_strRootDir));   // 20261005 ZJH 正式目录有没有品种表
        const bool bRootEmpty = bRoot && QDir(m_strRootDir).entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot).isEmpty();   // 20261005 ZJH 是不是空目录
        const bool bOldHasProducts = QFileInfo::exists(productsPathIn(strOld));          // 20261005 ZJH .old 里有没有品种表
        if (!bRoot || (bRootEmpty && bOldHasProducts)) {           // 20261005 ZJH 死在两次改名之间（或回滚只删了新数据）：.old 才是那整套
            if (bRootEmpty && !QDir().rmdir(m_strRootDir)) {       // 20261005 ZJH 空的正式目录先挪开（rmdir 只删空目录，删不掉说明不空）
                // 20261031 ZJH 正式目录不空：报出两个目录，让人工核对
                return fail(pErr, QCoreApplication::translate("AlignData", "对位数据目录 %1 上次整套写入中断，正式目录删不掉，旧数据在 %2，请人工核对")
                                      .arg(m_strRootDir, strOld));
            }
            if (!QDir().rename(strOld, m_strRootDir)) {            // 20261005 ZJH 改回来：回到写入前的整套
                // 20261031 ZJH 改名失败：报出两个目录
                return fail(pErr, QCoreApplication::translate("AlignData", "对位数据目录 %1 上次整套写入中断，旧数据在 %2 但改不回去（是否被占用？）")
                                      .arg(m_strRootDir, strOld));
            }
            if (pWarn != nullptr) {                                // 20261005 ZJH 告诉调用方发生过什么
                // 20261031 ZJH 记一条告警：已恢复为写入前的数据
                *pWarn << QCoreApplication::translate("AlignData", "对位数据目录 %1 上次整套写入中断，已恢复为写入前的数据").arg(m_strRootDir);
            }
        } else if (!bRootHasProducts && bOldHasProducts) {         // 20261005 ZJH 正式目录残缺（缺品种表却有别的文件）、旧整套完好：回滚没做完
            // 20261031 ZJH 报出两个目录，拒绝加载
            return fail(pErr, QCoreApplication::translate("AlignData", "对位数据目录 %1 缺 products.json 却有其它文件，旁边的 %2 是上次整套写入前的数据：回滚没有完成，请人工核对后再加载")
                                  .arg(m_strRootDir, strOld));
        }
        // 20261005 ZJH 正式目录完好、.old 只是上次成功写入后没删掉的旧整套：留着不动（下次整套写开头会清）
    }
    QString strIgnored;                                            // 20261005 ZJH 删旁路失败的原因（不影响加载）
    alignRemoveTree(strStaging, &strIgnored);                      // 20261005 ZJH 残留的旁路目录：没写完的新整套，丢弃（不跟随链接；失败无妨，下次整套写再清）
    return true;                                                   // 20261005 ZJH 正常
}

// 20261031 ZJH 查 BV 导入的对换日志：上次导入中途断了且本工位在那一批里时拒绝加载
bool AlignDataStore::checkImportJournal(QString* pErr) const {
    const QString strAlignDir = QFileInfo(m_strRootDir).absolutePath();                        // 20261005 ZJH 工位目录的上一级（recipes/align）
    const QString strJournal = strAlignDir + QLatin1Char('/') + QString::fromLatin1(kAlignImportJournalName);   // 20261005 ZJH 对换日志
    if (!QFileInfo::exists(strJournal)) {                                                      // 20261005 ZJH 没有日志：没有中断的导入
        return true;                                                                           // 20261005 ZJH 放行
    }
    QJsonObject o;                                                                             // 20261005 ZJH 日志内容
    bool bExists = false;                                                                      // 20261005 ZJH 在不在
    QString strErr;                                                                            // 20261005 ZJH 读失败原因
    if (!alignReadJsonFile(strJournal, &o, &bExists, &strErr)) {                               // 20261005 ZJH 日志坏了：分不清本工位在不在里面，保守拒绝
        // 20261031 ZJH 日志读不了：报出原因
        return fail(pErr, QCoreApplication::translate("AlignData", "BV 导入的对换日志坏了，无法判断对位数据是否完整：%1").arg(strErr));
    }
    if (o.value(QStringLiteral("state")).toString() == QString::fromLatin1(kAlignJournalStateCommitted)) {   // 20261005 ZJH 已全部换好、只差清理
        return true;                                                                           // 20261005 ZJH 数据完整，放行
    }
    const QString strMine = QFileInfo(m_strRootDir).fileName();                                 // 20261005 ZJH 本工位目录名
    for (const QJsonValue& v : o.value(QStringLiteral("entries")).toArray()) {                  // 20261005 ZJH 逐个列在日志里的工位
        if (v.toObject().value(QStringLiteral("name")).toString().compare(strMine, Qt::CaseInsensitive) == 0) {   // 20261005 ZJH 本工位在这一批里
            // 20261031 ZJH 报出日志路径与本工位目录
            return fail(pErr, QCoreApplication::translate("AlignData", "上次 BV 导入在对换途中中断（%1），对位数据目录 %2 可能新旧混合；请先执行导入恢复（重新导入时也会先自动回滚）")
                                  .arg(strJournal, m_strRootDir));
        }
    }
    return true;   // 20261005 ZJH 本工位不在那一批里：不受影响
}

// 20261031 ZJH 是否已成功加载过，可在任何线程无锁调用
bool AlignDataStore::isLoaded() const {
    return m_bLoaded.load();   // 20261005 ZJH 无锁读镜像（写锁里与 m_eLoadState 同步更新）
}

// 20261031 ZJH 能否写盘：必须已成功加载，且盘上品种表没被外部替换过
bool AlignDataStore::checkWritable(QString* pErr) const {
    if (m_eLoadState == LoadState::NotLoaded) {   // 20261005 ZJH 还没加载：内存是空表，拿它写会盖掉盘上的整套
        // 20261031 ZJH 报出数据目录
        return fail(pErr, QCoreApplication::translate("AlignData", "对位数据 %1 还没有加载，不能写（先 load，以免用空表覆盖盘上数据）").arg(m_strRootDir));
    }
    if (m_eLoadState == LoadState::Failed) {      // 20261005 ZJH 上次加载失败：盘上数据可疑，内存是更早的快照
        // 20261031 ZJH 报出数据目录与上次加载失败的原因
        return fail(pErr, QCoreApplication::translate("AlignData", "对位数据 %1 上次加载失败，修好后重新加载才能写（不静默重建，S-CFG-17）：%2")
                              .arg(m_strRootDir, m_strLoadError));
    }
    if (alignFileFingerprint(productsPath()) != m_baProductsPrint) {   // 20261005 ZJH 盘上品种表与本实例上次看到的不同：目录被外部替换过
        // 20261031 ZJH 报出数据目录
        return fail(pErr, QCoreApplication::translate("AlignData", "对位数据 %1 在本程序之外被改过或整套替换过（如 BV 导入），手里是旧快照，不能覆盖；请先重新加载")
                              .arg(m_strRootDir));
    }
    return true;   // 20261005 ZJH 可以写
}

// 20261031 ZJH 从盘上读入本工位全部数据并发布快照：先收拾中断的写，任一份坏了就进入失败状态
bool AlignDataStore::load(QString* pErr, QStringList* pWarn) {
    std::lock_guard<std::mutex> lockWrite(m_mutexWrite);   // 20261005 ZJH 与全部写互斥：读到一半不会被写插进来
    // 20261005 ZJH 失败出口：记下原因、进入「上次加载失败」状态（之后的写一律拒绝），内存快照不动
    const auto fnFailed = [this, pErr](const QString& strReason) {
        m_eLoadState = LoadState::Failed;   // 20261005 ZJH 拒绝写
        m_bLoaded.store(false);             // 20261005 ZJH 无锁镜像同步
        m_strLoadError = strReason;         // 20261005 ZJH 写接口拒绝时带上它
        return fail(pErr, strReason);       // 20261005 ZJH 报原因
    };
    QString strErr;                                        // 20261005 ZJH 各步的原因
    if (!checkImportJournal(&strErr)) return fnFailed(strErr);              // 20261005 ZJH 上次 BV 导入中断：数据可能新旧混合
    if (!recoverInterruptedSwap(pWarn, &strErr)) return fnFailed(strErr);   // 20261005 ZJH 先收拾上次中断的整套写
    State st;                                              // 20261005 ZJH 新状态（全部读成功才发布）
    AlignProductTable table;                               // 20261005 ZJH 品种表
    bool bExists = false;                                  // 20261005 ZJH 文件在不在
    if (!readDataFile(productsPath(), &table, &bExists, &strErr)) return fnFailed(strErr);   // 20261005 ZJH 坏了：报错，保留原文件（S-CFG-17）
    if (!bExists) {                                        // 20261005 ZJH 没有品种表：只有目录里也没有别的数据才算空表
        const QStringList lstJson{QStringLiteral("*.json")};                                       // 20261005 ZJH 数据文件
        const bool bCalibData = !QDir(m_strRootDir + QStringLiteral("/calib")).entryList(lstJson, QDir::Files).isEmpty();    // 20261005 ZJH 有标定文件
        const bool bSearchData = !QDir(m_strRootDir + QStringLiteral("/search")).entryList(lstJson, QDir::Files).isEmpty();  // 20261005 ZJH 有 SearchData
        if (bCalibData || bSearchData) {                   // 20261005 ZJH 品种表丢了而标定还在：当空表就会在下次写时用缺省品种重建（X-15）
            // 20261031 ZJH 报出品种表路径
            return fnFailed(QCoreApplication::translate("AlignData", "%1 不在，但 calib/ 或 search/ 里有数据：按损坏处理，不当空表（S-CFG-17）")
                                .arg(productsPath()));
        }
    }
    const int nCount = static_cast<int>(table.vecProducts.size());            // 20261005 ZJH 品种数（文件不在 = 0）
    st.pProducts = std::make_shared<const AlignProductTable>(std::move(table));   // 20261005 ZJH 品种表快照
    for (int i = 0; i < nCount; ++i) {                     // 20261005 ZJH 逐品种读标定，边界 = 品种数（同号，S-CFG-16）
        AlignCalibRecord rec = AlignCalibRecord::makeDefault(m_shape);   // 20261005 ZJH 缺省：没标定
        bool bCalibExists = false;                         // 20261005 ZJH 文件在不在
        if (!readDataFile(calibPath(i), &rec, &bCalibExists, &strErr)) return fnFailed(strErr);   // 20261005 ZJH 坏了：报错不重建
        QString strShapeErr;                               // 20261005 ZJH 形状原因
        if (bCalibExists && !rec.matchesShape(m_shape, &strShapeErr)) {   // 20261005 ZJH 位置数改过而标定是旧的
            return fnFailed(withPath(calibPath(i), strShapeErr));         // 20261031 ZJH 报出标定文件路径与形状不对的原因
        }
        st.vecCalib.push_back(std::make_shared<const AlignCalibRecord>(std::move(rec)));   // 20261005 ZJH 收下
    }
    for (int i = 0; i < nCount; ++i) {                     // 20261005 ZJH 逐品种读 SearchData，边界 = 品种数
        AlignSearchData data = AlignSearchData::makeDefault(m_shape);   // 20261005 ZJH 缺省：空缓存
        bool bSearchExists = false;                        // 20261005 ZJH 文件在不在
        QString strSearchErr;                              // 20261005 ZJH 读失败原因
        AlignSearchData loaded;                            // 20261005 ZJH 读出的内容
        // 20261005 ZJH 缓存坏了 / 形状不对：告警并按空缓存起（只是丢了上次拍照结果，重拍即可；不让整工位起不来）
        if (!readDataFile(searchPath(i), &loaded, &bSearchExists, &strSearchErr) ||
            (bSearchExists && !loaded.matchesShape(m_shape, &strSearchErr))) {
            if (pWarn != nullptr) {                        // 20261005 ZJH 调用方要告警
                // 20261005 ZJH 读文件那一层的原因已带路径，形状原因不带：没带的补上，告警里总能看到是哪一份
                const QString strWhy = strSearchErr.contains(searchPath(i)) ? strSearchErr : withPath(searchPath(i), strSearchErr);
                // 20261031 ZJH 记一条告警，这一品种按空缓存起
                *pWarn << QCoreApplication::translate("AlignData", "SearchData 读不了，按空缓存处理：%1").arg(strWhy);
            }
        } else if (bSearchExists) {                        // 20261005 ZJH 读成功：用文件里的
            data = std::move(loaded);                      // 20261005 ZJH 收下
        }
        st.vecSearch.push_back(std::make_shared<const AlignSearchData>(std::move(data)));   // 20261005 ZJH 收下
    }
    m_baProductsPrint = alignFileFingerprint(productsPath());   // 20261005 ZJH 记下这次看到的品种表（写前比对，防旧快照覆盖外部替换的新数据）
    m_eLoadState = LoadState::Loaded;                      // 20261005 ZJH 写接口从此放行
    m_bLoaded.store(true);                                 // 20261005 ZJH 无锁镜像同步
    m_strLoadError.clear();                                // 20261005 ZJH 清掉上次失败的原因
    std::lock_guard<std::mutex> lockState(m_mutexState);   // 20261005 ZJH 发布：一次替换整张指针表
    m_state = std::move(st);                               // 20261005 ZJH 新状态生效
    return true;                                           // 20261005 ZJH 成功
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 写
// ---------------------------------------------------------------------------

bool AlignDataStore::writeProducts(const AlignProductTable& table, QString* pErr) const {
    return validateAndWrite(table, productsPath(), pErr);   // 20261005 ZJH 校验并原子写
}

// 20261031 ZJH 把标定与搜索数据补到 nCount 份，新补的都是缺省值
void AlignDataStore::padRecords(State* pState, int nCount) const {
    while (static_cast<int>(pState->vecCalib.size()) < nCount) {   // 20261005 ZJH 标定补到 nCount（只补不缩）
        pState->vecCalib.push_back(std::make_shared<const AlignCalibRecord>(AlignCalibRecord::makeDefault(m_shape)));   // 20261005 ZJH 缺省
    }
    while (static_cast<int>(pState->vecSearch.size()) < nCount) {  // 20261005 ZJH SearchData 补到 nCount
        pState->vecSearch.push_back(std::make_shared<const AlignSearchData>(AlignSearchData::makeDefault(m_shape)));    // 20261005 ZJH 缺省
    }
}

// 20261031 ZJH 在品种表副本上执行编辑回调，校验后原子写盘再发布，值没变就不写
bool AlignDataStore::editProducts(const ProductEditFn& fnEdit, QString* pErr) {
    if (!fnEdit) {   // 20261005 ZJH 防御：空回调
        return fail(pErr, QCoreApplication::translate("AlignData", "AlignDataStore::editProducts：编辑回调为空"));  // 20261031 ZJH 编辑回调为空时直接报错
    }
    std::lock_guard<std::mutex> lockWrite(m_mutexWrite);       // 20261005 ZJH 串行化：读改写之间不会被别的写插进来
    if (!checkWritable(pErr)) return false;                    // 20261005 ZJH 没加载成功 / 盘上被外部替换：不拿旧快照写
    const State cur = snapshot();                              // 20261005 ZJH 当前状态（写锁下它不会再变）
    AlignProductTable table = *cur.pProducts;                  // 20261005 ZJH 在副本上改（写时复制）
    const int nOldCount = static_cast<int>(table.vecProducts.size());   // 20261005 ZJH 改前品种数
    if (!fnEdit(&table, pErr)) {                               // 20261005 ZJH 回调拒绝：整次放弃
        return false;                                          // 20261005 ZJH 原因由回调写
    }
    const int nNewCount = static_cast<int>(table.vecProducts.size());   // 20261005 ZJH 改后品种数
    if (nNewCount < nOldCount) {                               // 20261005 ZJH 品种只补不删（S-CFG-08）：删了会让标定与品种错号
        // 20261031 ZJH 报出改前改后的品种数
        return fail(pErr, QCoreApplication::translate("AlignData", "品种只补不删：改前 %1 个，改后 %2 个").arg(nOldCount).arg(nNewCount));
    }
    if (table.toJson() == cur.pProducts->toJson()) {           // 20261005 ZJH 值没变：不写盘、不发布（与 Solution setter 同口径）
        return true;                                           // 20261005 ZJH 视为成功
    }
    if (!writeProducts(table, pErr)) {                         // 20261005 ZJH 校验或落盘失败：内存不动
        return false;                                          // 20261005 ZJH 原因已写
    }
    // 20261029 ZJH 全仓审核 A1-5：用例钩子（生产为空）——模拟落盘刚完成、文件被别的程序短暂独占
    if (m_fnAfterProductsWriteForTest) {
        m_fnAfterProductsWriteForTest();  // 20261031 ZJH 用例在这里模拟文件被短暂占用
    }
    // 20261005 ZJH 自己刚写的品种表：更新指纹（下次写前比对的基准）。
    // 20261029 ZJH 全仓审核 A1-5：文件刚提交、可能正被别的程序短暂独占（杀毒软件扫新文件）——读不到就隔一会儿再试；
    // 仍读不到时保留旧指纹并告警，不置空（修前置空：此后盘上指纹恒不为空、永远比不上，本实例之后的写全被拒到重新 load）
    QByteArray baPrint = alignFileFingerprint(productsPath());   // 20261029 ZJH 第一次取
    // 20261029 ZJH 取不到（空）且还有次数：等一小段再取，边界 = kPrintAttempts
    for (int nTry = 1; baPrint.isEmpty() && nTry < kPrintAttempts; ++nTry) {
        std::this_thread::sleep_for(std::chrono::milliseconds(kPrintRetryGapMs));   // 20261029 ZJH 让占用方放手
        baPrint = alignFileFingerprint(productsPath());                              // 20261029 ZJH 再取
    }
    // 20261029 ZJH 取到了：换上新指纹；仍取不到：旧指纹不动、记一笔告警（之后的写若被拒，重新加载即可）
    if (!baPrint.isEmpty()) {
        m_baProductsPrint = baPrint;  // 20261031 ZJH 换上新指纹
    } else {  // 20261031 ZJH 连试都取不到
        // 20261031 ZJH 告警：保留旧指纹，之后的写可能被拒
        QZ_LOGW(kLogTag, QStringLiteral("对位数据 %1：品种表已写入，但重算指纹时连试 %2 次都读不到 %3（被别的程序占用？），保留旧指纹；之后的写若被拒请重新加载")
                             .arg(m_strRootDir).arg(kPrintAttempts).arg(productsPath()));
    }
    State next = cur;                                          // 20261005 ZJH 新状态从当前拷（只拷指针）
    next.pProducts = std::make_shared<const AlignProductTable>(std::move(table));   // 20261005 ZJH 换上新品种表
    padRecords(&next, nNewCount);                              // 20261005 ZJH 新增品种配上缺省标定与 SearchData
    std::lock_guard<std::mutex> lockState(m_mutexState);       // 20261005 ZJH 发布
    m_state = std::move(next);                                 // 20261005 ZJH 生效
    return true;                                               // 20261005 ZJH 成功
}

// 20261031 ZJH 改当前品种号，越界拒绝
bool AlignDataStore::setCurrentIndex(int nIndex, QString* pErr) {
    return editProducts([nIndex](AlignProductTable* pTable, QString* pEditErr) {   // 20261005 ZJH 在副本上改当前号
        const int nCount = static_cast<int>(pTable->vecProducts.size());         // 20261005 ZJH 品种数
        if (nIndex < 0 || nIndex >= nCount) {                                     // 20261005 ZJH 越界
            // 20261031 ZJH 报出品种号与品种数
            return fail(pEditErr, QCoreApplication::translate("AlignData", "品种号 %1 超出范围 [0, %2)").arg(nIndex).arg(nCount));
        }
        pTable->nCurrentIndex = nIndex;   // 20261005 ZJH 改当前号
        return true;                      // 20261005 ZJH 接受
    }, pErr);  // 20261031 ZJH 交给统一的读改写流程
}

// 20261031 ZJH 改某品种的某一组补偿量，品种号或补偿号越界拒绝
bool AlignDataStore::setOffset(int nProduct, int nGroup, const OffsetEntry& entry, QString* pErr) {
    return editProducts([nProduct, nGroup, entry](AlignProductTable* pTable, QString* pEditErr) {   // 20261005 ZJH 在副本上改一组补偿
        const int nCount = static_cast<int>(pTable->vecProducts.size());         // 20261005 ZJH 品种数
        if (nProduct < 0 || nProduct >= nCount) {                                 // 20261005 ZJH 品种号越界
            // 20261031 ZJH 报出品种号与品种数
            return fail(pEditErr, QCoreApplication::translate("AlignData", "品种号 %1 超出范围 [0, %2)").arg(nProduct).arg(nCount));
        }
        if (nGroup < 0 || nGroup >= kOffsetGroupCount) {                          // 20261005 ZJH 补偿号越界
            // 20261031 ZJH 报出补偿号与补偿组数
            return fail(pEditErr, QCoreApplication::translate("AlignData", "补偿号 %1 超出范围 [0, %2)").arg(nGroup).arg(kOffsetGroupCount));
        }
        pTable->vecProducts[nProduct].arrOffset[static_cast<std::size_t>(nGroup)] = entry;   // 20261005 ZJH 改这一组
        return true;                                                              // 20261005 ZJH 接受（有限性由落盘前的校验把关）
    }, pErr);  // 20261031 ZJH 交给统一的读改写流程
}

// 20261031 ZJH 品种数补到 nCount，只补不删
bool AlignDataStore::ensureProductCount(int nCount, QString* pErr) {
    if (nCount < 0 || nCount > kAlignMaxProducts) {   // 20261005 ZJH 防御：越界的品种数
        // 20261031 ZJH 报出请求的品种数与上限
        return fail(pErr, QCoreApplication::translate("AlignData", "品种数 %1 超出范围 [0, %2]").arg(nCount).arg(kAlignMaxProducts));
    }
    const int nPositionNum = m_shape.nPositionNum;    // 20261005 ZJH 新品种按工位位置数建
    return editProducts([nCount, nPositionNum](AlignProductTable* pTable, QString*) {   // 20261005 ZJH 在副本上补齐
        pTable->ensureCount(nCount, nPositionNum);    // 20261005 ZJH 只补不删
        return true;                                  // 20261005 ZJH 接受（没变化时 editProducts 不写盘）
    }, pErr);  // 20261031 ZJH 交给统一的读改写流程
}

// 20261031 ZJH 写某品种的标定：核形状后原子写盘，再发布新快照
bool AlignDataStore::saveCalib(int nProduct, const AlignCalibRecord& rec, QString* pErr) {
    std::lock_guard<std::mutex> lockWrite(m_mutexWrite);   // 20261005 ZJH 串行化
    if (!checkWritable(pErr)) return false;                // 20261005 ZJH 没加载成功 / 目录被外部替换：不写
    const State cur = snapshot();                          // 20261005 ZJH 当前状态
    const int nCount = static_cast<int>(cur.pProducts->vecProducts.size());   // 20261005 ZJH 品种数
    if (nProduct < 0 || nProduct >= nCount) {              // 20261005 ZJH 品种号越界：标定与品种同号，不能有孤儿标定
        // 20261031 ZJH 报出品种号与品种数
        return fail(pErr, QCoreApplication::translate("AlignData", "品种号 %1 超出范围 [0, %2)").arg(nProduct).arg(nCount));
    }
    QString strShapeErr;                                   // 20261005 ZJH 形状原因
    if (!rec.matchesShape(m_shape, &strShapeErr)) {        // 20261005 ZJH 组数不对
        return fail(pErr, withPath(calibPath(nProduct), strShapeErr));     // 20261031 ZJH 报出标定文件路径与形状不对的原因
    }
    if (!validateAndWrite(rec, calibPath(nProduct), pErr)) return false;   // 20261005 ZJH 校验并原子写；失败内存不动
    State next = cur;                                      // 20261005 ZJH 新状态
    padRecords(&next, nCount);                             // 20261005 ZJH 防御：保证下标有效
    next.vecCalib[nProduct] = std::make_shared<const AlignCalibRecord>(rec);   // 20261005 ZJH 换上新标定
    std::lock_guard<std::mutex> lockState(m_mutexState);   // 20261005 ZJH 发布
    m_state = std::move(next);                             // 20261005 ZJH 生效
    return true;                                           // 20261005 ZJH 成功
}

// 20261031 ZJH 写某品种的搜索数据：核形状后原子写盘，再发布新快照
bool AlignDataStore::saveSearchData(int nProduct, const AlignSearchData& data, QString* pErr) {
    std::lock_guard<std::mutex> lockWrite(m_mutexWrite);   // 20261005 ZJH 串行化
    if (!checkWritable(pErr)) return false;                // 20261005 ZJH 没加载成功 / 目录被外部替换：不写
    const State cur = snapshot();                          // 20261005 ZJH 当前状态
    const int nCount = static_cast<int>(cur.pProducts->vecProducts.size());   // 20261005 ZJH 品种数
    if (nProduct < 0 || nProduct >= nCount) {              // 20261005 ZJH 品种号越界
        // 20261031 ZJH 报出品种号与品种数
        return fail(pErr, QCoreApplication::translate("AlignData", "品种号 %1 超出范围 [0, %2)").arg(nProduct).arg(nCount));
    }
    QString strShapeErr;                                   // 20261005 ZJH 形状原因
    if (!data.matchesShape(m_shape, &strShapeErr)) {       // 20261005 ZJH 槽数不对
        return fail(pErr, withPath(searchPath(nProduct), strShapeErr));      // 20261031 ZJH 报出文件路径与形状不对的原因
    }
    if (!validateAndWrite(data, searchPath(nProduct), pErr)) return false;   // 20261005 ZJH 校验并原子写；失败内存不动
    State next = cur;                                      // 20261005 ZJH 新状态
    padRecords(&next, nCount);                             // 20261005 ZJH 防御：保证下标有效
    next.vecSearch[nProduct] = std::make_shared<const AlignSearchData>(data);   // 20261005 ZJH 换上新 SearchData
    std::lock_guard<std::mutex> lockState(m_mutexState);   // 20261005 ZJH 发布
    m_state = std::move(next);                             // 20261005 ZJH 生效
    return true;                                           // 20261005 ZJH 成功
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 整套写（BV 导入）
// ---------------------------------------------------------------------------

bool AlignDataStore::writeAll(const QString& strRootDir, const AlignStoreShape& shape, const AlignStoreData& data, QString* pErr) {
    const QString strRoot = QDir::cleanPath(strRootDir);              // 20261005 ZJH 规范化
    const QString strStaging = strRoot + kStagingSuffix;              // 20261005 ZJH 旁路目录
    const QString strOld = strRoot + kOldSuffix;                      // 20261005 ZJH 旧整套暂存
    const int nCount = static_cast<int>(data.products.vecProducts.size());   // 20261005 ZJH 品种数
    // 20261005 ZJH 形状先核（不碰磁盘）：标定、SearchData 必须每品种一份且组数对（S-CFG-15、S-CFG-16）
    if (data.vecCalib.size() != nCount || data.vecSearch.size() != nCount) {
        // 20261031 ZJH 报出三类数据各自的份数
        return fail(pErr, QCoreApplication::translate("AlignData", "整套写入：品种 %1 个，标定 %2 份，SearchData %3 份，必须一一对应")
                              .arg(nCount).arg(data.vecCalib.size()).arg(data.vecSearch.size()));
    }
    for (int i = 0; i < nCount; ++i) {                                // 20261005 ZJH 逐品种核形状，边界 = 品种数
        QString strShapeErr;                                          // 20261005 ZJH 形状原因
        if (!data.vecCalib.at(i).matchesShape(shape, &strShapeErr)) {  // 20261005 ZJH 标定组数不对
            return fail(pErr, withPath(calibPathIn(strRoot, i), strShapeErr));  // 20261031 ZJH 报出标定文件路径与原因
        }
        if (!data.vecSearch.at(i).matchesShape(shape, &strShapeErr)) {   // 20261005 ZJH SearchData 槽数不对
            return fail(pErr, withPath(searchPathIn(strRoot, i), strShapeErr));  // 20261031 ZJH 报出搜索数据文件路径与原因
        }
    }
    if (alignIsLink(strRoot)) {                                       // 20261005 ZJH 正式目录是链接 / 联接点：整套替换会删到链接目标、把数据搬回本机
        // 20261031 ZJH 报出正式目录
        return fail(pErr, QCoreApplication::translate("AlignData", "对位数据目录 %1 是符号链接或联接点：整套替换会破坏链接指向的目录，拒绝；请改成实目录后再写")
                              .arg(strRoot));
    }
    if (!QFileInfo(strRoot).exists() && QFileInfo(strOld).isDir()) {  // 20261005 ZJH 上次整套写中断还没恢复：现在写会让旧整套永远留在 .old
        // 20261031 ZJH 报出正式目录与旧数据所在
        return fail(pErr, QCoreApplication::translate("AlignData", "对位数据目录 %1 上次整套写入中断，旧数据还在 %2：先加载一次让它恢复，再整套写")
                              .arg(strRoot, strOld));
    }
    QString strNewestFile;                                            // 20261005 ZJH 盘上版本最高的文件
    const int nDiskVersion = alignNewestVersionIn(strRoot, &strNewestFile);   // 20261005 ZJH 整套里任一文件（不只 products.json）的最高版本
    if (nDiskVersion > kAlignDataFormatVersion) {                     // 20261005 ZJH 更新版本的程序存的：不盖
        // 20261031 ZJH 报出版本最高的文件与两个版本号
        return fail(pErr, QCoreApplication::translate("AlignData", "对位数据文件 %1 是更新版本（格式 %2）的程序存的，本程序（格式 %3）不覆盖它所在的整套")
                              .arg(strNewestFile).arg(nDiskVersion).arg(kAlignDataFormatVersion));
    }
    QString strRemoveErr;                                             // 20261005 ZJH 删除失败的原因
    if (!alignRemoveTree(strStaging, &strRemoveErr)) {                // 20261005 ZJH 上次残留的旁路目录删不掉（不跟随链接）
        return fail(pErr, QCoreApplication::translate("AlignData", "清不掉上次残留的临时目录：%1").arg(strRemoveErr));  // 20261031 ZJH 报出删除失败的原因
    }
    // 20261005 ZJH 逐个文件「校验 + 写」进旁路目录；任何一个失败就删掉旁路目录，正式目录一个字节都没动
    const auto fnAbort = [&strStaging](QString* pErrOut, const QString& strReason) {
        QString strIgnored;                     // 20261005 ZJH 清旁路失败的原因（不掩盖真正的失败原因）
        alignRemoveTree(strStaging, &strIgnored);   // 20261005 ZJH 清掉写了一半的新整套（不跟随链接）
        return fail(pErrOut, strReason);        // 20261005 ZJH 报原因
    };
    QString strErr;                                                   // 20261005 ZJH 单文件写的原因
    if (!validateAndWrite(data.products, productsPathIn(strStaging), &strErr)) return fnAbort(pErr, strErr);   // 20261005 ZJH 品种表
    for (int i = 0; i < nCount; ++i) {                                // 20261005 ZJH 每品种的标定与 SearchData
        if (!validateAndWrite(data.vecCalib.at(i), calibPathIn(strStaging, i), &strErr)) return fnAbort(pErr, strErr);    // 20261005 ZJH 标定
        if (!validateAndWrite(data.vecSearch.at(i), searchPathIn(strStaging, i), &strErr)) return fnAbort(pErr, strErr);  // 20261005 ZJH SearchData
    }
    // 20261005 ZJH 对换：旧正式目录 → .old，旁路 → 正式；第二步失败把 .old 改回来
    const bool bHadRoot = QFileInfo(strRoot).exists();                // 20261005 ZJH 原来有没有正式目录
    if (bHadRoot) {                                                   // 20261005 ZJH 有：先挪走
        if (!alignRemoveTree(strOld, &strRemoveErr)) {                // 20261005 ZJH 上次成功写入后残留的 .old 删不掉（不跟随链接）
            // 20261031 ZJH 报出删除失败的原因
            return fnAbort(pErr, QCoreApplication::translate("AlignData", "清不掉上次残留的旧数据目录：%1").arg(strRemoveErr));
        }
        if (!QDir().rename(strRoot, strOld)) {                        // 20261005 ZJH 挪不走（目录被占用）
            // 20261031 ZJH 报出正式目录
            return fnAbort(pErr, QCoreApplication::translate("AlignData", "对位数据目录改名失败（是否被别的程序占用？）：%1").arg(strRoot));
        }
    } else if (!QDir().mkpath(QFileInfo(strRoot).absolutePath())) {   // 20261005 ZJH 没有：确保父目录在
        return fnAbort(pErr, QCoreApplication::translate("AlignData", "对位数据目录建不了：%1").arg(QFileInfo(strRoot).absolutePath()));  // 20261031 ZJH 报出建不了的父目录
    }
    if (!QDir().rename(strStaging, strRoot)) {                        // 20261005 ZJH 新整套就位失败
        if (bHadRoot && !QDir().rename(strOld, strRoot)) {            // 20261005 ZJH 原来有：改回去；改回也失败要如实说
            // 20261031 ZJH 报出旧整套所在的目录
            return fnAbort(pErr, QCoreApplication::translate("AlignData", "新的对位数据目录就位失败，旧数据也没能改回：旧整套在 %1（下次加载时会自动恢复）")
                                     .arg(strOld));
        }
        // 20261031 ZJH 报出正式目录，原有数据已改回或本来就没有
        return fnAbort(pErr, QCoreApplication::translate("AlignData", "新的对位数据目录就位失败：%1；现有数据未改动").arg(strRoot));
    }
    if (bHadRoot) {                                                   // 20261005 ZJH 成功：删旧整套（不跟随链接）
        QString strIgnored;                                           // 20261005 ZJH 删不掉无害：正式目录已完好，下次整套写开头再清
        alignRemoveTree(strOld, &strIgnored);  // 20261031 ZJH 删不掉也不报错
    }
    return true;   // 20261005 ZJH 成功：正式目录是新的整套
}

}  // namespace quartz::align

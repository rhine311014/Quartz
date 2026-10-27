#pragma once
// 20261027 ZJH A4：假的姊妹项目（QuartzDLTool）命令行——按命令写约定的文件、回约定的输出；训练那一步可以「扣着」不结束（看进度、放弃、启动闸）。
// TestTrainJob.cpp 与界面场景（TestToolFlowUi.cpp 的 train）共用。都在界面线程上回调（排进事件循环）
#include "TrainRunner.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>
#include <functional>

namespace quartz::test {

using quartz::ui::ISisterCli;

// 20261027 ZJH 写一个 JSON 对象文件（建父目录）
inline void writeJson(const QString& strPath, const QJsonObject& o) {
    QDir().mkpath(QFileInfo(strPath).absolutePath());
    QFile f(strPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return;
    f.write(QJsonDocument(o).toJson());
}

// 20261027 ZJH 拼一个交付包目录（manifest.json + model.hdl 占位）
inline void writePackage(const QString& strDir, const QString& strKind) {
    // 20261027 ZJH 评审 I3：清单写全（同 DlPackage readManifest 要的那几条）
    writeJson(strDir + QStringLiteral("/manifest.json"),
              QJsonObject{{QStringLiteral("qdl_version"), QStringLiteral("1")}, {QStringLiteral("kind"), strKind}, {QStringLiteral("format"), QStringLiteral("hdl")},
                          {QStringLiteral("weight_file"), QStringLiteral("model.hdl")}, {QStringLiteral("class_names"), QJsonArray{QStringLiteral("good"), QStringLiteral("bad")}},
                          {QStringLiteral("input_width"), 64}, {QStringLiteral("input_height"), 64}, {QStringLiteral("input_channels"), 3},
                          {QStringLiteral("range_min"), 0.0}, {QStringLiteral("range_max"), 1.0}});
    QFile f(strDir + QStringLiteral("/model.hdl"));
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write("hdl");
}

// 20261027 ZJH 假的姊妹命令行：按命令写约定的文件、回约定的输出；训练那一步可以「扣着」不结束（看进度、放弃、启动闸）
class FakeSisterCli : public ISisterCli {
public:
    QList<QStringList> lstCalls;   // 起过的命令
    bool bHoldTrain = false;       // 训练那一步扣着
    bool bHoldEvaluate = false;    // 20261027 ZJH 评估那一步扣着（评估中放弃要当场杀）
    int  nTrainRc = 0;             // 训练的退出码
    QString strTrainMessage;       // 训练失败时 status.json 的 message
    int  nDeployRc = 0;            // 打包的退出码
    QString strDeployKind = QStringLiteral("anomaly");   // 打出来的包的种类
    QString strJobDir;             // 训练建的作业目录（扣着时用例要往里写状态）
    bool start(const QStringList& lstArgs, LineFn fnLine, DoneFn fnDone, QString* pWhy) override {
        if (m_bRunning) {
            if (pWhy) *pWhy = QStringLiteral("busy");
            return false;
        }
        lstCalls << lstArgs;
        m_bRunning = true;
        m_fnLine = std::move(fnLine);
        m_fnDone = std::move(fnDone);
        const QString strCmd = lstArgs.value(0);
        if (strCmd == QLatin1String("--init-project")) {
            QDir().mkpath(lstArgs.value(2));
            writeJson(lstArgs.value(2) + QStringLiteral("/project.json"), QJsonObject{{QStringLiteral("task"), lstArgs.value(5)}});
            finishLater(0, QStringLiteral("项目已创建：%1/project.json").arg(lstArgs.value(2)));
        } else if (strCmd == QLatin1String("--train-new")) {
            strJobDir = lstArgs.value(1) + QStringLiteral("/训练/20261027-080000");
            writeJson(strJobDir + QStringLiteral("/status.json"), QJsonObject{{QStringLiteral("state"), QStringLiteral("running")}, {QStringLiteral("epoch_total"), 10}});
            m_fnLine(QStringLiteral("训练作业已建立：%1").arg(strJobDir));
            if (!bHoldTrain) releaseTrain();
        } else if (strCmd == QLatin1String("--evaluate")) {
            if (bHoldEvaluate) return true;   // 20261027 ZJH 扣着：等 kill
            writeJson(lstArgs.value(1) + QStringLiteral("/评估/val_1/report.json"),
                      QJsonObject{{QStringLiteral("when_ms"), 100.0},
                                  {QStringLiteral("anomaly"), QJsonObject{{QStringLiteral("escape"), 1}, {QStringLiteral("overkill"), 2}, {QStringLiteral("auc"), 0.97},
                                                                          {QStringLiteral("has_threshold"), true}, {QStringLiteral("threshold"), 0.4},
                                                                          {QStringLiteral("ok_images"), 20}, {QStringLiteral("ng_images"), 0}}}});
            finishLater(0, QStringLiteral("评估完"));
        } else if (strCmd == QLatin1String("--deploy")) {
            const QString strPkg = lstArgs.value(2) + QLatin1Char('/') + lstArgs.value(4);
            if (nDeployRc == 0) writePackage(strPkg, strDeployKind);
            finishLater(nDeployRc, nDeployRc == 0 ? QStringLiteral("交付包已生成：%1").arg(strPkg) : QStringLiteral("导出失败"));
        } else {
            finishLater(2, QStringLiteral("unknown"));
        }
        return true;
    }
    void releaseTrain() {   // 20261027 ZJH 训练结束（按 nTrainRc）
        if (nTrainRc == 0) {
            writeJson(strJobDir + QStringLiteral("/status.json"), QJsonObject{{QStringLiteral("state"), QStringLiteral("finished")}, {QStringLiteral("epoch_current"), 10}, {QStringLiteral("epoch_total"), 10}});
            writeJson(strJobDir + QStringLiteral("/ckpt/best.anomaly.json"), QJsonObject{{QStringLiteral("threshold"), 0.35}});
        } else {
            writeJson(strJobDir + QStringLiteral("/status.json"), QJsonObject{{QStringLiteral("state"), QStringLiteral("failed")}, {QStringLiteral("message"), strTrainMessage}});
        }
        finishLater(nTrainRc, QStringLiteral("train done"));
    }
    void kill() override {
        if (m_bRunning) finishLater(-1, QStringLiteral("killed"));
    }
    bool running() const override { return m_bRunning; }

private:
    void finishLater(int nRc, const QString& strOut) {
        DoneFn fn = m_fnDone;
        LineFn fnLine = m_fnLine;
        QTimer::singleShot(0, [this, fn, fnLine, nRc, strOut] {
            // 20261027 ZJH 同真进程：先逐行交输出、再说结束
            for (const QString& strLine : strOut.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                if (fnLine) fnLine(strLine);
            }
            m_bRunning = false;
            if (fn) fn(nRc, strOut + QLatin1Char('\n'));
        });
    }
    bool m_bRunning = false;
    LineFn m_fnLine;
    DoneFn m_fnDone;
};


}   // namespace quartz::test

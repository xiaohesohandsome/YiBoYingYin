#include "localtranslator.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QCoreApplication>
#include <QProcessEnvironment>
#include <QSettings>
#include <QDebug>

LocalTranslator::LocalTranslator(QObject* parent)
    : QObject(parent)
{
}

LocalTranslator::~LocalTranslator()
{
    stop();
}

QString LocalTranslator::findPythonPath()
{
    QStringList candidates;
#ifdef Q_OS_WIN
    candidates << "C:/Users/handsome/AppData/Local/Programs/Python/Python310/python.exe";
    candidates << "C:/Python310/python.exe";
    candidates << "C:/Python311/python.exe";
    candidates << "C:/Python312/python.exe";
#endif
    candidates << "python";
    candidates << "python3";

    for (const QString& path : candidates) {
        if (path.contains('/')) {
            if (QFile::exists(path)) return path;
        } else {
            QProcess test;
            test.start(path, QStringList() << "--version");
            if (test.waitForFinished(3000) && test.exitCode() == 0)
                return path;
        }
    }
    return QString();
}

QString LocalTranslator::defaultModelDir()
{
    return QCoreApplication::applicationDirPath() + "/models/translation/en-zh";
}

bool LocalTranslator::start(const QString& modelDir, const QString& pythonPath)
{
    if (m_process && m_process->state() != QProcess::NotRunning) {
        return true;
    }

    QString pyPath = pythonPath.isEmpty() ? findPythonPath() : pythonPath;
    if (pyPath.isEmpty()) {
        emit startFailed(tr("未找到 Python 解释器"));
        return false;
    }

    QString scriptPath = QCoreApplication::applicationDirPath() + "/local_translate.py";
    if (!QFile::exists(scriptPath)) {
        scriptPath = QDir(QCoreApplication::applicationDirPath()).filePath("../local_translate.py");
    }
    if (!QFile::exists(scriptPath)) {
        scriptPath = QDir(QCoreApplication::applicationDirPath()).filePath("../../YiBoyingyin/local_translate.py");
    }
    if (!QFile::exists(scriptPath)) {
        QDir dir(QCoreApplication::applicationDirPath());
        while (dir.cdUp()) {
            QString candidate = dir.filePath("local_translate.py");
            if (QFile::exists(candidate)) {
                scriptPath = candidate;
                break;
            }
            if (dir.isRoot()) break;
        }
    }
    if (!QFile::exists(scriptPath)) {
        emit startFailed(tr("未找到翻译脚本: local_translate.py"));
        return false;
    }

    QString model = modelDir.isEmpty() ? defaultModelDir() : modelDir;
    if (!QDir(model).exists()) {
        emit startFailed(tr("翻译模型目录不存在: %1").arg(model));
        return false;
    }

    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("PYTHONIOENCODING", "utf-8");
    env.insert("PYTHONUTF8", "1");
    m_process->setProcessEnvironment(env);

    connect(m_process, &QProcess::readyRead, this, &LocalTranslator::onReadyRead);
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &LocalTranslator::onProcessFinished);
    connect(m_process, &QProcess::errorOccurred, this, &LocalTranslator::onProcessError);

    QStringList args;
    args << scriptPath << model;

    qDebug() << "Starting local translator:" << pyPath << args;
    m_process->start(pyPath, args);

    if (!m_process->waitForStarted(5000)) {
        emit startFailed(tr("启动翻译进程失败"));
        m_process->deleteLater();
        m_process = nullptr;
        return false;
    }

    return true;
}

void LocalTranslator::stop()
{
    if (m_process && m_process->state() != QProcess::NotRunning) {
        sendRequest({{"type", "quit"}});
        m_process->waitForFinished(3000);
        if (m_process->state() != QProcess::NotRunning) {
            m_process->kill();
            m_process->waitForFinished(1000);
        }
        m_process->deleteLater();
        m_process = nullptr;
    }
}

bool LocalTranslator::isRunning() const
{
    return m_process && m_process->state() == QProcess::Running;
}

void LocalTranslator::translate(const QString& text, int id)
{
    QJsonObject req;
    req["type"] = "translate";
    req["text"] = text;
    req["id"] = id;
    sendRequest(req);
}

void LocalTranslator::translateBatch(const QStringList& texts, int id)
{
    QJsonArray arr;
    for (const QString& t : texts) arr.append(t);

    QJsonObject req;
    req["type"] = "translate_batch";
    req["texts"] = arr;
    req["id"] = id;
    sendRequest(req);
}

void LocalTranslator::sendRequest(const QJsonObject& req)
{
    if (!m_process || m_process->state() != QProcess::Running) {
        emit errorOccurred(tr("翻译进程未运行"));
        return;
    }

    QJsonDocument doc(req);
    QByteArray data = doc.toJson(QJsonDocument::Compact) + "\n";
    m_process->write(data);
}

void LocalTranslator::onReadyRead()
{
    if (!m_process) return;

    m_buffer += QString::fromUtf8(m_process->readAll());

    int newlineIdx;
    while ((newlineIdx = m_buffer.indexOf('\n')) >= 0) {
        QString line = m_buffer.left(newlineIdx).trimmed();
        m_buffer = m_buffer.mid(newlineIdx + 1);

        if (line.isEmpty()) continue;

        QJsonParseError err;
        QJsonDocument doc = QJsonDocument::fromJson(line.toUtf8(), &err);
        if (err.error != QJsonParseError::NoError) {
            qDebug() << "JSON parse error from translator:" << err.errorString();
            continue;
        }

        handleResponse(doc.object());
    }
}

void LocalTranslator::handleResponse(const QJsonObject& resp)
{
    QString type = resp["type"].toString();

    if (type == "ready") {
        qDebug() << "Local translator ready";
        emit started();
    } else if (type == "result") {
        int id = resp["id"].toInt();
        QString translation = resp["translation"].toString();
        emit resultReady(id, translation);
    } else if (type == "batch_result") {
        int id = resp["id"].toInt();
        QStringList translations;
        QJsonArray arr = resp["translations"].toArray();
        for (const QJsonValue& v : arr) translations << v.toString();
        emit batchResultReady(id, translations);
    } else if (type == "error") {
        emit errorOccurred(resp["message"].toString());
    } else if (type == "bye") {
        qDebug() << "Local translator shutting down";
    }
}

void LocalTranslator::onProcessFinished(int exitCode, QProcess::ExitStatus status)
{
    Q_UNUSED(exitCode)
    Q_UNUSED(status)
    qDebug() << "Local translator process finished";
}

void LocalTranslator::onProcessError(QProcess::ProcessError error)
{
    QString msg;
    switch (error) {
    case QProcess::FailedToStart: msg = tr("翻译进程启动失败"); break;
    case QProcess::Crashed: msg = tr("翻译进程崩溃"); break;
    case QProcess::Timedout: msg = tr("翻译进程超时"); break;
    default: msg = tr("翻译进程错误"); break;
    }
    emit errorOccurred(msg);
}

#pragma once

#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QQueue>
#include <QJsonObject>

class LocalTranslator : public QObject
{
    Q_OBJECT
public:
    explicit LocalTranslator(QObject* parent = nullptr);
    ~LocalTranslator();

    bool start(const QString& modelDir, const QString& pythonPath = QString());
    void stop();
    bool isRunning() const;

    void translate(const QString& text, int id = 0);
    void translateBatch(const QStringList& texts, int id = 0);

    static QString findPythonPath();
    static QString defaultModelDir();

signals:
    void started();
    void startFailed(const QString& error);
    void resultReady(int id, const QString& translation);
    void batchResultReady(int id, const QStringList& translations);
    void errorOccurred(const QString& error);

private slots:
    void onReadyRead();
    void onProcessFinished(int exitCode, QProcess::ExitStatus status);
    void onProcessError(QProcess::ProcessError error);

private:
    void sendRequest(const QJsonObject& req);
    void handleResponse(const QJsonObject& resp);

    QProcess* m_process = nullptr;
    QString m_buffer;
    int m_requestId = 0;
};

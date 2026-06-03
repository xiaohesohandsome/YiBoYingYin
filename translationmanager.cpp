#include "translationmanager.h"
#include "localtranslator.h"

#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QFile>
#include <QTextStream>
#include <QStringConverter>
#include <QDateTime>
#include <QUrl>
#include <QUrlQuery>
#include <QEventLoop>
#include <QCoreApplication>
#include <QRandomGenerator>
#include <QTimer>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QCryptographicHash>
#include <QMessageAuthenticationCode>   // HMAC-SHA256

// 静态实例指针
TranslationManager* TranslationManager::m_instance = nullptr;

/**
 * @brief 构造函数
 * @param parent 父对象
 */
TranslationManager::TranslationManager(QObject* parent)
    : QObject(parent)
    , m_networkManager(new QNetworkAccessManager(this))
{
}

/**
 * @brief 获取单例实例
 * @return TranslationManager 全局唯一实例
 */
TranslationManager* TranslationManager::instance() {
    if (!m_instance) m_instance = new TranslationManager();
    return m_instance;
}

/**
 * @brief 根据服务类型进行限速等待
 * @param service 翻译服务类型
 *
 * 根据配置的 maxQps 计算最小请求间隔，必要时阻塞当前线程。
 * 腾讯服务强制限制为5 QPS。
 */
void TranslationManager::rateLimitSleepIfNeeded(TranslationManager::Service service) {
    int desiredQps = qMax(1, m_config.maxQps);
    if (service == TranslationManager::Tencent) {
        desiredQps = qMin(desiredQps, 5); // 腾讯云接口限 5 QPS
    }
    const int minIntervalMs = 1000 / desiredQps;

    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    qint64 waitMs = 0;
    if (m_lastRequestMs > 0) {
        const qint64 elapsed = nowMs - m_lastRequestMs;
        if (elapsed < minIntervalMs) waitMs = minIntervalMs - elapsed;
    }
    if (waitMs > 0) {
        QEventLoop loop;
        QTimer::singleShot(static_cast<int>(waitMs), &loop, &QEventLoop::quit);
        loop.exec();
    }
    m_lastRequestMs = QDateTime::currentMSecsSinceEpoch();
}

// ---------- 百度翻译 ----------

/**
 * @brief 生成百度翻译 API 的签名（MD5）
 * @param text 待翻译文本
 * @param appId 应用ID
 * @param secretKey 密钥
 * @param salt 随机数
 * @return 签名字符串（32位十六进制）
 */
QString TranslationManager::generateBaiduSign(const QString& text, const QString& appId,
                                              const QString& secretKey, int salt) {
    const QString signStr = appId + text + QString::number(salt) + secretKey;
    const QByteArray signData = QCryptographicHash::hash(signStr.toUtf8(), QCryptographicHash::Md5);
    return QString(signData.toHex());
}

/**
 * @brief 百度翻译单条文本
 * @param text 原文
 * @param from 源语言
 * @param to 目标语言
 * @return 翻译结果，失败返回空字符串
 *
 * 内部处理网络请求、JSON解析，出错时发出 translationError 信号。
 */
QString TranslationManager::baiduTranslate(const QString& text, const QString& from, const QString& to) {
    if (m_config.baiduAppId.isEmpty() || m_config.baiduSecretKey.isEmpty()) {
        emit translationError("百度翻译API配置不完整");
        return QString();
    }

    rateLimitSleepIfNeeded(TranslationManager::Baidu);

    const int salt = QDateTime::currentDateTime().toSecsSinceEpoch()
                     + QRandomGenerator::global()->bounded(1000);
    const QString sign = generateBaiduSign(text, m_config.baiduAppId, m_config.baiduSecretKey, salt);

    QUrl url("https://fanyi-api.baidu.com/api/trans/vip/translate");
    QUrlQuery query;
    query.addQueryItem("q", text);
    query.addQueryItem("from", from);
    query.addQueryItem("to", to);
    query.addQueryItem("appid", m_config.baiduAppId);
    query.addQueryItem("salt", QString::number(salt));
    query.addQueryItem("sign", sign);

    QNetworkRequest request(url);
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    request.setAttribute(QNetworkRequest::Http2AllowedAttribute, true);
#endif
    request.setRawHeader("Connection", "keep-alive");
    request.setRawHeader("Accept-Encoding", "gzip");
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded;charset=utf-8");

    QEventLoop loop;
    QNetworkReply* reply = m_networkManager->post(request, query.toString(QUrl::FullyEncoded).toUtf8());

    QTimer timer; timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &loop, [&](){ if (reply->isRunning()) reply->abort(); });
    timer.start(m_config.requestTimeoutMs);

    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();

    if (reply->error() != QNetworkReply::NoError) {
        const QString error = QString("百度翻译网络错误: %1").arg(reply->errorString());
        reply->deleteLater();
        emit translationError(error);
        return QString();
    }

    const QByteArray response = reply->readAll();
    reply->deleteLater();

    const QJsonDocument doc = QJsonDocument::fromJson(response);
    if (!doc.isObject()) {
        emit translationError("百度翻译响应解析失败");
        return QString();
    }
    const QJsonObject obj = doc.object();
    if (obj.contains("error_code")) {
        const QString error = QString("百度翻译API错误[%1]: %2")
                                  .arg(obj.value("error_code").toVariant().toString())
                                  .arg(obj.value("error_msg").toVariant().toString());
        emit translationError(error);
        return QString();
    }

    const QJsonArray transResult = obj.value("trans_result").toArray();
    if (transResult.isEmpty()) {
        emit translationError("百度翻译返回结果为空");
        return QString();
    }

    const QString result = transResult.first().toObject().value("dst").toString();
    emit translationFinished(result);
    return result;
}

/**
 * @brief 百度翻译批量文本（使用 \n 合并发送）
 * @param texts 原文列表
 * @param from 源语言
 * @param to 目标语言
 * @param outResults 输出结果列表
 * @return 是否成功
 *
 * 百度API支持用 \n 合并多个句子，返回结果顺序对应。
 */
bool TranslationManager::baiduTranslateBatch(const QStringList& texts, const QString& from, const QString& to,
                                             QStringList& outResults) {
    outResults.clear();
    if (texts.isEmpty()) return true;
    if (m_config.baiduAppId.isEmpty() || m_config.baiduSecretKey.isEmpty()) {
        emit translationError("百度翻译API配置不完整");
        return false;
    }

    rateLimitSleepIfNeeded(TranslationManager::Baidu);

    const QString joined = texts.join('\n');
    const int salt = QDateTime::currentDateTime().toSecsSinceEpoch()
                     + QRandomGenerator::global()->bounded(1000);
    const QString sign = generateBaiduSign(joined, m_config.baiduAppId, m_config.baiduSecretKey, salt);

    QUrl url("https://fanyi-api.baidu.com/api/trans/vip/translate");
    QNetworkRequest request(url);
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    request.setAttribute(QNetworkRequest::Http2AllowedAttribute, true);
#endif
    request.setRawHeader("Connection", "keep-alive");
    request.setRawHeader("Accept-Encoding", "gzip");
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded;charset=utf-8");

    QUrlQuery q;
    q.addQueryItem("q", joined);
    q.addQueryItem("from", from);
    q.addQueryItem("to", to);
    q.addQueryItem("appid", m_config.baiduAppId);
    q.addQueryItem("salt", QString::number(salt));
    q.addQueryItem("sign", sign);

    QEventLoop loop;
    QNetworkReply* rp = m_networkManager->post(request, q.toString(QUrl::FullyEncoded).toUtf8());

    QTimer timer; timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &loop, [&](){ if (rp->isRunning()) rp->abort(); });
    timer.start(m_config.requestTimeoutMs);

    QObject::connect(rp, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();

    if (rp->error() != QNetworkReply::NoError) {
        const QString error = QString("百度翻译网络错误: %1").arg(rp->errorString());
        rp->deleteLater();
        emit translationError(error);
        return false;
    }

    const QByteArray raw = rp->readAll();
    rp->deleteLater();

    const QJsonDocument doc = QJsonDocument::fromJson(raw);
    if (!doc.isObject()) {
        emit translationError("百度翻译响应解析失败");
        return false;
    }
    const QJsonObject obj = doc.object();
    if (obj.contains("error_code")) {
        const QString error = QString("百度翻译API错误[%1]: %2")
                                  .arg(obj.value("error_code").toVariant().toString())
                                  .arg(obj.value("error_msg").toVariant().toString());
        emit translationError(error);
        return false;
    }

    const QJsonArray arr = obj.value("trans_result").toArray();
    if (arr.isEmpty()) {
        emit translationError("百度翻译返回结果为空");
        return false;
    }

    outResults.reserve(arr.size());
    for (const auto& v : arr) outResults << v.toObject().value("dst").toString();
    while (outResults.size() < texts.size()) outResults << QString();
    return true;
}


// ---------- 腾讯翻译（TC3-HMAC-SHA256 签名）----------

/**
 * @brief HMAC-SHA256 辅助函数
 */
static inline QByteArray hmacSha256(const QByteArray& key, const QByteArray& msg) {
    return QMessageAuthenticationCode::hash(msg, key, QCryptographicHash::Sha256);
}

/**
 * @brief 构建腾讯云 TC3 认证头
 * @param secretId 密钥ID
 * @param secretKey 密钥Key
 * @param service 服务名（如 "tmt"）
 * @param timestamp 时间戳（秒）
 * @param canonicalRequest 规范化请求字符串
 * @return Authorization 头的值
 */
static QString buildTc3Authorization(const QString& secretId,
                                     const QString& secretKey,
                                     const QString& service,
                                     const QString& timestamp,
                                     const QString& canonicalRequest)
{
    const QDateTime dt = QDateTime::fromSecsSinceEpoch(timestamp.toLongLong(), Qt::UTC);
    const QString date = dt.toString("yyyy-MM-dd");

    const QByteArray kDate    = hmacSha256(("TC3" + secretKey).toUtf8(), date.toUtf8());
    const QByteArray kServ    = hmacSha256(kDate, service.toUtf8());
    const QByteArray kSigning = hmacSha256(kServ, "tc3_request");

    const QByteArray hashedCanonical =
        QCryptographicHash::hash(canonicalRequest.toUtf8(), QCryptographicHash::Sha256).toHex();

    const QString credentialScope = QString("%1/%2/tc3_request").arg(date, service);
    const QString stringToSign =
        QString("TC3-HMAC-SHA256\n%1\n%2\n%3")
            .arg(timestamp, credentialScope, QString::fromLatin1(hashedCanonical));

    const QByteArray signature = hmacSha256(kSigning, stringToSign.toUtf8()).toHex();

    return QString("TC3-HMAC-SHA256 Credential=%1/%2, SignedHeaders=content-type;host, Signature=%3")
        .arg(secretId, credentialScope, QString::fromLatin1(signature));
}

/**
 * @brief 腾讯翻译单条文本（使用 TextTranslate 接口）
 * @param text 原文
 * @param from 源语言
 * @param to 目标语言
 * @return 翻译结果，失败返回空
 *
 * 包含自动重试（当遇到 RequestLimitExceeded 时）。
 */
QString TranslationManager::tencentTranslate(const QString& text, const QString& from, const QString& to) {
    if (m_config.tencentSecretId.isEmpty() || m_config.tencentSecretKey.isEmpty()) {
        emit translationError("腾讯翻译API配置不完整");
        return QString();
    }

    const QString action  = "TextTranslate";
    const QString region  = "ap-guangzhou";
    const QString version = "2018-03-21";
    const QString host    = "tmt.tencentcloudapi.com";
    const QString service = "tmt";

    // 请求体
    QJsonObject requestObj;
    requestObj["SourceText"] = text;
    requestObj["Source"]     = from;
    requestObj["Target"]     = to;
    requestObj["ProjectId"]  = 0;
    const QByteArray payload = QJsonDocument(requestObj).toJson(QJsonDocument::Compact);

    int attempt = 0;
    const int maxAttempts = 5;
    QString lastApiErrCode, lastApiErrMsg;

    while (attempt < maxAttempts) {
        rateLimitSleepIfNeeded(TranslationManager::Tencent);

        const QString timestamp = QString::number(QDateTime::currentDateTimeUtc().toSecsSinceEpoch());

        const QString contentType = "application/json; charset=utf-8";
        const QByteArray payloadSha256 = QCryptographicHash::hash(payload, QCryptographicHash::Sha256).toHex();
        const QString canonicalRequest =
            QStringLiteral("POST\n/\n\ncontent-type:%1\nhost:%2\n\ncontent-type;host\n%3")
                .arg(contentType, host, QString::fromLatin1(payloadSha256));

        const QString authorization = buildTc3Authorization(
            m_config.tencentSecretId,
            m_config.tencentSecretKey,
            service,
            timestamp,
            canonicalRequest
            );

        QUrl url(QString("https://%1").arg(host));
        QNetworkRequest request(url);
        request.setHeader(QNetworkRequest::ContentTypeHeader, contentType);
        request.setRawHeader("Host", host.toUtf8());
        request.setRawHeader("Authorization", authorization.toUtf8());
        request.setRawHeader("X-TC-Action", action.toUtf8());
        request.setRawHeader("X-TC-Version", version.toUtf8());
        request.setRawHeader("X-TC-Timestamp", timestamp.toUtf8());
        request.setRawHeader("X-TC-Region", region.toUtf8());
        request.setRawHeader("X-TC-RequestClient", "QT_Custom_1.0");
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
        request.setAttribute(QNetworkRequest::Http2AllowedAttribute, true);
#endif
        request.setRawHeader("Connection", "keep-alive");
        request.setRawHeader("Accept-Encoding", "gzip");

        QEventLoop loop;
        QNetworkReply* reply = m_networkManager->post(request, payload);

        QTimer timer; timer.setSingleShot(true);
        QObject::connect(&timer, &QTimer::timeout, &loop, [&](){ if (reply->isRunning()) reply->abort(); });
        timer.start(m_config.requestTimeoutMs);

        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        loop.exec();

        if (reply->error() != QNetworkReply::NoError) {
            const QString error = QString("腾讯翻译网络错误: %1").arg(reply->errorString());
            reply->deleteLater();
            emit translationError(error);
            return QString();
        }

        const QByteArray response = reply->readAll();
        reply->deleteLater();

        const QJsonDocument doc = QJsonDocument::fromJson(response);
        if (!doc.isObject()) {
            qDebug() << "[tencentTranslate] Bad JSON:" << response;
            emit translationError("腾讯翻译响应解析失败");
            return QString();
        }
        const QJsonObject root = doc.object();
        const QJsonObject resp = root.value("Response").toObject();

        if (resp.contains("Error")) {
            const QJsonObject err = resp.value("Error").toObject();
            const QString code = err.value("Code").toString();
            const QString msg  = err.value("Message").toString();
            qDebug() << "[tencentTranslate] API Error:" << code << msg;

            if (code == "RequestLimitExceeded") {
                int backoffMs = 200 * (1 << attempt) + QRandomGenerator::global()->bounded(80);
                QEventLoop el; QTimer::singleShot(backoffMs, &el, &QEventLoop::quit); el.exec();
                attempt++;
                lastApiErrCode = code; lastApiErrMsg = msg;
                continue;
            }
            emit translationError(QString("腾讯翻译API错误[%1]: %2").arg(code, msg));
            return QString();
        }

        const QString result = resp.value("TargetText").toString();
        if (!result.isEmpty()) {
            emit translationFinished(result);
            return result;
        }

        qDebug() << "[tencentTranslate] Unexpected response, no TargetText:" << response;
        break;
    }

    if (!lastApiErrCode.isEmpty()) {
        emit translationError(QString("腾讯翻译API错误[%1]: %2").arg(lastApiErrCode, lastApiErrMsg));
    } else {
        emit translationError("腾讯翻译返回结果为空");
    }
    return QString();
}

/**
 * @brief 腾讯翻译批量文本（使用 TextTranslateBatch 接口）
 * @param texts 原文列表
 * @param from 源语言
 * @param to 目标语言
 * @param outResults 输出结果列表
 * @return 是否成功
 */
bool TranslationManager::tencentTranslateBatch(const QStringList& texts, const QString& from,
                                               const QString& to, QStringList& outResults) {
    outResults.clear();
    if (texts.isEmpty()) return true;
    if (m_config.tencentSecretId.isEmpty() || m_config.tencentSecretKey.isEmpty()) {
        emit translationError("腾讯翻译API配置不完整");
        return false;
    }

    const QString action  = "TextTranslateBatch";
    const QString region  = "ap-guangzhou";
    const QString version = "2018-03-21";
    const QString host    = "tmt.tencentcloudapi.com";
    const QString service = "tmt";

    QJsonObject reqObj;
    QJsonArray arr;
    for (const auto& t : texts) arr.append(t);
    reqObj["SourceTextList"] = arr;
    reqObj["Source"] = from;
    reqObj["Target"] = to;
    reqObj["ProjectId"] = 0;
    const QByteArray payload = QJsonDocument(reqObj).toJson(QJsonDocument::Compact);

    int attempt = 0, maxAttempts = 5;
    QString lastCode, lastMsg;

    while (attempt < maxAttempts) {
        rateLimitSleepIfNeeded(TranslationManager::Tencent);

        const QString timestamp = QString::number(QDateTime::currentDateTimeUtc().toSecsSinceEpoch());
        const QString contentType = "application/json; charset=utf-8";
        const QByteArray payloadSha256 = QCryptographicHash::hash(payload, QCryptographicHash::Sha256).toHex();
        const QString canonicalRequest =
            QStringLiteral("POST\n/\n\ncontent-type:%1\nhost:%2\n\ncontent-type;host\n%3")
                .arg(contentType, host, QString::fromLatin1(payloadSha256));
        const QString authorization = buildTc3Authorization(
            m_config.tencentSecretId, m_config.tencentSecretKey, service, timestamp, canonicalRequest);

        QUrl url(QString("https://%1").arg(host));
        QNetworkRequest request(url);
        request.setHeader(QNetworkRequest::ContentTypeHeader, contentType);
        request.setRawHeader("Host", host.toUtf8());
        request.setRawHeader("Authorization", authorization.toUtf8());
        request.setRawHeader("X-TC-Action", action.toUtf8());
        request.setRawHeader("X-TC-Version", version.toUtf8());
        request.setRawHeader("X-TC-Timestamp", timestamp.toUtf8());
        request.setRawHeader("X-TC-Region", region.toUtf8());
        request.setRawHeader("X-TC-RequestClient", "QT_Custom_1.0");
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
        request.setAttribute(QNetworkRequest::Http2AllowedAttribute, true);
#endif
        request.setRawHeader("Connection", "keep-alive");
        request.setRawHeader("Accept-Encoding", "gzip");

        QEventLoop loop;
        QNetworkReply* reply = m_networkManager->post(request, payload);
        QTimer timer; timer.setSingleShot(true);
        QObject::connect(&timer, &QTimer::timeout, &loop, [&](){ if (reply->isRunning()) reply->abort(); });
        timer.start(m_config.requestTimeoutMs);
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        loop.exec();

        if (reply->error() != QNetworkReply::NoError) {
            const QString error = QString("腾讯翻译网络错误: %1").arg(reply->errorString());
            reply->deleteLater();
            emit translationError(error);
            return false;
        }

        const QByteArray response = reply->readAll();
        reply->deleteLater();

        const QJsonDocument doc = QJsonDocument::fromJson(response);
        if (!doc.isObject()) {
            qDebug() << "[tencentTranslateBatch] Bad JSON:" << response;
            emit translationError("腾讯翻译响应解析失败");
            return false;
        }
        const QJsonObject resp = doc.object().value("Response").toObject();
        if (resp.contains("Error")) {
            const QJsonObject err = resp.value("Error").toObject();
            const QString code = err.value("Code").toString();
            const QString msg  = err.value("Message").toString();
            qDebug() << "[tencentTranslateBatch] API Error:" << code << msg;

            if (code == "RequestLimitExceeded") {
                int backoffMs = 200 * (1 << attempt) + QRandomGenerator::global()->bounded(80);
                QEventLoop el; QTimer::singleShot(backoffMs, &el, &QEventLoop::quit); el.exec();
                attempt++; lastCode = code; lastMsg = msg; continue;
            }
            emit translationError(QString("腾讯翻译API错误[%1]: %2").arg(code, msg));
            return false;
        }

        const QJsonArray dstArr = resp.value("TargetTextList").toArray();
        outResults.reserve(dstArr.size());
        for (const auto& v : dstArr) outResults << v.toString();
        while (outResults.size() < texts.size()) outResults << QString();
        return true;
    }

    if (!lastCode.isEmpty()) {
        emit translationError(QString("腾讯翻译API错误[%1]: %2").arg(lastCode, lastMsg));
    } else {
        emit translationError("腾讯翻译返回结果为空");
    }
    return false;
}


// ---------- 通用接口 ----------

/**
 * @brief 单句翻译（带缓存）
 * @param text 原文
 * @param fromLang 源语言
 * @param toLang 目标语言
 * @param service 翻译服务
 * @return 翻译结果，失败返回空
 *
 * 使用缓存避免重复翻译相同句子。
 */
QString TranslationManager::translateText(const QString& text,
                                          const QString& fromLang,
                                          const QString& toLang,
                                          Service service) {
    if (service == None) {
        emit translationError("未启用翻译服务");
        return QString();
    }

    QMutexLocker locker(&m_mutex);

    // 缓存命中
    if (m_cache.contains(text)) return m_cache.value(text);

    QString result;
    if (service == Baidu) {
        result = baiduTranslate(text, fromLang, toLang);
    } else if (service == Tencent) {
        result = tencentTranslate(text, fromLang, toLang);
    }

    if (!result.isEmpty()) m_cache.insert(text, result);
    return result;
}

// ---------- SRT 工具 ----------

/**
 * @brief 解析 SRT 字幕文件
 * @param filePath 字幕文件路径
 * @return 解析后的段落列表，每个元素为 (时间行, 文本内容)
 *
 * 注意：时间行格式如 "00:00:01,000 --> 00:00:04,000"
 * 返回值中的 first 是原始时间行，second 是字幕文本。
 */
QList<QPair<QString, QString>> TranslationManager::parseSrtFile(const QString& filePath) {
    QList<QPair<QString, QString>> segments;
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        emit translationError(QString("无法打开字幕文件: %1").arg(file.errorString()));
        return segments;
    }
    QTextStream in(&file);
    in.setEncoding(QStringConverter::Utf8);

    QStringList lines;
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.isEmpty() && !lines.isEmpty()) {
            if (lines.size() >= 3) {
                QString text;
                for (int i = 2; i < lines.size(); i++) {
                    if (!text.isEmpty()) text += "\n";
                    text += lines[i];
                }
                segments.append(qMakePair(lines[1], text));
            }
            lines.clear();
        } else if (!line.isEmpty()) {
            lines.append(line);
        }
    }
    // 处理文件末尾可能没有空行的情况
    if (!lines.isEmpty() && lines.size() >= 3) {
        QString text;
        for (int i = 2; i < lines.size(); i++) {
            if (!text.isEmpty()) text += "\n";
            text += lines[i];
        }
        segments.append(qMakePair(lines[1], text));
    }
    file.close();
    return segments;
}

/**
 * @brief 保存翻译后的字幕文件（SRT 格式）
 * @param filePath 输出路径
 * @param translatedSegments 翻译后的段落列表，每个元素为 (时间行, 翻译后文本)
 * @return 是否保存成功
 */
bool TranslationManager::saveTranslatedSrt(const QString& filePath,
                                           const QList<QPair<QString, QString>>& translatedSegments) {
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        emit translationError(QString("无法保存翻译字幕: %1").arg(file.errorString()));
        return false;
    }
    QTextStream out(&file);
    out.setEncoding(QStringConverter::Utf8);
    for (int i = 0; i < translatedSegments.size(); i++) {
        out << (i + 1) << "\n";
        out << translatedSegments[i].first << "\n";
        out << translatedSegments[i].second << "\n\n";
    }
    file.close();
    return true;
}

/**
 * @brief 将待翻译条目按数量/大小分批
 * @param all 所有唯一待翻译条目
 * @return 批次列表，每批不超过 maxBatchSize 和 maxBatchBytes
 */
QVector<QVector<TranslationManager::Item>> TranslationManager::makeBatches(const QVector<Item>& all) const {
    QVector<QVector<Item>> batches;
    QVector<Item> cur; cur.reserve(m_config.maxBatchSize);
    int curBytes = 0;

    auto textBytes = [](const QString& s){ return s.toUtf8().size() + 1; }; // 加换行符

    for (const auto& it : all) {
        const int b = textBytes(it.text);
        const bool overflow = !cur.isEmpty() &&
                              (cur.size() >= m_config.maxBatchSize || curBytes + b > m_config.maxBatchBytes);
        if (overflow) {
            batches.push_back(cur);
            cur.clear();
            curBytes = 0;
        }
        cur.push_back(it);
        curBytes += b;
    }
    if (!cur.isEmpty()) batches.push_back(cur);
    return batches;
}

/**
 * @brief 翻译整个字幕文件
 * @param inputPath 输入字幕文件路径
 * @param outputPath 输出字幕文件路径
 * @param service 使用的翻译服务
 * @return 是否成功
 *
 * 处理流程：
 * 1. 解析 SRT 文件，提取时间行和原文
 * 2. 对原文去重，缓存已有结果
 * 3. 将未缓存的原文分批翻译
 * 4. 组装结果，保存为 SRT 文件
 * 5. 发出进度和完成信号
 */
bool TranslationManager::translateSubtitleFile(const QString& inputPath,
                                               const QString& outputPath,
                                               Service service) {
    if (service == None) {
        emit translationError("未启用翻译服务");
        return false;
    }
    m_cache.clear();
    if (!QFile::exists(inputPath)) {
        emit translationError(QString("字幕文件不存在: %1").arg(inputPath));
        return false;
    }

    const QList<QPair<QString, QString>> segments = parseSrtFile(inputPath);
    if (segments.isEmpty()) {
        emit translationError("字幕文件为空或格式错误");
        return false;
    }

    // 为每个原文记录其出现的所有位置（用于去重后分发）
    QVector<QString> results(segments.size());
    QHash<QString, QVector<int>> indexMap;
    indexMap.reserve(segments.size());

    for (int i = 0; i < segments.size(); ++i) {
        const QString src = segments[i].second.trimmed();
        if (src.isEmpty()) {
            results[i].clear();
            continue;
        }
        if (m_cache.contains(src)) {
            results[i] = m_cache.value(src);
            continue;
        }
        indexMap[src].push_back(i);
    }

    // 构建唯一原文列表
    QVector<Item> uniq;
    uniq.reserve(indexMap.size());
    for (auto it = indexMap.constBegin(); it != indexMap.constEnd(); ++it) {
        uniq.push_back({ it.value().first(), it.key() });
    }

    // 全部已缓存，直接保存并返回
    if (uniq.isEmpty()) {
        QList<QPair<QString, QString>> translated;
        translated.reserve(segments.size());
        for (int i = 0; i < segments.size(); ++i)
            translated.append(qMakePair(segments[i].first, results[i]));
        if (saveTranslatedSrt(outputPath, translated)) {
            emit subtitleTranslationFinished(outputPath);
            emit progressUpdated(segments.size(), segments.size());
            return true;
        }
        return false;
    }

    // 分批翻译
    const QVector<QVector<Item>> batches = makeBatches(uniq);
    int done = 0, total = segments.size();
    Service currentService = service;

    auto tryFallbackService = [&](Service failed) -> Service {
        QList<Service> fallbacks;
        if (failed == Baidu) fallbacks = {Tencent, Local};
        else if (failed == Tencent) fallbacks = {Baidu, Local};
        else fallbacks = {Baidu, Tencent};

        for (Service svc : fallbacks) {
            if (svc == Baidu && m_config.baiduAppId.isEmpty()) continue;
            if (svc == Tencent && m_config.tencentSecretId.isEmpty()) continue;
            if (svc == Local && m_config.localModelDir.isEmpty()) continue;
            qDebug() << "[TranslationManager] 降级到翻译服务:" << svc;
            emit translationError(tr("翻译服务降级：%1 → %2")
                .arg(failed == Baidu ? "百度" : failed == Tencent ? "腾讯" : "本地")
                .arg(svc == Baidu ? "百度" : svc == Tencent ? "腾讯" : "本地"));
            return svc;
        }
        return None;
    };

    for (const auto& batch : batches) {
        QStringList srcs; srcs.reserve(batch.size());
        for (const auto& it : batch) srcs << it.text;

        QStringList dsts;
        bool ok = false;

        if (currentService == Baidu) {
            ok = baiduTranslateBatch(srcs, "auto", "zh", dsts);
        } else if (currentService == Tencent) {
            ok = tencentTranslateBatch(srcs, "auto", "zh", dsts);
        } else if (currentService == Local) {
            ok = localTranslateBatch(srcs, dsts);
        }

        if (!ok && currentService != None) {
            Service fallback = tryFallbackService(currentService);
            if (fallback != None) {
                currentService = fallback;
                dsts.clear();
                if (currentService == Baidu) {
                    ok = baiduTranslateBatch(srcs, "auto", "zh", dsts);
                } else if (currentService == Tencent) {
                    ok = tencentTranslateBatch(srcs, "auto", "zh", dsts);
                } else if (currentService == Local) {
                    ok = localTranslateBatch(srcs, dsts);
                }
            }
        }

        if (!ok) {
            for (int i = 0; i < batch.size(); ++i) {
                dsts << batch[i].text;
            }
        }

        // 填充结果并更新缓存
        for (int i = 0; i < batch.size(); ++i) {
            const QString& src = batch[i].text;
            const QString dst = (i < dsts.size() && !dsts[i].isEmpty()) ? dsts[i] : src; // 失败时保留原文
            const QVector<int>& positions = indexMap[src];
            for (int pos : positions) {
                results[pos] = dst;
                ++done;
                emit progressUpdated(done, total);
            }
            m_cache.insert(src, dst);
        }

        QCoreApplication::processEvents(); // 保持 UI 响应
    }

    // 组装最终字幕并保存
    QList<QPair<QString, QString>> translatedSegments;
    translatedSegments.reserve(segments.size());
    for (int i = 0; i < segments.size(); ++i)
        translatedSegments.append(qMakePair(segments[i].first, results[i]));

    if (saveTranslatedSrt(outputPath, translatedSegments)) {
        emit subtitleTranslationFinished(outputPath);
        return true;
    }
    return false;
}

// ---------- 本地翻译 ----------

bool TranslationManager::ensureLocalTranslator()
{
    if (m_localTranslator && m_localTranslator->isRunning())
        return true;

    if (!m_localTranslator) {
        m_localTranslator = new LocalTranslator(this);
    }

    QString modelDir = m_config.localModelDir.isEmpty()
                           ? LocalTranslator::defaultModelDir()
                           : m_config.localModelDir;
    QString pythonPath = m_config.localPythonPath.isEmpty()
                             ? LocalTranslator::findPythonPath()
                             : m_config.localPythonPath;

    if (!m_localTranslator->start(modelDir, pythonPath)) {
        return false;
    }

    QEventLoop loop;
    bool success = false;
    QObject::connect(m_localTranslator, &LocalTranslator::started, &loop, [&](){
        success = true;
        loop.quit();
    });
    QObject::connect(m_localTranslator, &LocalTranslator::startFailed, &loop, [&](const QString& err){
        emit translationError(err);
        loop.quit();
    });

    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &loop, [&](){
        emit translationError(tr("本地翻译引擎启动超时"));
        loop.quit();
    });
    timer.start(30000);

    loop.exec();
    return success;
}

bool TranslationManager::localTranslateBatch(const QStringList& texts, QStringList& outResults)
{
    outResults.clear();
    if (texts.isEmpty()) return true;

    if (!ensureLocalTranslator()) {
        return false;
    }

    const int batchSize = 32;
    for (int i = 0; i < texts.size(); i += batchSize) {
        QStringList batch;
        for (int j = i; j < std::min(i + batchSize, (int)texts.size()); ++j)
            batch << texts[j];

        QStringList batchResults;
        QEventLoop loop;
        bool ok = false;

        int reqId = i;

        QObject::connect(m_localTranslator, &LocalTranslator::batchResultReady,
                         &loop, [&](int id, const QStringList& results){
            if (id == reqId) {
                batchResults = results;
                ok = true;
                loop.quit();
            }
        });
        QObject::connect(m_localTranslator, &LocalTranslator::errorOccurred,
                         &loop, [&](const QString& err){
            Q_UNUSED(err)
            ok = false;
            loop.quit();
        });

        m_localTranslator->translateBatch(batch, reqId);

        QTimer timer;
        timer.setSingleShot(true);
        QObject::connect(&timer, &QTimer::timeout, &loop, [&](){
            ok = false;
            loop.quit();
        });
        timer.start(60000);

        loop.exec();

        QObject::disconnect(m_localTranslator, nullptr, &loop, nullptr);

        if (!ok) {
            emit translationError(tr("本地翻译失败"));
            return false;
        }

        outResults << batchResults;
    }

    return true;
}

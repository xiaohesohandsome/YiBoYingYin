#include "whispersubtitle.h"
#include <QFileInfo>
#include <QDir>

/**
 * @brief 构造函数
 * @param parent 父对象
 */
WhisperSubtitle::WhisperSubtitle(QObject *parent) : QObject(parent)
{
    // FFmpeg 全局初始化（若需要）
    static bool ffmpegInitialized = false;
    if (!ffmpegInitialized) {
        ffmpegInitialized = true;
    }
}

/**
 * @brief 析构函数：释放 whisper 上下文
 */
WhisperSubtitle::~WhisperSubtitle()
{
    if (m_context) {
        whisper_free(m_context);
        m_context = nullptr;
    }
}

/**
 * @brief 加载 Whisper 模型
 * @param modelPath 模型文件路径
 * @param useGpu 是否使用 GPU
 * @param gpuDevice GPU 设备号
 * @return 是否加载成功
 */
bool WhisperSubtitle::loadModel(const QString &modelPath, bool useGpu, int gpuDevice)
{
    m_lastError.clear();

    if (!QFile::exists(modelPath)) {
        m_lastError = QString("模型文件不存在: %1").arg(modelPath);
        qWarning() << "✗" << m_lastError;
        return false;
    }

    qDebug() << "正在加载Whisper模型:" << modelPath;

    if (m_context) {
        whisper_free(m_context);
        m_context = nullptr;
    }

    whisper_context_params params = whisper_context_default_params();
    params.use_gpu    = useGpu;
    params.gpu_device = gpuDevice;

    m_context = whisper_init_from_file_with_params(modelPath.toUtf8().constData(), params);

    qDebug().noquote() << "[whisper] system info:"
                       << whisper_print_system_info();
    qDebug() << "[whisper] params.use_gpu =" << useGpu << " gpuDevice =" << gpuDevice;

    if (!m_context) {
        m_lastError = "Whisper模型加载失败";
        qWarning() << "✗" << m_lastError;
        return false;
    }

    qDebug() << "✓ Whisper模型加载成功";
    qDebug() << "  模型类型:" << (whisper_is_multilingual(m_context) ? "多语言" : "单语言");

    return true;
}

/**
 * @brief 生成视频字幕
 * @param videoPath 视频文件路径
 * @param outputSrtPath 输出 SRT 文件路径
 * @param language 语言代码（"auto", "zh", "en" 等）
 * @param translate 是否翻译为中文（whisper 的 translate 选项）
 * @return 是否成功
 *
 * 步骤：
 * 1. 提取音频为临时 WAV
 * 2. 读取音频数据为 PCM
 * 3. 调用 whisper 转录
 * 4. 保存为 SRT 格式
 */
bool WhisperSubtitle::generateSubtitle(const QString &videoPath,
                                       const QString &outputSrtPath,
                                       const QString &language,
                                       bool translate)
{
    m_lastError.clear();

    if (!QFile::exists(videoPath)) {
        m_lastError = QString("视频文件不存在: %1").arg(videoPath);
        return false;
    }

    qDebug() << "开始生成字幕...";
    qDebug() << "视频文件:" << videoPath;
    qDebug() << "输出路径:" << outputSrtPath;
    qDebug() << "语言设置:" << language << (translate ? "(翻译)" : "(不翻译)");

    QString tempAudioPath;
    if (!extractAudioFromVideo(videoPath, tempAudioPath)) {
        return false;
    }

    qDebug() << "正在读取音频数据...";
    std::vector<float> pcmf32 = readAudioFile(tempAudioPath);

    QFile::remove(tempAudioPath);

    if (pcmf32.empty()) {
        m_lastError = "音频数据读取失败";
        return false;
    }

    qDebug() << "✓ 音频读取成功，时长:" << (pcmf32.size() / 16000.0) << "秒";

    qDebug() << "正在转录音频...";
    QString transcription = transcribePCM(pcmf32, language, translate);

    if (transcription.isEmpty()) {
        m_lastError = "音频转录失败";
        return false;
    }

    qDebug() << "✓ 音频转录完成";

    qDebug() << "正在生成SRT字幕文件...";
    if (!saveTranscriptionAsSRT(transcription, outputSrtPath)) {
        return false;
    }

    qDebug() << "✓ 字幕文件生成成功:" << outputSrtPath;
    return true;
}

bool WhisperSubtitle::generateSubtitleFromAudio(const QString &audioPath,
                                               const QString &outputSrtPath,
                                               const QString &language,
                                               bool translate)
{
    m_lastError.clear();

    if (!QFile::exists(audioPath)) {
        m_lastError = QString("音频文件不存在: %1").arg(audioPath);
        return false;
    }

    qDebug() << "从音频文件生成字幕...";
    qDebug() << "音频文件:" << audioPath;
    qDebug() << "输出路径:" << outputSrtPath;

    qDebug() << "正在读取音频数据...";
    std::vector<float> pcmf32 = readAudioFile(audioPath);

    if (pcmf32.empty()) {
        m_lastError = "音频数据读取失败";
        return false;
    }

    qDebug() << "✓ 音频读取成功，时长:" << (pcmf32.size() / 16000.0) << "秒";

    qDebug() << "正在转录音频...";
    QString transcription = transcribePCM(pcmf32, language, translate);

    if (transcription.isEmpty()) {
        m_lastError = "音频转录失败";
        return false;
    }

    qDebug() << "✓ 音频转录完成";

    qDebug() << "正在生成SRT字幕文件...";
    if (!saveTranscriptionAsSRT(transcription, outputSrtPath)) {
        return false;
    }

    qDebug() << "✓ 字幕文件生成成功:" << outputSrtPath;
    return true;
}

/**
 * @brief 从视频中提取音频为 WAV 格式
 * @param videoPath 视频路径
 * @param audioPath 输出临时音频路径
 * @return 是否成功
 */
bool WhisperSubtitle::extractAudioFromVideo(const QString &videoPath, QString &audioPath)
{
    QFileInfo videoInfo(videoPath);
    QString tempDir = QDir::tempPath();
    audioPath = tempDir + "/" + videoInfo.baseName() + "_temp.wav";

    qDebug() << "提取视频音频到:" << audioPath;

    QStringList ffmpegArgs;
    ffmpegArgs << "-i" << videoPath
               << "-vn"
               << "-ar" << "16000"
               << "-ac" << "1"
               << "-f" << "wav"
               << "-y"
               << audioPath;

    QProcess ffmpegProcess;
    ffmpegProcess.start("ffmpeg", ffmpegArgs);

    if (!ffmpegProcess.waitForFinished(120000)) {
        m_lastError = "音频提取超时";
        ffmpegProcess.kill();
        return false;
    }

    if (ffmpegProcess.exitCode() != 0) {
        m_lastError = QString("音频提取失败: %1").arg(
            QString::fromUtf8(ffmpegProcess.readAllStandardError()));
        return false;
    }

    if (!QFile::exists(audioPath)) {
        m_lastError = "临时音频文件未生成";
        return false;
    }

    qDebug() << "✓ 音频提取成功";
    return true;
}

/**
 * @brief 读取音频文件为 16kHz 单声道 PCM 浮点数组
 * @param audioPath 音频文件路径（WAV 格式）
 * @return PCM 浮点数组，空表示失败
 *
 * 使用 ffmpeg 将输入音频转换为原始 PCM（s16le），然后转换为 float。
 */
std::vector<float> WhisperSubtitle::readAudioFile(const QString &audioPath)
{
    std::vector<float> pcmf32;
    m_lastError.clear();

    QString tempPcmPath = QDir::tempPath() + "/whisper_temp.pcm";

    QStringList ffmpegArgs;
    ffmpegArgs << "-i" << audioPath
               << "-ar" << "16000"
               << "-ac" << "1"
               << "-f" << "s16le"
               << "-y"
               << tempPcmPath;

    QProcess ffmpegProcess;
    ffmpegProcess.start("ffmpeg", ffmpegArgs);

    if (!ffmpegProcess.waitForFinished(30000)) {
        m_lastError = "音频转换超时";
        return pcmf32;
    }

    if (ffmpegProcess.exitCode() != 0) {
        m_lastError = QString("音频转换失败，退出码: %1").arg(ffmpegProcess.exitCode());
        return pcmf32;
    }

    QFile pcmFile(tempPcmPath);
    if (!pcmFile.open(QIODevice::ReadOnly)) {
        m_lastError = "无法打开PCM文件";
        return pcmf32;
    }

    QByteArray pcmData = pcmFile.readAll();
    pcmFile.close();
    QFile::remove(tempPcmPath);

    if (pcmData.isEmpty()) {
        m_lastError = "PCM文件为空";
        return pcmf32;
    }

    int sampleCount = pcmData.size() / 2;
    pcmf32.resize(sampleCount);

    const int16_t* pcm16 = reinterpret_cast<const int16_t*>(pcmData.constData());
    for (int i = 0; i < sampleCount; i++) {
        pcmf32[i] = pcm16[i] / 32768.0f;
    }

    qDebug() << "音频采样点数:" << sampleCount;
    return pcmf32;
}

/**
 * @brief 转录 PCM 音频数据
 * @param pcmf32 PCM 浮点数组
 * @param language 语言
 * @param translate 是否翻译
 * @return 转录文本（含时间戳）
 */
QString WhisperSubtitle::transcribePCM(const std::vector<float> &pcmf32,
                                       const QString &language,
                                       bool translate)
{
    if (!m_context) {
        m_lastError = "Whisper模型未加载";
        return "";
    }

    if (pcmf32.empty()) {
        m_lastError = "音频数据为空";
        return "";
    }

    whisper_full_params params = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);

    if (language == "auto") {
        params.language = nullptr;
    } else {
        params.language = language.toUtf8().constData();
    }

    params.translate = translate;
    params.no_context = true;
    params.single_segment = false;
    params.print_progress = false;
    params.print_realtime = false;
    params.print_timestamps = true;

    // 支持取消：设置回调检查取消标志
    // whisper.cpp 本身不支持中断，但我们可以不实现；实际可使用 set_cancel_callback

    int ret = whisper_full(m_context, params, pcmf32.data(), pcmf32.size());

    if (ret != 0) {
        m_lastError = QString("转录失败，错误码: %1").arg(ret);
        return "";
    }

    int langId = whisper_full_lang_id(m_context);
    if (langId >= 0) {
        m_detectedLanguage = QString::fromUtf8(whisper_lang_str(langId));
    } else {
        m_detectedLanguage = language == "auto" ? "" : language;
    }

    QString result;
    const int n_segments = whisper_full_n_segments(m_context);

    for (int i = 0; i < n_segments; i++) {
        const char *text = whisper_full_get_segment_text(m_context, i);
        int64_t t0 = whisper_full_get_segment_t0(m_context, i) * 10; // 10ms -> ms
        int64_t t1 = whisper_full_get_segment_t1(m_context, i) * 10;

        int hours0 = t0 / 3600000;
        int minutes0 = (t0 % 3600000) / 60000;
        int seconds0 = (t0 % 60000) / 1000;
        int millis0 = t0 % 1000;

        int hours1 = t1 / 3600000;
        int minutes1 = (t1 % 3600000) / 60000;
        int seconds1 = (t1 % 60000) / 1000;
        int millis1 = t1 % 1000;

        QString segment = QString("[%1:%2:%3.%4 --> %5:%6:%7.%8] %9\n")
                              .arg(hours0, 2, 10, QChar('0'))
                              .arg(minutes0, 2, 10, QChar('0'))
                              .arg(seconds0, 2, 10, QChar('0'))
                              .arg(millis0, 3, 10, QChar('0'))
                              .arg(hours1, 2, 10, QChar('0'))
                              .arg(minutes1, 2, 10, QChar('0'))
                              .arg(seconds1, 2, 10, QChar('0'))
                              .arg(millis1, 3, 10, QChar('0'))
                              .arg(QString::fromUtf8(text).trimmed());

        result += segment;
    }

    qDebug() << "转录完成，共" << n_segments << "个片段";
    return result;
}

/**
 * @brief 将转录文本保存为 SRT 格式
 * @param transcription 转录文本（含时间戳行）
 * @param outputPath 输出 SRT 文件路径
 * @return 是否成功
 */
bool WhisperSubtitle::saveTranscriptionAsSRT(const QString &transcription, const QString &outputPath)
{
    m_lastError.clear();

    if (transcription.isEmpty()) {
        m_lastError = "转录结果为空";
        return false;
    }

    QFile srtFile(outputPath);
    if (!srtFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        m_lastError = QString("无法创建SRT文件: %1").arg(srtFile.errorString());
        return false;
    }

    QTextStream srtStream(&srtFile);
    QStringList segments = transcription.split('\n', Qt::SkipEmptyParts);
    int srtIndex = 1;

    foreach (const QString &segment, segments) {
        if (!segment.startsWith('[')) continue;

        QString content = segment.mid(1);
        int endBracket = content.indexOf(']');
        if (endBracket == -1) continue;

        QString timeStr = content.left(endBracket).trimmed();
        QString text = content.mid(endBracket + 1).trimmed();

        if (text.isEmpty()) continue;

        // SRT 时间格式要求将 '.' 替换为 ','
        QString srtTime = timeStr.replace('.', ',');

        srtStream << srtIndex << "\n";
        srtStream << srtTime << "\n";
        srtStream << text << "\n\n";

        srtIndex++;
    }

    srtFile.close();

    if (srtIndex == 1) {
        m_lastError = "未解析到有效字幕片段";
        QFile::remove(outputPath);
        return false;
    }

    return true;
}

/**
 * @brief 直接转录音频文件（用于测试）
 * @param audioPath 音频文件路径
 * @param language 语言
 * @return 转录文本
 */
QString WhisperSubtitle::transcribeAudio(const QString &audioPath, const QString &language)
{
    std::vector<float> pcmf32 = readAudioFile(audioPath);
    if (pcmf32.empty()) {
        return "";
    }
    return transcribePCM(pcmf32, language, false);
}

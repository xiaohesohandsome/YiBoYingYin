#include "subtitlejob.h"
#include <QDir>
#include <QFileInfo>
#include <QCoreApplication>
#include <thread>

/**
 * @brief 构造函数
 * @param parentForDialogs 用于显示进度对话框的父窗口
 * @param parent QObject父对象
 */
SubtitleJob::SubtitleJob(QWidget* parentForDialogs, QObject* parent)
  : QObject(parent), parentForDialogs_(parentForDialogs) {}

/**
 * @brief 析构函数：取消正在运行的子进程
 */
SubtitleJob::~SubtitleJob() {
  cancel();
}

/**
 * @brief 启动字幕生成任务
 * @param mediaPath 媒体文件路径
 * @param whisperExe whisper可执行文件路径
 * @param modelPath 模型文件路径
 *
 * 步骤：
 * 1. 创建临时目录
 * 2. 显示进度对话框
 * 3. 调用 startFfmpeg() 开始提取音频
 */
void SubtitleJob::start(const QString& mediaPath,
                        const QString& whisperExe,
                        const QString& modelPath) {
  mediaPath_  = mediaPath;
  whisperExe_ = whisperExe;
  modelPath_  = modelPath;

  tmpDir_ = std::make_unique<QTemporaryDir>();
  pcmPath_ = tmpDir_->path() + "/audio_16k_mono.s16";
  outSrtPath_ = tmpDir_->path() + "/out";   // 作为输出前缀

  // 非模态进度框
  progress_ = std::make_unique<QProgressDialog>(tr("正在生成字幕…"), tr("取消"), 0, 0, parentForDialogs_);
  progress_->setWindowModality(Qt::NonModal);
  progress_->setMinimumDuration(0);
  progress_->setAutoClose(false);
  QObject::connect(progress_.get(), &QProgressDialog::canceled, this, &SubtitleJob::cancel);

  startFfmpeg();
}

/**
 * @brief 取消任务（终止子进程）
 */
void SubtitleJob::cancel() {
  if (whProc_ && whProc_->state() != QProcess::NotRunning) {
    whProc_->kill();
  }
  if (ffProc_ && ffProc_->state() != QProcess::NotRunning) {
    ffProc_->kill();
  }
  if (progress_) progress_->reset();
  emit canceled();
}

/**
 * @brief 启动 FFmpeg 提取音频（16kHz 单声道 PCM）
 */
void SubtitleJob::startFfmpeg() {
  if (ffProc_) { ffProc_->deleteLater(); ffProc_ = nullptr; }

  ffProc_ = new QProcess(this);
  ffProc_->setProcessChannelMode(QProcess::MergedChannels);
  QObject::connect(ffProc_, &QProcess::finished, this, &SubtitleJob::onAudioDone);
  QObject::connect(ffProc_, &QProcess::errorOccurred, this, &SubtitleJob::onAnyError);

  QStringList args{ "-y", "-i", mediaPath_,
                    "-vn", "-ac", "1", "-ar", "16000",
                    "-f", "s16le", pcmPath_ };

#ifdef Q_OS_UNIX
  ffProc_->setProgram("nice");
  QStringList full{"-n","10","ffmpeg"};
  full << args;
  ffProc_->setArguments(full);
#else
  ffProc_->setProgram("ffmpeg");
  ffProc_->setArguments(args);
#endif
  ffProc_->start();
}

/**
 * @brief 音频提取完成回调
 * @param code 退出码
 * @param st 退出状态
 */
void SubtitleJob::onAudioDone(int code, QProcess::ExitStatus st) {
  if (st != QProcess::NormalExit || code != 0) {
    QString err = ffProc_ ? QString::fromLocal8Bit(ffProc_->readAllStandardError())
                          : tr("未知错误");
    if (progress_) progress_->reset();
    emit error(tr("音频抽取失败：%1").arg(err));
    return;
  }
  startWhisper();
}

/**
 * @brief 启动 whisper 进行转录
 */
void SubtitleJob::startWhisper() {
  if (whProc_) { whProc_->deleteLater(); whProc_ = nullptr; }

  whProc_ = new QProcess(this);
  whProc_->setProcessChannelMode(QProcess::MergedChannels);
  QObject::connect(whProc_, &QProcess::finished, this, &SubtitleJob::onWhisperDone);
  QObject::connect(whProc_, &QProcess::errorOccurred, this, &SubtitleJob::onAnyError);

  int threads = threadHint_ > 0 ? threadHint_
                                : std::max(1, int(std::thread::hardware_concurrency() / 2));

  QStringList args{ "-m", modelPath_,
                    "-f", pcmPath_,
                    "-osrt",
                    "-of", outSrtPath_,
                    "-t", QString::number(threads) };

  if (!extraWhisperArgs_.isEmpty())
    args << extraWhisperArgs_;

#ifdef Q_OS_UNIX
  whProc_->setProgram("nice");
  QStringList full{"-n","10", whisperExe_};
  full << args;
  whProc_->setArguments(full);
#else
  whProc_->setProgram(whisperExe_);
  whProc_->setArguments(args);
#endif

  whProc_->start();
}

/**
 * @brief whisper 完成回调
 * @param code 退出码
 * @param st 退出状态
 */
void SubtitleJob::onWhisperDone(int code, QProcess::ExitStatus st) {
  if (progress_) progress_->reset();
  if (st != QProcess::NormalExit || code != 0) {
    QString err = whProc_ ? QString::fromLocal8Bit(whProc_->readAllStandardError())
                          : tr("未知错误");
    emit error(tr("字幕生成失败：%1").arg(err));
    return;
  }

  // 查找生成的 SRT 文件
  QString srt = outSrtPath_ + ".srt";
  if (!QFile::exists(srt)) {
    QDir d(tmpDir_->path());
    QStringList lst = d.entryList(QStringList() << "*.srt", QDir::Files);
    if (!lst.isEmpty())
      srt = d.absoluteFilePath(lst.first());
  }
  if (!QFile::exists(srt)) {
    emit error(tr("未找到生成的字幕文件"));
    return;
  }
  emit finished(srt);
}

/**
 * @brief 子进程错误回调
 */
void SubtitleJob::onAnyError(QProcess::ProcessError) {
  if (progress_) progress_->reset();
  QString who = (sender() == whProc_) ? tr("whisper进程") : tr("ffmpeg进程");
  emit error(tr("%1出现错误").arg(who));
}

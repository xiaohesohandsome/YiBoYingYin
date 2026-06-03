#include "videowidget.h"
#include "subtitleconverter.h"
#include <QPainter>
#include <QContextMenuEvent>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <QFileDialog>
#include <QMessageBox>
#include <QDateTime>
#include <QTimer>
#include <QActionGroup>

/**
 * @brief 构造函数
 * @param parent 父窗口
 *
 * 初始化右键菜单、字幕定时器，并连接相关信号。
 */
VideoWidget::VideoWidget(QWidget *parent) : QWidget(parent) {
    setContextMenuPolicy(Qt::CustomContextMenu);

    // 创建字幕定时器（25fps）
    _subtitleTimer = new QTimer(this);
    _subtitleTimer->setInterval(40);
    connect(_subtitleTimer, &QTimer::timeout, this, &VideoWidget::updateSubtitleTime);

    // 创建右键菜单
    _contextMenu = new QMenu(this);

    // 字幕开关动作
    _subtitleOnAction = new QAction("开启字幕", this);
    _subtitleOffAction = new QAction("关闭字幕", this);
    _subtitleZhAction = new QAction("开启中文字幕", this);

    // 设为单选
    auto subtitleGroup = new QActionGroup(this);
    subtitleGroup->setExclusive(true);
    _subtitleOnAction->setCheckable(true);
    _subtitleZhAction->setCheckable(true);
    _subtitleOffAction->setCheckable(true);
    _subtitleOffAction->setChecked(true); // 默认关闭

    _subtitleOnAction->setActionGroup(subtitleGroup);
    _subtitleZhAction->setActionGroup(subtitleGroup);
    _subtitleOffAction->setActionGroup(subtitleGroup);

    connect(_subtitleOnAction, &QAction::triggered, this, [this](){ setSubtitleMode(SubtitleMode::Original); });
    connect(_subtitleZhAction, &QAction::triggered, this, [this](){ setSubtitleMode(SubtitleMode::Chinese); });
    connect(_subtitleOffAction, &QAction::triggered, this, [this](){ setSubtitleMode(SubtitleMode::Off); });

    _contextMenu->addAction(_subtitleOnAction);
    _contextMenu->addAction(_subtitleZhAction);
    _contextMenu->addAction(_subtitleOffAction);
    _contextMenu->addSeparator();

    connect(this, &VideoWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        _contextMenu->exec(mapToGlobal(pos));
    });
}

/**
 * @brief 析构函数
 */
VideoWidget::~VideoWidget() {
    freeImage();
    delete _contextMenu;
    delete _subtitleTimer;
}

/**
 * @brief 设置字幕模式
 * @param mode 模式：关闭、原字幕、中文字幕
 *
 * 根据模式尝试加载对应的字幕文件，失败则回退到关闭状态，并弹出提示。
 */
void VideoWidget::setSubtitleMode(SubtitleMode mode) {
    if (_mode == mode) return;
    _mode = mode;

    switch (mode) {
    case SubtitleMode::Off:
        _subtitleEnabled = false;
        _preferChinese   = false;
        _subtitleTimer->stop();
        resetSubtitleData();
        update();
        break;

    case SubtitleMode::Original:
        _subtitleEnabled = true;
        _preferChinese   = false;

        // 尝试加载字幕
        {
            QString path;
            if (!_currentSubtitlePath.isEmpty() && QFile::exists(_currentSubtitlePath)) {
                path = _currentSubtitlePath;
            } else if (!_currentVideoPath.isEmpty()) {
                path = findMatchingSubtitle(_currentVideoPath);
            }

            if (path.isEmpty() || !tryLoadSubtitle(path)) {
                QMessageBox msg(this);
                msg.setWindowTitle(tr("字幕"));
                msg.setText(tr("未找到匹配的字幕文件。\n\n请使用一键生成/翻译字幕，或将字幕与视频同名放在同一目录。"));
                msg.setIcon(QMessageBox::Warning);
                msg.exec();

                _subtitleOffAction->setChecked(true);
                setSubtitleMode(SubtitleMode::Off);
                return;
            }
        }

        if (_player && _player->getState() == VideoPlayer::Playing)
            _subtitleTimer->start();
        update();
        break;

    case SubtitleMode::Chinese:
        _subtitleEnabled = true;
        _preferChinese   = true;

        {
            QString path = findChineseSubtitle(_currentVideoPath);
            if (path.isEmpty() || !tryLoadSubtitle(path)) {
                QMessageBox msg(this);
                msg.setWindowTitle(tr("中文字幕"));
                msg.setText(tr("未找到匹配的中文字幕文件。\n\n请使用生成中文字幕功能，或将 xxx.zh.srt 放在同目录。"));
                msg.setIcon(QMessageBox::Warning);
                msg.exec();

                _subtitleOffAction->setChecked(true);
                setSubtitleMode(SubtitleMode::Off);
                return;
            }
        }

        if (_player && _player->getState() == VideoPlayer::Playing)
            _subtitleTimer->start();
        update();
        break;
    }
}

/**
 * @brief 重置字幕数据（清空解析结果和当前路径）
 */
void VideoWidget::resetSubtitleData() {
    _subtitleEntries.clear();
    _currentSubtitlePath.clear();
}

/**
 * @brief 清空字幕并停止定时器
 */
void VideoWidget::clearSubtitle() {
    _subtitleTimer->stop();
    resetSubtitleData();
    update();
}

/**
 * @brief 设置关联的播放器
 */
void VideoWidget::setVideoPlayer(VideoPlayer *player) {
    _player = player;
}

/**
 * @brief 设置当前视频文件路径，并尝试加载对应字幕
 * @param videoPath 视频路径
 */
void VideoWidget::setCurrentVideoFile(const QString &videoPath) {
    _currentVideoPath = videoPath;
    resetSubtitleData();

    QString subtitlePath;
    if (_preferChinese) {
        subtitlePath = findChineseSubtitle(videoPath);
        if (subtitlePath.isEmpty()) {
            subtitlePath = findMatchingSubtitle(videoPath);
        }
    } else {
        subtitlePath = findMatchingSubtitle(videoPath);
    }

    if (!subtitlePath.isEmpty()) {
        _currentSubtitlePath = subtitlePath;
        qDebug() << "找到匹配的字幕文件:" << subtitlePath;
    } else {
        qDebug() << "未找到匹配的字幕文件";
    }

    // 根据当前模式重新尝试加载
    if (_mode == SubtitleMode::Original) {
        setSubtitleMode(SubtitleMode::Original);
    } else if (_mode == SubtitleMode::Chinese) {
        setSubtitleMode(SubtitleMode::Chinese);
    }
}

/**
 * @brief 播放器状态变化时的槽函数
 * @param player 播放器
 *
 * 根据状态管理字幕定时器。
 */
void VideoWidget::onPlayerStateChanged(VideoPlayer *player) {
    if (player->getState() == VideoPlayer::Stopped) {
        freeImage();
        _subtitleTimer->stop();
        update();
    } else if (player->getState() == VideoPlayer::Playing) {
        if (_subtitleEnabled && !_subtitleEntries.isEmpty()) {
            _subtitleTimer->start();
        }
    } else if (player->getState() == VideoPlayer::Paused) {
        _subtitleTimer->stop();
    }
}

/**
 * @brief 视频帧解码完成槽函数
 * @param player 播放器
 * @param data 图像数据（需手动释放）
 * @param spec 图像规格
 *
 * 将传入的图像数据转换为 QImage 并存储，计算显示区域后触发重绘。
 */
void VideoWidget::onPlayerFrameDecoded(VideoPlayer *player, uint8_t *data, VideoPlayer::VideoSwsSpec &spec) {
    if (player->getState() == VideoPlayer::Stopped) return;

    freeImage();

    if (data != nullptr) {
        _image = new QImage((uchar *)data, spec.width, spec.height, QImage::Format_RGB888);

        // 计算显示区域（保持宽高比，居中）
        int w = width();
        int h = height();
        int dx = 0, dy = 0;
        int dw = spec.width;
        int dh = spec.height;

        if (dw > w || dh > h) {
            if (dw * h > w * dh) { // 视频宽高比 > 播放器宽高比
                dh = w * dh / dw;
                dw = w;
            } else {
                dw = h * dw / dh;
                dh = h;
            }
        }

        dx = (w - dw) >> 1;
        dy = (h - dh) >> 1;
        _rect = QRect(dx, dy, dw, dh);
    }

    update();
}

/**
 * @brief 绘制事件
 */
void VideoWidget::paintEvent(QPaintEvent *event) {
    QPainter painter(this);
    painter.fillRect(rect(), Qt::black); // 背景黑色

    if (_image) {
        painter.drawImage(_rect, *_image);
    }

    if (_subtitleEnabled && !_subtitleEntries.isEmpty()) {
        drawSubtitle(painter);
    }
}

/**
 * @brief 字幕定时器超时槽函数，触发重绘更新字幕
 */
void VideoWidget::updateSubtitleTime() {
    if (_player && _subtitleEnabled && !_subtitleEntries.isEmpty()) {
        update();
    }
}

/**
 * @brief 绘制字幕
 * @param painter QPainter
 *
 * 根据当前播放时间获取字幕文本，在底部居中绘制，带半透明背景。
 */
void VideoWidget::drawSubtitle(QPainter &painter) {
    if (!_player) return;

    qint64 currentTimeMs = _player->getCurrentTimeMs();
    QString subtitleText = getSubtitleForTime(currentTimeMs);
    if (subtitleText.isEmpty()) return;

    painter.setPen(Qt::white);
    painter.setBrush(QColor(0, 0, 0, 180)); // 半透明黑色背景
    QFont font = painter.font();
    font.setPointSize(16);
    font.setBold(true);
    painter.setFont(font);

    QRect textRect = painter.boundingRect(QRect(), Qt::AlignCenter, subtitleText);
    int padding = 10;
    int x = (width() - textRect.width()) / 2;
    int y = height() - textRect.height() - padding - 30; // 留出控制栏空间

    QRect bgRect(x - padding, y - padding,
                 textRect.width() + 2 * padding,
                 textRect.height() + 2 * padding);
    painter.fillRect(bgRect, QColor(0, 0, 0, 180));
    painter.drawText(x, y + textRect.height() - painter.fontMetrics().descent(), subtitleText);
}

/**
 * @brief 释放当前图像资源
 */
void VideoWidget::freeImage() {
    if (_image) {
        av_free(_image->bits()); // 释放由 av_malloc 分配的内存
        delete _image;
        _image = nullptr;
    }
}

/**
 * @brief 查找与视频同名的字幕文件
 * @param videoPath 视频路径
 * @return 找到的字幕路径，否则空
 *
 * 遍历常见字幕扩展名，返回第一个存在的文件。
 */
QString VideoWidget::findMatchingSubtitle(const QString &videoPath) {
    if (videoPath.isEmpty()) return QString();

    QFileInfo videoInfo(videoPath);
    QString videoDir = videoInfo.absolutePath();
    QString baseName = videoInfo.completeBaseName();

    QStringList subtitleExtensions = {".srt", ".vtt", ".ass", ".ssa", ".sub"};
    for (const QString &ext : subtitleExtensions) {
        QString subtitlePath = videoDir + "/" + baseName + ext;
        if (QFile::exists(subtitlePath)) {
            return subtitlePath;
        }
    }

    return QString();
}

/**
 * @brief 查找中文字幕（优先 xxx.zh.srt）
 * @param videoPath 视频路径
 * @return 找到的中文字幕路径，否则空
 */
QString VideoWidget::findChineseSubtitle(const QString &videoPath) {
    if (videoPath.isEmpty()) return QString();

    QFileInfo videoInfo(videoPath);
    const QString videoDir = videoInfo.absolutePath();
    const QString baseName = videoInfo.completeBaseName();

    const QString zhSrt = videoDir + "/" + baseName + ".zh.srt";
    if (QFile::exists(zhSrt)) return zhSrt;

    const QString zhVtt = videoDir + "/" + baseName + ".zh.vtt";
    if (QFile::exists(zhVtt)) return zhVtt;

    const QStringList zhAliases = {".chs.srt", ".cht.srt", ".cn.srt", ".zh-cn.srt", ".zh-tw.srt",
                                   ".chs.vtt", ".cht.vtt", ".cn.vtt", ".zh-cn.vtt", ".zh-tw.vtt"};
    for (const QString &alias : zhAliases) {
        const QString p = videoDir + "/" + baseName + alias;
        if (QFile::exists(p)) return p;
    }

    return QString();
}

/**
 * @brief 尝试加载字幕文件
 * @param subtitlePath 字幕路径
 * @return 是否成功
 */
bool VideoWidget::tryLoadSubtitle(const QString &subtitlePath) {
    if (subtitlePath.isEmpty() || !QFile::exists(subtitlePath)) {
        return false;
    }

    _currentSubtitlePath = subtitlePath;
    parseSubtitleFile(subtitlePath);
    if (_subtitleEnabled && _player && _player->getState() == VideoPlayer::Playing) {
        _subtitleTimer->start();
    }
    update();
    return true;
}

/**
 * @brief 启用或禁用字幕（兼容旧接口）
 */
void VideoWidget::enableSubtitle(bool enable) {
    setSubtitleMode(enable ? (_preferChinese ? SubtitleMode::Chinese : SubtitleMode::Original)
                           : SubtitleMode::Off);
}

/**
 * @brief 解析 SRT 字幕文件
 * @param filePath 文件路径
 *
 * 将 SRT 文件解析为时间戳与文本的列表，按时间排序。
 */
void VideoWidget::parseSubtitleFile(const QString &filePath) {
    _subtitleEntries.clear();

    QString ext = QFileInfo(filePath).suffix().toLower();

    if (ext == "vtt" || ext == "ass" || ext == "ssa") {
        QList<SubtitleSegment> segments = SubtitleConverter::parseFile(filePath);
        for (const auto& seg : segments) {
            if (!seg.text.isEmpty() && seg.endMs > seg.startMs) {
                _subtitleEntries.append(SubtitleEntry(seg.index, seg.startMs, seg.endMs, seg.text));
            }
        }
    } else {
        QFile file(filePath);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QMessageBox::warning(this, "错误", "无法打开字幕文件: " + file.errorString());
            return;
        }

        QTextStream stream(&file);
        QString content = stream.readAll();
        file.close();

        QStringList blocks = content.split("\n\n", Qt::SkipEmptyParts);

        for (const QString &block : blocks) {
            QStringList lines = block.split("\n");
            if (lines.size() < 3) continue;

            QString timeLine = lines[1];
            QStringList timeParts = timeLine.split(" --> ");
            if (timeParts.size() != 2) continue;

            QString startTimeStr = timeParts[0].trimmed().replace(',', '.');
            QString endTimeStr = timeParts[1].trimmed().replace(',', '.');

            qint64 startMs = parseTimeStringToMs(startTimeStr);
            qint64 endMs = parseTimeStringToMs(endTimeStr);

            QString subtitleText;
            for (int i = 2; i < lines.size(); i++) {
                if (!subtitleText.isEmpty()) subtitleText += "\n";
                subtitleText += lines[i].trimmed();
            }

            if (!subtitleText.isEmpty() && endMs > startMs) {
                _subtitleEntries.append(SubtitleEntry(startMs, endMs, subtitleText));
            }
        }
    }

    std::sort(_subtitleEntries.begin(), _subtitleEntries.end(),
              [](const SubtitleEntry &a, const SubtitleEntry &b) {
                  return a.startTimeMs < b.startTimeMs;
              });

    qDebug() << "字幕加载完成，共" << _subtitleEntries.size() << "条字幕";
}

qint64 VideoWidget::parseTimeStringToMs(const QString &timeStr) {
    QStringList parts = timeStr.split(":");
    if (parts.size() != 3) return 0;

    bool ok;
    int hours = parts[0].toInt(&ok);
    if (!ok) return 0;
    int minutes = parts[1].toInt(&ok);
    if (!ok) return 0;

    QStringList secParts = parts[2].split(".");
    int seconds = secParts[0].toInt(&ok);
    if (!ok) return 0;
    int milliseconds = (secParts.size() > 1) ? secParts[1].left(3).toInt(&ok) : 0;

    return hours * 3600000 + minutes * 60000 + seconds * 1000 + milliseconds;
}

/**
 * @brief 根据时间获取字幕文本
 * @param timeMs 当前时间（毫秒）
 * @return 字幕文本
 *
 * 使用二分查找定位当前时间段对应的字幕。
 */
QString VideoWidget::getSubtitleForTime(qint64 timeMs) {
    if (_subtitleEntries.isEmpty()) return QString();

    int left = 0;
    int right = _subtitleEntries.size() - 1;
    int result = -1;

    while (left <= right) {
        int mid = left + (right - left) / 2;
        qint64 startTime = _subtitleEntries[mid].startTimeMs;
        qint64 endTime = _subtitleEntries[mid].endTimeMs;

        if (timeMs >= startTime && timeMs <= endTime) {
            result = mid;
            break;
        } else if (timeMs < startTime) {
            right = mid - 1;
        } else {
            left = mid + 1;
        }
    }

    if (result >= 0 && result < _subtitleEntries.size()) {
        return _subtitleEntries[result].text;
    }

    return QString();
}

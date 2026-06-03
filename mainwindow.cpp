#include "mainwindow.h"
#include "errorhandler.h"
#include <QApplication>
#include <QFileDialog>
#include <QMessageBox>
#include <QGridLayout>
#include <QSpacerItem>
#include <QSizePolicy>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QThread>
#include <QStatusBar>
#include <QGroupBox>
#include <QPixmap>
#include <QIcon>

#define FILEPATH "./"

/**
 * @brief 主窗口构造函数
 * @param parent 父窗口指针
 *
 * 初始化UI组件、播放器、字幕菜单、播放列表，连接信号槽。
 */
MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , _player(new VideoPlayer())
    , subtitlesMenu(new QMenu(this))
    , isPlaylistVisible(false)
    , subtitleEmbedder_(nullptr)
    , exportThread_(nullptr)
{
    currentSubtitlePath_ = QString();

    // ========== 1. 初始化主窗口 ==========
    this->setWindowTitle("奕播影音");
    this->setMinimumSize(800, 600);

    // ========== 2. 注册自定义类型 ==========
    qRegisterMetaType<VideoPlayer::VideoSwsSpec>("VideoSwsSpec&");

    // ========== 3. 创建核心组件 ==========
    // 主容器
    mainWidget = new QWidget(this);
    this->setCentralWidget(mainWidget);

    // 核心播放控件
    videoWidget = new VideoWidget(mainWidget);              // 视频显示组件
    videoWidget->setVideoPlayer(_player);                   // 设置播放器指针

    openFileBtn = new QPushButton("打开文件", mainWidget);   // 打开文件按钮
    playBtn = new QPushButton("播放", mainWidget);           // 播放/暂停
    stopBtn = new QPushButton("停止", mainWidget);           // 停止
    muteBtn = new QPushButton("静音", mainWidget);           // 静音
    subtitlesBtn = new QPushButton("字幕及翻译", mainWidget); // 字幕菜单按钮
    playlistBtn = new QPushButton("播放列表", mainWidget);    // 播放列表显示/隐藏
    currentSlider = new VideoSlider(mainWidget);            // 播放进度条
    volumnSlider = new VideoSlider(mainWidget);             // 音量进度条
    currentLabel = new QLabel("00:00:00", mainWidget);      // 当前时间显示
    timeSplitLabel = new QLabel("/", mainWidget);           // 分隔符
    durationLabel = new QLabel("00:00:00", mainWidget);     // 总时长显示
    volumnLabel = new QLabel("25", mainWidget);             // 音量数值显示

    // 进度条方向设置（水平）
    currentSlider->setOrientation(Qt::Horizontal);
    volumnSlider->setOrientation(Qt::Horizontal);

    // ========== 播放列表组件 ==========
    playlistWidget = new QWidget(mainWidget);
    playlistWidget->setMinimumWidth(250);
    playlistWidget->setMaximumWidth(350);

    addFilesBtn = new QPushButton("添加文件", playlistWidget);
    selectDirBtn = new QPushButton("添加目录", playlistWidget);
    removeSelectedBtn = new QPushButton("删除选中", playlistWidget);
    clearListBtn = new QPushButton("清空列表", playlistWidget);
    listSubtitleBtn = new QPushButton("一键生成所有字幕", playlistWidget);

    QHBoxLayout *playlistBtnRow1 = new QHBoxLayout();
    playlistBtnRow1->addWidget(addFilesBtn);
    playlistBtnRow1->addWidget(selectDirBtn);

    QHBoxLayout *playlistBtnRow2 = new QHBoxLayout();
    playlistBtnRow2->addWidget(removeSelectedBtn);
    playlistBtnRow2->addWidget(clearListBtn);

    fileListWidget = new QListWidget(playlistWidget);
    fileListWidget->setSelectionMode(QAbstractItemView::ExtendedSelection);

    playlistLayout = new QVBoxLayout(playlistWidget);
    playlistLayout->addLayout(playlistBtnRow1);
    playlistLayout->addLayout(playlistBtnRow2);
    playlistLayout->addWidget(fileListWidget, 1);
    playlistLayout->addWidget(listSubtitleBtn);
    playlistLayout->setContentsMargins(8, 8, 8, 8);
    playlistLayout->setSpacing(6);

    playlistWidget->hide();

    // ========== 字幕按钮的下拉菜单 ==========
    QAction *func1Action = subtitlesMenu->addAction("生成原字幕");
    QAction *func2Action = subtitlesMenu->addAction("生成中文字幕");
    subtitlesMenu->addSeparator();
    QMenu *exportSubMenu = subtitlesMenu->addMenu("字幕导出");

    QMenu *exportFormatMenu = exportSubMenu->addMenu("导出字幕文件类型");
    QAction *exportSrtAction = exportFormatMenu->addAction("SRT 字幕");
    QAction *exportVttAction = exportFormatMenu->addAction("WebVTT 字幕");
    QAction *exportAssAction = exportFormatMenu->addAction("ASS 字幕");
    QAction *exportSoftSubAction = exportSubMenu->addAction("软字幕封装 (MKV)");
    QAction *exportHardSubAction = exportSubMenu->addAction("硬字幕烧录 (MP4)");
    QAction *exportBothAction = exportSubMenu->addAction("同时导出两种");
    subtitlesMenu->addSeparator();
    QAction *settingsAction = subtitlesMenu->addAction("字幕及翻译设置");

    connect(func1Action, &QAction::triggered, this, &MainWindow::on_subtitleFunc1_clicked);
    connect(func2Action, &QAction::triggered, this, &MainWindow::on_subtitleFunc2_clicked);
    connect(settingsAction, &QAction::triggered, this, &MainWindow::onSubtitleSettings);
    connect(exportSrtAction, &QAction::triggered, this, [this](){ exportSubtitleFile(SubtitleFormat::SRT); });
    connect(exportVttAction, &QAction::triggered, this, [this](){ exportSubtitleFile(SubtitleFormat::VTT); });
    connect(exportAssAction, &QAction::triggered, this, [this](){ exportSubtitleFile(SubtitleFormat::ASS); });
    connect(exportSoftSubAction, &QAction::triggered, this, &MainWindow::onExportSoftSubtitle);
    connect(exportHardSubAction, &QAction::triggered, this, &MainWindow::onExportHardSubtitle);
    connect(exportBothAction, &QAction::triggered, this, &MainWindow::onExportBoth);

    // 加载历史设置
    loadSubtitleSettings();
    subtitlesBtn->setMenu(subtitlesMenu);

    // ========== 4. 布局组件 ==========
    QVBoxLayout *mainLayout = new QVBoxLayout(mainWidget);
    mainLayout->setContentsMargins(4, 4, 4, 4);
    mainLayout->setSpacing(0);

    videoAndPlaylistLayout = new QHBoxLayout();
    videoAndPlaylistLayout->addWidget(videoWidget, 1);
    videoAndPlaylistLayout->addWidget(playlistWidget);
    videoAndPlaylistLayout->setSpacing(0);

    QHBoxLayout *sliderLayout = new QHBoxLayout();
    sliderLayout->setContentsMargins(8, 2, 8, 2);
    sliderLayout->addWidget(currentSlider, 1);
    sliderLayout->addWidget(muteBtn);
    sliderLayout->addWidget(volumnSlider);

    QHBoxLayout *controlLayout = new QHBoxLayout();
    controlLayout->setContentsMargins(8, 4, 8, 4);
    controlLayout->setSpacing(6);
    controlLayout->addWidget(playBtn);
    controlLayout->addWidget(stopBtn);
    controlLayout->addWidget(openFileBtn);
    controlLayout->addSpacing(12);
    controlLayout->addWidget(currentLabel);
    controlLayout->addWidget(timeSplitLabel);
    controlLayout->addWidget(durationLabel);
    controlLayout->addStretch();
    controlLayout->addWidget(playlistBtn);
    controlLayout->addWidget(subtitlesBtn);

    // 组装主布局
    mainLayout->addLayout(videoAndPlaylistLayout, 1);
    mainLayout->addLayout(sliderLayout);
    mainLayout->addLayout(controlLayout);

    // ========== 5. 初始化组件属性 ==========
    volumnSlider->setRange(VideoPlayer::Volumn::Min, VideoPlayer::Volumn::Max);
    volumnSlider->setValue(volumnSlider->maximum() >> 1); // 初始音量50
    _player->setVolumn(50);

    // 按钮初始状态
    openFileBtn->setEnabled(true);
    playBtn->setEnabled(false);
    stopBtn->setEnabled(false);
    muteBtn->setEnabled(false);
    currentSlider->setEnabled(false);
    volumnSlider->setEnabled(false);
    subtitlesBtn->setEnabled(false);

    // ========== 6. 信号槽连接 ==========
    // 播放器信号
    connect(_player, &VideoPlayer::stateChanged, this, &MainWindow::onPlayerStateChanged);
    connect(_player, &VideoPlayer::timeChanged, this, &MainWindow::onPlayerTimeChanged);
    connect(_player, &VideoPlayer::initFinished, this, &MainWindow::onPlayerInitFinished);
    connect(_player, &VideoPlayer::playFailed, this, &MainWindow::onPlayerPlayFailed);
    connect(_player, &VideoPlayer::frameDecoded, videoWidget, &VideoWidget::onPlayerFrameDecoded);
    connect(_player, &VideoPlayer::stateChanged, videoWidget, &VideoWidget::onPlayerStateChanged);
    connect(_player, &VideoPlayer::timeChanged, this, [this]() {
        videoWidget->update(); // 时间变化时重绘字幕
    });

    // 滑块信号
    connect(currentSlider, &VideoSlider::clicked, this, &MainWindow::onSliderClicked);
    connect(currentSlider, &QSlider::valueChanged, this, &MainWindow::on_currentSlider_valueChanged);
    connect(volumnSlider, &QSlider::valueChanged, this, &MainWindow::on_volumnSlider_valueChanged);

    // 按钮点击信号
    connect(openFileBtn, &QPushButton::clicked, this, &MainWindow::on_openFileBtn_clicked);
    connect(playBtn, &QPushButton::clicked, this, &MainWindow::on_playBtn_clicked);
    connect(stopBtn, &QPushButton::clicked, this, &MainWindow::on_stopBtn_clicked);
    connect(muteBtn, &QPushButton::clicked, this, &MainWindow::on_muteBtn_clicked);

    // 播放列表信号
    connect(playlistBtn, &QPushButton::clicked, this, &MainWindow::on_playlistBtn_clicked);
    connect(addFilesBtn, &QPushButton::clicked, this, &MainWindow::on_addFilesBtn_clicked);
    connect(selectDirBtn, &QPushButton::clicked, this, &MainWindow::on_selectDirBtn_clicked);
    connect(removeSelectedBtn, &QPushButton::clicked, this, &MainWindow::on_removeSelectedBtn_clicked);
    connect(clearListBtn, &QPushButton::clicked, this, &MainWindow::on_clearListBtn_clicked);
    connect(fileListWidget, &QListWidget::itemDoubleClicked, this, &MainWindow::on_fileListWidget_itemDoubleClicked);
    connect(listSubtitleBtn, &QPushButton::clicked, this, &MainWindow::onActionGenerateAllSubtitles);

    applyTheme();
}

/**
 * @brief 析构函数：释放播放器对象
 */
MainWindow::~MainWindow() {
    delete _player;
}

/**
 * @brief 字幕翻译完成时的处理槽函数
 * @param translatedPath 翻译后的字幕文件路径
 *
 * 当翻译管理器完成字幕翻译时调用：
 * 1. 调用通用的翻译完成处理函数
 * 2. 清理进度对话框对象
 */
void MainWindow::handleSubtitleTranslationFinished(const QString& translatedPath) {
    onTranslationFinished(translatedPath);
    if (subtitleProgress_) { subtitleProgress_->deleteLater(); subtitleProgress_ = nullptr; }
}

/**
 * @brief 翻译进度更新槽函数
 * @param current 当前已翻译条目数
 * @param total 总条目数
 *
 * 更新进度对话框的进度和标签文字。
 */
void MainWindow::handleProgressUpdated(int current, int total) {
    if (!subtitleProgress_) return;
    if (subtitleProgress_->maximum() != total) subtitleProgress_->setRange(0, total);
    subtitleProgress_->setValue(current);
    subtitleProgress_->setLabelText(tr("正在翻译 %1/%2...").arg(current).arg(total));
}

/**
 * @brief 翻译错误处理槽函数
 * @param error 错误信息
 *
 * 显示错误警告框，并清理进度对话框。
 */
void MainWindow::handleTranslationError(const QString& error) {
    ErrorHandler::instance().logError(ErrorCode::TranslationBaiduFailed, error);
    showMessage(tr("翻译失败"),
                ErrorHandler::instance().formatUserMessage(ErrorCode::TranslationBaiduFailed, error),
                QMessageBox::Warning);
    if (subtitleProgress_) { subtitleProgress_->deleteLater(); subtitleProgress_ = nullptr; }
}

/**
 * @brief 加载字幕设置
 *
 * 从QSettings中读取保存的字幕生成和翻译配置。
 */
void MainWindow::loadSubtitleSettings() {
    QSettings st("YiBoyingyin", "YiBoyingyin");
    subtitleModelPath_  = st.value("subtitle/modelPath").toString();
    subtitleUseGpu_     = st.value("subtitle/useGpu", true).toBool();
    subtitleGpuDevice_  = st.value("subtitle/gpuDevice", 0).toInt();
    subtitleLanguage_   = st.value("subtitle/language", "auto").toString();
    subtitleEnablePreprocess_ = st.value("subtitle/enablePreprocess", true).toBool();
    subtitleEnablePostProcess_ = st.value("subtitle/enablePostProcess", true).toBool();

    // 翻译配置
    translationService_ = st.value("translation/service", "baidu").toString();
    baiduAppId_        = st.value("translation/baiduAppId").toString();
    baiduSecretKey_    = st.value("translation/baiduSecretKey").toString();
    tencentSecretId_   = st.value("translation/tencentSecretId").toString();
    tencentSecretKey_  = st.value("translation/tencentSecretKey").toString();
    localModelDir_     = st.value("translation/localModelDir").toString();
    localPythonPath_   = st.value("translation/localPythonPath").toString();
}

/**
 * @brief 保存字幕设置
 *
 * 将当前字幕生成和翻译配置写入QSettings。
 */
void MainWindow::saveSubtitleSettings() const {
    QSettings st("YiBoyingyin", "YiBoyingyin");
    st.setValue("subtitle/modelPath", subtitleModelPath_);
    st.setValue("subtitle/useGpu", subtitleUseGpu_);
    st.setValue("subtitle/gpuDevice", subtitleGpuDevice_);
    st.setValue("subtitle/language", subtitleLanguage_);
    st.setValue("subtitle/enablePreprocess", subtitleEnablePreprocess_);
    st.setValue("subtitle/enablePostProcess", subtitleEnablePostProcess_);

    st.setValue("translation/service", translationService_);
    st.setValue("translation/baiduAppId", baiduAppId_);
    st.setValue("translation/baiduSecretKey", baiduSecretKey_);
    st.setValue("translation/tencentSecretId", tencentSecretId_);
    st.setValue("translation/tencentSecretKey", tencentSecretKey_);
    st.setValue("translation/localModelDir", localModelDir_);
    st.setValue("translation/localPythonPath", localPythonPath_);
}

/**
 * @brief 打开字幕设置对话框
 *
 * 显示一个包含模型路径、GPU选项、语言选择、翻译服务配置的对话框，
 * 用户确认后保存设置。
 */
void MainWindow::onSubtitleSettings() {
    QDialog dlg(this);
    dlg.setWindowTitle("字幕设置");
    QFormLayout* form = new QFormLayout(&dlg);

    // 模型路径行
    QWidget* pathRow = new QWidget(&dlg);
    QHBoxLayout* pathLay = new QHBoxLayout(pathRow);
    pathLay->setContentsMargins(0,0,0,0);
    QLineEdit* editPath = new QLineEdit(pathRow);
    QPushButton* btnBrowse = new QPushButton("浏览…", pathRow);
    pathLay->addWidget(editPath, 1);
    pathLay->addWidget(btnBrowse);
    editPath->setText(subtitleModelPath_);
    connect(btnBrowse, &QPushButton::clicked, &dlg, [this, editPath]() {
        QString f = QFileDialog::getOpenFileName(this,
                                                 "选择 Whisper 模型文件（ggml-*.bin）", QString(), "模型文件 (*.bin)");
        if (!f.isEmpty()) editPath->setText(f);
    });
    form->addRow("模型文件：", pathRow);

    // GPU 选项
    QCheckBox* cbGpu = new QCheckBox(&dlg);
    cbGpu->setChecked(subtitleUseGpu_);
    form->addRow("使用 GPU（可用时）：", cbGpu);

    // GPU 设备号
    QLineEdit* editDev = new QLineEdit(&dlg);
    editDev->setText(QString::number(subtitleGpuDevice_));
    form->addRow("GPU 设备号：", editDev);

    // 语言选择
    QComboBox* cbLang = new QComboBox(&dlg);
    cbLang->addItem("自动", "auto");
    cbLang->addItem("中文 (zh)", "zh");
    cbLang->addItem("英文 (en)", "en");
    int idx = cbLang->findData(subtitleLanguage_);
    if (idx >= 0) cbLang->setCurrentIndex(idx);
    form->addRow("语言：", cbLang);

    // ---------- 字幕优化设置 ----------
    QGroupBox* optimizeGroup = new QGroupBox("字幕优化设置", &dlg);
    QFormLayout* optimizeLayout = new QFormLayout(optimizeGroup);
    QCheckBox* cbPreprocess = new QCheckBox("启用音频预处理（降噪+标准化）", optimizeGroup);
    cbPreprocess->setChecked(subtitleEnablePreprocess_);
    QCheckBox* cbPostProcess = new QCheckBox("启用字幕后处理（断句+去重+时间轴修正）", optimizeGroup);
    cbPostProcess->setChecked(subtitleEnablePostProcess_);
    optimizeLayout->addRow(cbPreprocess);
    optimizeLayout->addRow(cbPostProcess);
    form->addRow(optimizeGroup);

    // ---------- 翻译设置 ----------
    QComboBox* cbTranslationService = new QComboBox(&dlg);
    cbTranslationService->addItem("百度翻译", "baidu");
    cbTranslationService->addItem("腾讯翻译", "tencent");
    cbTranslationService->addItem("本地离线翻译", "local");
    cbTranslationService->addItem("不使用翻译", "none");
    int serviceIdx = cbTranslationService->findData(translationService_);
    if (serviceIdx >= 0) cbTranslationService->setCurrentIndex(serviceIdx);
    form->addRow("翻译服务：", cbTranslationService);

    // 百度设置组
    QGroupBox* baiduGroup = new QGroupBox("百度翻译设置", &dlg);
    QFormLayout* baiduLayout = new QFormLayout(baiduGroup);
    QLineEdit* editBaiduAppId = new QLineEdit(baiduGroup);
    editBaiduAppId->setText(baiduAppId_);
    QLineEdit* editBaiduSecretKey = new QLineEdit(baiduGroup);
    editBaiduSecretKey->setText(baiduSecretKey_);
    editBaiduSecretKey->setEchoMode(QLineEdit::Password);
    baiduLayout->addRow("App ID：", editBaiduAppId);
    baiduLayout->addRow("Secret Key：", editBaiduSecretKey);
    form->addRow(baiduGroup);

    // 腾讯设置组
    QGroupBox* tencentGroup = new QGroupBox("腾讯翻译设置", &dlg);
    QFormLayout* tencentLayout = new QFormLayout(tencentGroup);
    QLineEdit* editTencentSecretId = new QLineEdit(tencentGroup);
    editTencentSecretId->setText(tencentSecretId_);
    QLineEdit* editTencentSecretKey = new QLineEdit(tencentGroup);
    editTencentSecretKey->setText(tencentSecretKey_);
    editTencentSecretKey->setEchoMode(QLineEdit::Password);
    tencentLayout->addRow("SecretId：", editTencentSecretId);
    tencentLayout->addRow("SecretKey：", editTencentSecretKey);
    form->addRow(tencentGroup);

    // 本地翻译设置组
    QGroupBox* localGroup = new QGroupBox("本地离线翻译设置", &dlg);
    QFormLayout* localLayout = new QFormLayout(localGroup);

    QWidget* modelDirRow = new QWidget(localGroup);
    QHBoxLayout* modelDirLay = new QHBoxLayout(modelDirRow);
    modelDirLay->setContentsMargins(0,0,0,0);
    QLineEdit* editLocalModelDir = new QLineEdit(modelDirRow);
    QPushButton* btnBrowseModel = new QPushButton("浏览…", modelDirRow);
    modelDirLay->addWidget(editLocalModelDir, 1);
    modelDirLay->addWidget(btnBrowseModel);
    editLocalModelDir->setText(localModelDir_.isEmpty() ? "E:/en-zh-ct2-fp32" : localModelDir_);
    editLocalModelDir->setPlaceholderText("CTranslate2 模型目录路径");
    connect(btnBrowseModel, &QPushButton::clicked, &dlg, [this, editLocalModelDir]() {
        QString d = QFileDialog::getExistingDirectory(this, "选择翻译模型目录");
        if (!d.isEmpty()) editLocalModelDir->setText(d);
    });
    localLayout->addRow("模型目录：", modelDirRow);

    QWidget* pythonRow = new QWidget(localGroup);
    QHBoxLayout* pythonLay = new QHBoxLayout(pythonRow);
    pythonLay->setContentsMargins(0,0,0,0);
    QLineEdit* editLocalPython = new QLineEdit(pythonRow);
    QPushButton* btnBrowsePython = new QPushButton("浏览…", pythonRow);
    pythonLay->addWidget(editLocalPython, 1);
    pythonLay->addWidget(btnBrowsePython);
    editLocalPython->setText(localPythonPath_);
    editLocalPython->setPlaceholderText("留空则自动查找 Python");
    connect(btnBrowsePython, &QPushButton::clicked, &dlg, [this, editLocalPython]() {
        QString f = QFileDialog::getOpenFileName(this,
                                                 "选择 Python 解释器", QString(), "可执行文件 (*.exe)");
        if (!f.isEmpty()) editLocalPython->setText(f);
    });
    localLayout->addRow("Python 路径：", pythonRow);

    form->addRow(localGroup);

    // 根据选择的翻译服务动态显示对应设置组
    auto updateServiceVisibility = [=](const QString& service) {
        baiduGroup->setVisible(service == "baidu");
        tencentGroup->setVisible(service == "tencent");
        localGroup->setVisible(service == "local");
    };
    updateServiceVisibility(cbTranslationService->currentData().toString());
    connect(cbTranslationService, QOverload<int>::of(&QComboBox::currentIndexChanged),
            &dlg, [=](int index) {
                updateServiceVisibility(cbTranslationService->itemData(index).toString());
            });

    // 确定/取消按钮
    QDialogButtonBox* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(btns);
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    // 执行对话框，保存设置
    if (dlg.exec() == QDialog::Accepted) {
        subtitleModelPath_ = editPath->text().trimmed();
        subtitleUseGpu_ = cbGpu->isChecked();
        subtitleGpuDevice_ = editDev->text().toInt();
        subtitleLanguage_ = cbLang->currentData().toString();
        subtitleEnablePreprocess_ = cbPreprocess->isChecked();
        subtitleEnablePostProcess_ = cbPostProcess->isChecked();

        translationService_ = cbTranslationService->currentData().toString();
        baiduAppId_ = editBaiduAppId->text().trimmed();
        baiduSecretKey_ = editBaiduSecretKey->text().trimmed();
        tencentSecretId_ = editTencentSecretId->text().trimmed();
        tencentSecretKey_ = editTencentSecretKey->text().trimmed();
        localModelDir_ = editLocalModelDir->text().trimmed();
        localPythonPath_ = editLocalPython->text().trimmed();

        saveSubtitleSettings();
        statusBar()->showMessage("字幕及翻译设置已保存", 3000);
    }
}



/**
 * @brief 批量生成播放列表所有视频的字幕
 *
 * 1. 检查播放列表是否为空
 * 2. 冻结当前字幕配置
 * 3. 创建 SubtitleBatchWorker 并传入视频列表和配置
 * 4. 连接进度和完成信号
 * 5. 启动工作器
 */
void MainWindow::onActionGenerateAllSubtitles() {
    if (fileListWidget->count() == 0) {
        ErrorHandler::instance().logError(ErrorCode::PlaylistEmpty);
        showMessage(tr("播放列表为空"),
                    ErrorHandler::instance().formatUserMessage(ErrorCode::PlaylistEmpty),
                    QMessageBox::Warning);
        return;
    }

    QList<QString> videoPaths;
    for (int i = 0; i < fileListWidget->count(); ++i) {
        QListWidgetItem* item = fileListWidget->item(i);
        QString filePath = item->data(Qt::UserRole).toString();
        videoPaths.append(filePath);
    }

    // 冻结当前配置
    SubtitleConfig cfg;
    cfg.modelPath          = subtitleModelPath_;
    cfg.useGpu             = subtitleUseGpu_;
    cfg.gpuDevice          = subtitleGpuDevice_;
    cfg.language           = subtitleLanguage_;
    cfg.translateToChinese = (translationService_ != "none");
    cfg.enablePreprocess   = subtitleEnablePreprocess_;
    cfg.enablePostProcess  = subtitleEnablePostProcess_;
    cfg.translationService = translationService_;
    cfg.baiduAppId         = baiduAppId_;
    cfg.baiduSecretKey     = baiduSecretKey_;
    cfg.tencentSecretId    = tencentSecretId_;
    cfg.tencentSecretKey   = tencentSecretKey_;
    cfg.localModelDir      = localModelDir_;
    cfg.localPythonPath    = localPythonPath_;

    if (cfg.modelPath.isEmpty()) {
        ErrorHandler::instance().logError(ErrorCode::SubtitleModelNotFound);
        showMessage(tr("模型缺失"),
                    ErrorHandler::instance().formatUserMessage(ErrorCode::SubtitleModelNotFound),
                    QMessageBox::Warning);
        return;
    }

    if (subtitleBatchWorker_) {
        subtitleBatchWorker_->requestCancel();
        subtitleBatchWorker_->deleteLater();
        subtitleBatchWorker_ = nullptr;
    }

    subtitleBatchWorker_ = new SubtitleBatchWorker(this);
    subtitleBatchWorker_->setVideos(videoPaths, cfg);

    subtitleProgress_ = new QProgressDialog(tr("正在批量生成字幕..."), tr("取消"), 0, 0, this);
    subtitleProgress_->setWindowModality(Qt::NonModal);
    subtitleProgress_->setMinimumDuration(0);
    subtitleProgress_->setMinimumWidth(480);
    subtitleProgress_->resize(520, 160);
    subtitleProgress_->show();

    connect(subtitleBatchWorker_, &SubtitleBatchWorker::progressUpdated, this, &MainWindow::onBatchSubtitleProgress);
    connect(subtitleBatchWorker_, &SubtitleBatchWorker::finished, this, &MainWindow::onBatchSubtitleFinished);
    connect(subtitleProgress_, &QProgressDialog::canceled, this, [this]() {
        if (subtitleBatchWorker_) subtitleBatchWorker_->requestCancel();
    });

    // 启动
    subtitleBatchWorker_->start();
}

/**
 * @brief 批量字幕生成完成槽函数
 */
void MainWindow::onBatchSubtitleFinished() {
    if (subtitleProgress_) {
        subtitleProgress_->close();
        subtitleProgress_->deleteLater();
        subtitleProgress_ = nullptr;
    }
    if (subtitleBatchWorker_) {
        subtitleBatchWorker_->deleteLater();
        subtitleBatchWorker_ = nullptr;
    }
}

/**
 * @brief 批量字幕生成进度更新槽函数
 * @param progressText 进度文本
 */
void MainWindow::onBatchSubtitleProgress(const QString& progressText) {
    if (subtitleProgress_) {
        subtitleProgress_->setLabelText(progressText);
        if (progressText.contains("批量处理完成")) {
            subtitleProgress_->close();
            subtitleProgress_->deleteLater();
            subtitleProgress_ = nullptr;
            showMessage(tr("批量处理完成"), progressText);
        }
    }
}


/**
 * @brief 字幕生成完成槽函数（原逻辑，用于单个文件）
 * @param srtPath 生成的字幕路径
 */
void MainWindow::onSubtitleFinished(const QString& srtPath) {
    if (subtitleProgress_) { subtitleProgress_->deleteLater(); subtitleProgress_ = nullptr; }
    applyGeneratedSubtitle(srtPath);
    showMessage(tr("完成"), tr("字幕已生成并加载：\n%1").arg(srtPath));
}

/**
 * @brief 字幕生成失败槽函数
 * @param msg 错误信息
 */
void MainWindow::onSubtitleFailed(const QString& msg) {
    if (subtitleProgress_) { subtitleProgress_->deleteLater(); subtitleProgress_ = nullptr; }
    ErrorHandler::instance().logError(ErrorCode::SubtitleTranscribeFailed, msg);
    showMessage(tr("字幕生成失败"),
                ErrorHandler::instance().formatUserMessage(ErrorCode::SubtitleTranscribeFailed, msg),
                QMessageBox::Critical);
}

/**
 * @brief 字幕生成取消槽函数
 */
void MainWindow::onSubtitleCanceled() {
    if (subtitleProgress_) { subtitleProgress_->deleteLater(); subtitleProgress_ = nullptr; }
    statusBar()->showMessage(tr("已取消字幕生成"), 3000);
}

/**
 * @brief 应用生成的字幕到视频控件
 * @param path 字幕文件路径
 */
void MainWindow::applyGeneratedSubtitle(const QString& path) {
    if (!videoWidget) {
        showMessage(tr("提示"), tr("视频控件未初始化"), QMessageBox::Warning);
        return;
    }
    if (!QFileInfo::exists(path)) {
        ErrorHandler::instance().logError(ErrorCode::ExportNoSubtitle, path);
        showMessage(tr("未找到字幕文件"),
                    ErrorHandler::instance().formatUserMessage(ErrorCode::ExportNoSubtitle, path),
                    QMessageBox::Warning);
        return;
    }
    if (!videoWidget->tryLoadSubtitle(path)) {
        showMessage(tr("提示"), tr("加载字幕失败：%1").arg(path), QMessageBox::Warning);
        return;
    }
    videoWidget->enableSubtitle(true);
    videoWidget->update();
}

/**
 * @brief 播放列表按钮点击：显示/隐藏播放列表
 */
void MainWindow::on_playlistBtn_clicked() {
    isPlaylistVisible = !isPlaylistVisible;
    playlistWidget->setVisible(isPlaylistVisible);
    playlistBtn->setText(isPlaylistVisible ? "隐藏列表" : "播放列表");
}

void MainWindow::on_addFilesBtn_clicked() {
    QStringList files = QFileDialog::getOpenFileNames(this, "选择视频文件", FILEPATH,
        "视频文件 (*.mp4 *.avi *.mkv *.mov *.flv *.wmv *.webm *.ts);;所有文件 (*.*)");
    for (const QString &filePath : files) {
        addVideoToPlaylist(filePath);
    }
}

void MainWindow::on_selectDirBtn_clicked() {
    QString dirPath = QFileDialog::getExistingDirectory(this, "选择视频目录", FILEPATH);
    if (dirPath.isEmpty()) return;

    QDir dir(dirPath);
    QStringList filters;
    filters << "*.mp4" << "*.avi" << "*.mkv" << "*.mov" << "*.flv" << "*.wmv" << "*.webm" << "*.ts";
    QFileInfoList fileList = dir.entryInfoList(filters, QDir::Files | QDir::Readable);

    int addedCount = 0;
    for (const QFileInfo &fileInfo : fileList) {
        if (isVideoFile(fileInfo.fileName())) {
            addVideoToPlaylist(fileInfo.absoluteFilePath());
            addedCount++;
        }
    }

    if (addedCount == 0) {
        showMessage(tr("提示"), tr("该目录下未找到视频文件"));
    }
}

void MainWindow::on_removeSelectedBtn_clicked() {
    QList<QListWidgetItem*> selectedItems = fileListWidget->selectedItems();
    for (QListWidgetItem *item : selectedItems) {
        delete fileListWidget->takeItem(fileListWidget->row(item));
    }
}

void MainWindow::on_clearListBtn_clicked() {
    fileListWidget->clear();
}

/**
 * @brief 双击播放列表项：播放选中的视频
 * @param item 被双击的列表项
 */
void MainWindow::on_fileListWidget_itemDoubleClicked(QListWidgetItem *item) {
    if (!item) return;

    QString filePath = item->data(Qt::UserRole).toString();
    if (filePath.isEmpty()) return;

    if (_player->getState() != VideoPlayer::Stopped) {
        _player->stop();
    }

    _player->setFilename(filePath);
    currentMediaPath_ = filePath;
    videoWidget->setCurrentVideoFile(filePath);
    _player->play();
}

/**
 * @brief 判断文件名是否为支持的视频格式
 * @param fileName 文件名
 * @return 是否为视频文件
 */
bool MainWindow::isVideoFile(const QString &fileName) {
    QString suffix = fileName.toLower().section('.', -1);
    QStringList videoSuffixes = {"mp4", "avi", "mkv", "mov", "flv", "wmv", "rmvb", "webm", "ts"};
    return videoSuffixes.contains(suffix);
}

bool MainWindow::isFileInPlaylist(const QString &filePath) {
    for (int i = 0; i < fileListWidget->count(); ++i) {
        if (fileListWidget->item(i)->data(Qt::UserRole).toString() == filePath)
            return true;
    }
    return false;
}

void MainWindow::addVideoToPlaylist(const QString &filePath) {
    if (isFileInPlaylist(filePath)) return;
    QFileInfo fi(filePath);
    QListWidgetItem *item = new QListWidgetItem(fi.fileName());
    item->setData(Qt::UserRole, filePath);
    item->setToolTip(filePath);
    fileListWidget->addItem(item);
}

/**
 * @brief 字幕菜单“生成原字幕”点击槽
 */
void MainWindow::on_subtitleFunc1_clicked() {
    generateSubtitleInternal(false);
}

/**
 * @brief 字幕菜单“生成中文字幕”点击槽
 */
void MainWindow::on_subtitleFunc2_clicked() {
    generateSubtitleInternal(true);
}

/**
 * @brief 内部统一字幕生成函数
 * @param needTranslate 是否需要翻译成中文
 *
 * 处理逻辑：
 * - 如果 needTranslate == true 且原字幕已存在，则直接翻译
 * - 否则启动 Whisper 生成原字幕，完成后根据需要触发翻译
 */
void MainWindow::generateSubtitleInternal(bool needTranslate) {
    if (currentMediaPath_.isEmpty()) {
        showMessage(tr("提示"), tr("请先打开一个媒体文件"), QMessageBox::Warning);
        return;
    }

    QString modelPath = subtitleModelPath_;
    if (modelPath.isEmpty()) {
        ErrorHandler::instance().logError(ErrorCode::SubtitleModelNotFound);
        showMessage(tr("模型缺失"),
                    ErrorHandler::instance().formatUserMessage(ErrorCode::SubtitleModelNotFound),
                    QMessageBox::Warning);
        return;
    }

    QFileInfo vInfo(currentMediaPath_);
    const QString dir    = vInfo.path();
    const QString base   = vInfo.baseName();
    const QString srtRaw = dir + "/" + base + ".srt";
    const QString srtZh  = dir + "/" + base + ".zh.srt";

    // 如果需要中文且原字幕已存在，直接翻译
    if (needTranslate && QFileInfo::exists(srtRaw)) {
        startTranslation(srtRaw, srtZh);
        return;
    }

    // ---------- 生成原字幕流程 ----------
    if (subtitleThread_) { subtitleThread_->quit(); subtitleThread_->wait(); delete subtitleThread_; subtitleThread_ = nullptr; }
    if (subtitleWorker_) { subtitleWorker_->deleteLater(); subtitleWorker_ = nullptr; }
    if (subtitleProgress_) { subtitleProgress_->deleteLater(); subtitleProgress_ = nullptr; }

    subtitleThread_ = new QThread(this);
    subtitleWorker_ = new SubtitleWorker();
    subtitleWorker_->moveToThread(subtitleThread_);

    SubtitleGenConfig config;
    config.videoPath = currentMediaPath_;
    config.outputSrtPath = srtRaw;
    config.modelPath = modelPath;
    config.language = subtitleLanguage_;
    config.translateToChinese = false;
    config.useGpu = subtitleUseGpu_;
    config.gpuDevice = subtitleGpuDevice_;
    config.enableAudioPreprocess = subtitleEnablePreprocess_;
    config.enablePostProcess = subtitleEnablePostProcess_;
    subtitleWorker_->setConfig(config);

    connect(subtitleThread_, &QThread::started, subtitleWorker_, &SubtitleWorker::start);

    if (needTranslate) {
        connect(subtitleWorker_, &SubtitleWorker::finished, this,
                [this, srtRaw, srtZh](const QString& srtPath, const QString& detectedLanguage) {
                    bool isChinese = (detectedLanguage == "zh" || detectedLanguage == "chinese" ||
                                      detectedLanguage == "yue" || detectedLanguage == "cantonese");
                    if (isChinese) {
                        onSubtitleGenerated(srtPath, detectedLanguage);
                    } else {
                        startTranslation(srtRaw, srtZh);
                    }
                });
    } else {
        connect(subtitleWorker_, &SubtitleWorker::finished, this, &MainWindow::onSubtitleGenerated);
    }

    connect(subtitleWorker_, &SubtitleWorker::failed,   this, &MainWindow::onSubtitleFailed);
    connect(subtitleWorker_, &SubtitleWorker::canceled, this, &MainWindow::onSubtitleCanceled);

    connect(subtitleWorker_, &SubtitleWorker::finished, subtitleThread_, &QThread::quit);
    connect(subtitleWorker_, &SubtitleWorker::failed,   subtitleThread_, &QThread::quit);
    connect(subtitleWorker_, &SubtitleWorker::canceled, subtitleThread_, &QThread::quit);
    connect(subtitleThread_, &QThread::finished, subtitleWorker_, &QObject::deleteLater);
    connect(subtitleThread_, &QThread::finished, subtitleThread_, &QObject::deleteLater);

    subtitleProgress_ = new QProgressDialog(this);
    subtitleProgress_->setWindowTitle(tr("正在生成字幕"));
    subtitleProgress_->setLabelText(tr("准备中…"));
    subtitleProgress_->setRange(0, 0);
    subtitleProgress_->setWindowModality(Qt::NonModal);
    subtitleProgress_->setMinimumDuration(0);
    subtitleProgress_->setMinimumWidth(180);
    subtitleProgress_->setSizeGripEnabled(true);
    subtitleProgress_->show();

    connect(subtitleProgress_, &QProgressDialog::canceled, this, [this]{
        if (subtitleWorker_) subtitleWorker_->requestCancel();
    });

    subtitleThread_->start();
}

/**
 * @brief 启动字幕翻译任务
 * @param sourceSrtPath 源字幕文件路径
 * @param targetSrtPath 目标字幕文件路径（中文）
 *
 * 根据当前配置的翻译服务（百度/腾讯）调用 TranslationManager 进行翻译。
 */
void MainWindow::startTranslation(const QString& sourceSrtPath, const QString& targetSrtPath)
{
    if (QFileInfo::exists(targetSrtPath)) {
        QFile::remove(targetSrtPath);
    }

    if (!subtitleProgress_) {
        subtitleProgress_ = new QProgressDialog(this);
        subtitleProgress_->setWindowTitle(tr("字幕翻译"));
        subtitleProgress_->setLabelText(tr("正在初始化..."));
        subtitleProgress_->setCancelButton(nullptr);
        subtitleProgress_->setMinimumDuration(0);
        subtitleProgress_->setRange(0, 0);
        subtitleProgress_->setValue(0);
        subtitleProgress_->show();
    } else {
        subtitleProgress_->setLabelText(tr("正在翻译字幕..."));
        subtitleProgress_->setRange(0, 0);
        subtitleProgress_->setValue(0);
        subtitleProgress_->show();
    }

    qDebug() << "translationService_ is" << translationService_;

    TranslationManager::TranslationConfig config;

    if (translationService_.compare(QStringLiteral("baidu"), Qt::CaseInsensitive) == 0) {
        config.service        = TranslationManager::Baidu;
        config.baiduAppId     = baiduAppId_;
        config.baiduSecretKey = baiduSecretKey_;
        config.maxQps           = 8;
        config.requestTimeoutMs = 15000;
    } else if (translationService_.compare(QStringLiteral("tencent"), Qt::CaseInsensitive) == 0) {
        config.service          = TranslationManager::Tencent;
        config.tencentSecretId  = tencentSecretId_;
        config.tencentSecretKey = tencentSecretKey_;
        config.maxQps           = 5;
        config.requestTimeoutMs = 15000;
    } else if (translationService_.compare(QStringLiteral("local"), Qt::CaseInsensitive) == 0) {
        config.service = TranslationManager::Local;
        config.localModelDir   = localModelDir_;
        config.localPythonPath = localPythonPath_;
    } else {
        ErrorHandler::instance().logError(ErrorCode::TranslationNotConfigured);
        showMessage(tr("翻译未配置"),
                    ErrorHandler::instance().formatUserMessage(ErrorCode::TranslationNotConfigured),
                    QMessageBox::Warning);
        if (subtitleProgress_) {
            subtitleProgress_->deleteLater();
            subtitleProgress_ = nullptr;
        }
        return;
    }

    TranslationManager* translator = TranslationManager::instance();
    translator->setConfig(config);

    QObject::disconnect(translator, nullptr, this, nullptr); // 避免重复连接

    QObject::connect(translator, &TranslationManager::subtitleTranslationFinished,
                     this, &MainWindow::handleSubtitleTranslationFinished,
                     Qt::UniqueConnection);
    QObject::connect(translator, &TranslationManager::progressUpdated,
                     this, &MainWindow::handleProgressUpdated,
                     Qt::UniqueConnection);
    QObject::connect(translator, &TranslationManager::translationError,
                     this, &MainWindow::handleTranslationError,
                     Qt::UniqueConnection);

    const bool ok = translator->translateSubtitleFile(sourceSrtPath, targetSrtPath, config.service);
    if (!ok) {
        // 错误信号会发出，这里仅做兜底清理
        if (subtitleProgress_) {
            subtitleProgress_->deleteLater();
            subtitleProgress_ = nullptr;
        }
    }
}

/**
 * @brief 字幕生成完成（不需要翻译时）槽函数
 * @param srtPath 生成的字幕路径
 */
void MainWindow::onSubtitleGenerated(const QString& srtPath, const QString& detectedLanguage) {
    if (subtitleProgress_) {
        subtitleProgress_->deleteLater();
        subtitleProgress_ = nullptr;
    }
    applyGeneratedSubtitle(srtPath);

    bool isChinese = (detectedLanguage == "zh" || detectedLanguage == "chinese" ||
                      detectedLanguage == "yue" || detectedLanguage == "cantonese");

    if (isChinese) {
        showMessage(tr("完成"),
            tr("检测到中文视频，字幕已生成（无需翻译）：\n%1").arg(srtPath));
    } else {
        showMessage(tr("完成"),
            tr("字幕已生成并加载：\n%1").arg(srtPath));
    }
}

/**
 * @brief 字幕翻译完成槽函数
 * @param srtPath 翻译后的字幕路径
 */
void MainWindow::onTranslationFinished(const QString& srtPath) {
    if (subtitleProgress_) {
        subtitleProgress_->deleteLater();
        subtitleProgress_ = nullptr;
    }
    applyGeneratedSubtitle(srtPath);
    showMessage(tr("完成"),
                tr("字幕已生成并翻译为中文：\n%1").arg(srtPath));
}

/**
 * @brief 进度条点击事件
 * @param slider 被点击的进度条
 *
 * 将播放器跳转到滑块对应的时间点。
 */
void MainWindow::onSliderClicked(VideoSlider *slider) {
    _player->setTime(slider->value());
}

/**
 * @brief 播放失败槽函数
 * @param player 播放器对象
 */
void MainWindow::onPlayerPlayFailed(VideoPlayer *player) {
    showMessage(tr("提示"), tr("播放失败"), QMessageBox::Critical);

    playBtn->setEnabled(false);
    stopBtn->setEnabled(false);
    muteBtn->setEnabled(false);
    subtitlesBtn->setEnabled(false);
    currentSlider->setEnabled(false);
    volumnSlider->setEnabled(false);
}

/**
 * @brief 播放时间改变槽函数
 * @param player 播放器对象
 *
 * 更新进度条的值。
 */
void MainWindow::onPlayerTimeChanged(VideoPlayer *player) {
    currentSlider->setValue(player->getTime());
}

/**
 * @brief 播放器初始化完成槽函数
 * @param player 播放器对象
 *
 * 设置进度条范围、总时长标签，启用播放控制按钮。
 */
void MainWindow::onPlayerInitFinished(VideoPlayer *player) {
    int duration = player->getDuration();
    currentSlider->setRange(0, duration);
    durationLabel->setText(getTimeText(duration));

    playBtn->setEnabled(true);
    stopBtn->setEnabled(true);
    muteBtn->setEnabled(true);
    currentSlider->setEnabled(true);
    volumnSlider->setEnabled(true);
    subtitlesBtn->setEnabled(true);
}

/**
 * @brief 播放器状态改变槽函数
 * @param player 播放器对象
 *
 * 根据状态更新播放按钮文本和其他控件。
 */
void MainWindow::onPlayerStateChanged(VideoPlayer *player) {
    VideoPlayer::State state = player->getState();

    if (state == VideoPlayer::Playing) {
        playBtn->setText("暂停");
    } else if (state == VideoPlayer::Paused) {
        playBtn->setText("播放");
    } else if (state == VideoPlayer::Stopped) {
        playBtn->setText("播放");
        playBtn->setEnabled(false);
        stopBtn->setEnabled(false);
        muteBtn->setEnabled(false);
        subtitlesBtn->setEnabled(false);
        currentSlider->setEnabled(false);
        volumnSlider->setEnabled(false);
        durationLabel->setText(getTimeText(0));
        currentSlider->setValue(0);
    }
}

/**
 * @brief 停止按钮点击槽
 */
void MainWindow::on_stopBtn_clicked() {
    _player->stop();
}

/**
 * @brief 打开文件按钮点击槽
 *
 * 显示文件对话框，选择多媒体文件并播放。
 */
void MainWindow::on_openFileBtn_clicked() {
    QString filename = QFileDialog::getOpenFileName(nullptr,
                                                    "选择多媒体文件",
                                                    FILEPATH,
                                                    "多媒体文件 (*.mp4 *.avi *.mkv *.mp3 *.aac *.mov *.flv *.wmv)");
    if (filename.isEmpty()) return;

    if (_player->getState() != VideoPlayer::Stopped) {
        _player->stop();
    }

    _player->setFilename(filename);
    currentMediaPath_ = filename;
    videoWidget->setCurrentVideoFile(filename);
    _player->play();

    if (isVideoFile(filename)) {
        addVideoToPlaylist(filename);
    }
}

/**
 * @brief 进度条值改变槽
 * @param value 新值
 *
 * 更新当前时间标签。
 */
void MainWindow::on_currentSlider_valueChanged(int value) {
    currentLabel->setText(getTimeText(value));
}

/**
 * @brief 音量条值改变槽
 * @param value 新音量值
 *
 * 更新音量标签并设置播放器音量。
 */
void MainWindow::on_volumnSlider_valueChanged(int value) {
    volumnLabel->setText(QString("%1").arg(value));
    _player->setVolumn(value);
}

/**
 * @brief 播放/暂停按钮点击槽
 */
void MainWindow::on_playBtn_clicked() {
    VideoPlayer::State state = _player->getState();
    if (state == VideoPlayer::Playing) {
        _player->pause();
    } else {
        _player->play();
    }
}

/**
 * @brief 格式化时间显示
 * @param value 时间（秒）
 * @return 格式化为 HH:MM:SS 的字符串
 */
QString MainWindow::getTimeText(int value) {
    QString h = QString("0%1").arg(value / 3600).right(2);
    QString m = QString("0%1").arg((value / 60) % 60).right(2);
    QString s = QString("0%1").arg(value % 60).right(2);
    return QString("%1:%2:%3").arg(h).arg(m).arg(s);
}

/**
 * @brief 静音按钮点击槽
 */
void MainWindow::on_muteBtn_clicked() {
    if (_player->isMute()) {
        _player->setMute(false);
        muteBtn->setText("静音");
    } else {
        _player->setMute(true);
        muteBtn->setText("开音");
    }
}

void MainWindow::exportSubtitleFile(SubtitleFormat format) {
    if (currentMediaPath_.isEmpty()) {
        showMessage(tr("提示"), tr("请先打开媒体文件"), QMessageBox::Warning);
        return;
    }

    QFileInfo vInfo(currentMediaPath_);
    QString defaultSrt = vInfo.path() + "/" + vInfo.baseName() + ".srt";

    if (!QFile::exists(defaultSrt)) {
        ErrorHandler::instance().logError(ErrorCode::ExportNoSubtitle);
        showMessage(tr("未找到字幕文件"),
                    ErrorHandler::instance().formatUserMessage(ErrorCode::ExportNoSubtitle),
                    QMessageBox::Warning);
        return;
    }

    QString ext = SubtitleConverter::formatExtension(format);
    QString filter = QString("%1 字幕文件 (*.%2)").arg(SubtitleConverter::formatName(format), ext);
    QString defaultOutput = vInfo.path() + "/" + vInfo.baseName() + "." + ext;

    QString outputPath = QFileDialog::getSaveFileName(this, tr("导出%1字幕").arg(SubtitleConverter::formatName(format)),
                                                       defaultOutput, filter);
    if (outputPath.isEmpty()) return;

    bool ok;
    if (format == SubtitleFormat::SRT) {
        if (QFile::exists(outputPath)) QFile::remove(outputPath);
        ok = QFile::copy(defaultSrt, outputPath);
    } else {
        ok = SubtitleConverter::convert(defaultSrt, outputPath, format);
    }

    if (ok) {
        showMessage(tr("完成"),
            tr("%1 字幕已导出到：\n%2").arg(SubtitleConverter::formatName(format), outputPath));
    } else {
        ErrorHandler::instance().logError(ErrorCode::ExportFileWriteFailed);
        showMessage(tr("导出失败"),
                    ErrorHandler::instance().formatUserMessage(ErrorCode::ExportFileWriteFailed),
                    QMessageBox::Critical);
    }
}

void MainWindow::onExportSoftSubtitle() {
    exportSubtitle(ExportMode::SoftSubtitle);
}

void MainWindow::onExportHardSubtitle() {
    exportSubtitle(ExportMode::HardSubtitle);
}

void MainWindow::onExportBoth() {
    exportSubtitle(ExportMode::Both);
}

void MainWindow::exportSubtitle(ExportMode mode) {
    if (currentMediaPath_.isEmpty()) {
        showMessage(tr("提示"), tr("请先打开媒体文件"), QMessageBox::Warning);
        return;
    }

    QFileInfo vInfo(currentMediaPath_);
    QString baseName = vInfo.baseName();
    QString dir = vInfo.path();
    QString defaultSrt = dir + "/" + baseName + ".srt";

    if (!QFile::exists(defaultSrt)) {
        ErrorHandler::instance().logError(ErrorCode::ExportNoSubtitle);
        showMessage(tr("未找到字幕文件"),
                    ErrorHandler::instance().formatUserMessage(ErrorCode::ExportNoSubtitle),
                    QMessageBox::Warning);
        return;
    }

    QString outputPath;
    if (mode == ExportMode::SoftSubtitle) {
        outputPath = dir + "/" + baseName + "_soft.mkv";
    } else if (mode == ExportMode::HardSubtitle) {
        outputPath = dir + "/" + baseName + "_hard.mp4";
    } else {
        outputPath = dir + "/" + baseName + "_both.mkv";
    }

    outputPath = QFileDialog::getSaveFileName(this, tr("选择输出路径"), outputPath);
    if (outputPath.isEmpty()) return;

    bool wasPlaying = (_player->getState() == VideoPlayer::Playing);
    wasPlayingBeforeExport_ = wasPlaying;
    if (wasPlaying) {
        _player->pause();
    }

    if (exportThread_) {
        exportThread_->quit();
        exportThread_->wait();
        delete exportThread_;
        exportThread_ = nullptr;
    }
    if (subtitleEmbedder_) {
        subtitleEmbedder_->deleteLater();
        subtitleEmbedder_ = nullptr;
    }

    subtitleEmbedder_ = new SubtitleEmbedder();

    exportThread_ = new QThread(this);
    subtitleEmbedder_->moveToThread(exportThread_);

    if (subtitleProgress_) {
        subtitleProgress_->deleteLater();
        subtitleProgress_ = nullptr;
    }

    subtitleProgress_ = new QProgressDialog(this);
    subtitleProgress_->setWindowTitle(tr("正在导出字幕"));
    subtitleProgress_->setLabelText(tr("准备中..."));
    subtitleProgress_->setRange(0, 0);
    subtitleProgress_->setWindowModality(Qt::NonModal);
    subtitleProgress_->setMinimumDuration(0);
    subtitleProgress_->show();

    connect(subtitleEmbedder_, &SubtitleEmbedder::progressChanged,
            this, &MainWindow::onExportProgress, Qt::UniqueConnection);
    connect(subtitleEmbedder_, &SubtitleEmbedder::exportFinished,
            this, &MainWindow::onExportFinished, Qt::UniqueConnection);
    connect(subtitleEmbedder_, &SubtitleEmbedder::exportFailed,
            this, &MainWindow::onExportFailed, Qt::UniqueConnection);

    connect(subtitleEmbedder_, &SubtitleEmbedder::exportFinished,
            exportThread_, &QThread::quit);
    connect(subtitleEmbedder_, &SubtitleEmbedder::exportFailed,
            exportThread_, &QThread::quit);
    connect(exportThread_, &QThread::finished,
            subtitleEmbedder_, &QObject::deleteLater);
    connect(exportThread_, &QThread::finished,
            exportThread_, &QObject::deleteLater);

    QString videoPath = currentMediaPath_;
    connect(exportThread_, &QThread::started, subtitleEmbedder_,
            [this, defaultSrt, outputPath, mode, videoPath]() {
                subtitleEmbedder_->exportSubtitle(defaultSrt, outputPath, mode, videoPath);
            });

    exportThread_->start();
}

void MainWindow::onExportProgress(int current, int total, const QString &status) {
    if (!subtitleProgress_) return;
    if (total > 0) {
        subtitleProgress_->setRange(0, total);
        subtitleProgress_->setValue(current);
    }
    subtitleProgress_->setLabelText(status);
}

void MainWindow::onExportFinished(const QString &outputPath) {
    if (wasPlayingBeforeExport_ && _player->getState() == VideoPlayer::Paused) {
        _player->play();
        wasPlayingBeforeExport_ = false;
    }
    if (subtitleProgress_) {
        subtitleProgress_->deleteLater();
        subtitleProgress_ = nullptr;
    }
    showMessage(tr("完成"), tr("字幕导出成功：\n%1").arg(outputPath));
}

void MainWindow::onExportFailed(const QString &error) {
    if (wasPlayingBeforeExport_ && _player->getState() == VideoPlayer::Paused) {
        _player->play();
        wasPlayingBeforeExport_ = false;
    }
    if (subtitleProgress_) {
        subtitleProgress_->deleteLater();
        subtitleProgress_ = nullptr;
    }
    ErrorHandler::instance().logError(ErrorCode::ExportFfmpegFailed, error);
    showMessage(tr("导出失败"),
                ErrorHandler::instance().formatUserMessage(ErrorCode::ExportFfmpegFailed, error),
                QMessageBox::Critical);
}

void MainWindow::applyTheme() {
    QString qss = R"(
        /* ===== 全局基础样式 ===== */
        QWidget {
            font-family: "Microsoft YaHei", "Segoe UI", "PingFang SC", sans-serif;
            font-size: 13px;
        }

        QMainWindow {
            background-color: #1a1a2e;
        }

        /* ===== 主容器 ===== */
        #mainWidget, QWidget#centralWidget {
            background-color: #1a1a2e;
        }

        /* ===== 视频区域 ===== */
        VideoWidget {
            background-color: #000000;
            border: none;
        }

        /* ===== 按钮通用样式 ===== */
        QPushButton {
            background-color: #16213e;
            color: #e0e0e0;
            border: 1px solid #0f3460;
            border-radius: 4px;
            padding: 4px 12px;
            min-height: 22px;
            font-size: 13px;
        }
        QPushButton:hover {
            background-color: #0f3460;
            border-color: #533483;
        }
        QPushButton:pressed {
            background-color: #533483;
            border-color: #e94560;
        }
        QPushButton:disabled {
            background-color: #0d1b2a;
            color: #4a5568;
            border-color: #1a1a2e;
        }

        /* ===== 播放/停止按钮特殊样式 ===== */
        QPushButton#playBtn, QPushButton#stopBtn {
            background-color: #0f3460;
            font-weight: bold;
            min-width: 60px;
        }
        QPushButton#playBtn:hover, QPushButton#stopBtn:hover {
            background-color: #533483;
        }

        /* ===== 打开文件按钮 ===== */
        QPushButton#openFileBtn {
            background-color: #e94560;
            color: #ffffff;
            font-weight: bold;
            border-color: #e94560;
        }
        QPushButton#openFileBtn:hover {
            background-color: #c81e45;
            border-color: #c81e45;
        }
        QPushButton#openFileBtn:pressed {
            background-color: #a3153a;
        }

        /* ===== 字幕按钮 ===== */
        QPushButton#subtitlesBtn {
            background-color: #533483;
            color: #ffffff;
            border-color: #533483;
            min-width: 90px;
        }
        QPushButton#subtitlesBtn:hover {
            background-color: #6a4c9c;
            border-color: #6a4c9c;
        }

        /* ===== 播放列表按钮 ===== */
        QPushButton#playlistBtn {
            background-color: #0f3460;
            min-width: 80px;
        }
        QPushButton#playlistBtn:hover {
            background-color: #533483;
        }

        /* ===== 静音按钮 ===== */
        QPushButton#muteBtn {
            padding: 4px 8px;
            min-width: 40px;
            min-height: 22px;
            font-size: 12px;
        }

        /* ===== 滑块样式 ===== */
        QSlider::groove:horizontal {
            border: none;
            height: 6px;
            background: #16213e;
            border-radius: 3px;
        }
        QSlider::handle:horizontal {
            background: #e94560;
            border: none;
            width: 14px;
            height: 14px;
            margin: -5px 0;
            border-radius: 7px;
        }
        QSlider::handle:horizontal:hover {
            background: #ff6b81;
        }
        QSlider::sub-page:horizontal {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:0,
                stop:0 #e94560, stop:1 #533483);
            border-radius: 3px;
        }
        QSlider::add-page:horizontal {
            background: #16213e;
            border-radius: 3px;
        }
        QSlider::groove:horizontal:disabled {
            background: #0d1b2a;
        }
        QSlider::handle:horizontal:disabled {
            background: #4a5568;
        }

        /* ===== 标签样式 ===== */
        QLabel {
            color: #c0c0c0;
            background: transparent;
            border: none;
            font-size: 13px;
        }
        QLabel#currentLabel, QLabel#durationLabel, QLabel#timeSplitLabel {
            color: #e0e0e0;
            font-family: "Consolas", "Courier New", monospace;
            font-size: 13px;
            min-width: 65px;
        }
        QLabel#timeSplitLabel {
            min-width: 10px;
        }
        QLabel#volumnLabel {
            color: #e0e0e0;
            font-family: "Consolas", "Courier New", monospace;
            min-width: 25px;
        }

        /* ===== 播放列表容器 ===== */
        QWidget#playlistWidget {
            background-color: #16213e;
            border-left: 1px solid #0f3460;
        }

        /* ===== 列表控件 ===== */
        QListWidget {
            background-color: #0f1a2e;
            color: #d0d0d0;
            border: 1px solid #0f3460;
            border-radius: 6px;
            padding: 4px;
            outline: none;
            font-size: 13px;
        }
        QListWidget::item {
            padding: 6px 8px;
            border-radius: 4px;
            margin: 1px 0px;
        }
        QListWidget::item:selected {
            background-color: #0f3460;
            color: #ffffff;
        }
        QListWidget::item:hover:!selected {
            background-color: #1a2744;
        }

        /* ===== 播放列表按钮 ===== */
        QPushButton#addFilesBtn, QPushButton#selectDirBtn,
        QPushButton#removeSelectedBtn, QPushButton#clearListBtn {
            padding: 5px 10px;
            font-size: 12px;
            min-height: 26px;
        }
        QPushButton#addFilesBtn {
            background-color: #0f3460;
            border-color: #1a4a8a;
        }
        QPushButton#addFilesBtn:hover { background-color: #1a4a8a; }
        QPushButton#selectDirBtn {
            background-color: #0f3460;
            border-color: #1a4a8a;
        }
        QPushButton#selectDirBtn:hover { background-color: #1a4a8a; }
        QPushButton#removeSelectedBtn {
            background-color: #3d1a1a;
            border-color: #6b2020;
        }
        QPushButton#removeSelectedBtn:hover { background-color: #6b2020; }
        QPushButton#clearListBtn {
            background-color: #3d1a1a;
            border-color: #6b2020;
        }
        QPushButton#clearListBtn:hover { background-color: #6b2020; }

        /* ===== 一键生成字幕按钮 ===== */
        QPushButton#listSubtitleBtn {
            background-color: #e94560;
            color: #ffffff;
            font-weight: bold;
            border-color: #e94560;
            padding: 8px 16px;
            min-height: 32px;
        }
        QPushButton#listSubtitleBtn:hover {
            background-color: #c81e45;
            border-color: #c81e45;
        }
        QPushButton#listSubtitleBtn:pressed {
            background-color: #a3153a;
        }

        /* ===== 菜单样式 ===== */
        QMenu {
            background-color: #16213e;
            color: #e0e0e0;
            border: 1px solid #0f3460;
            border-radius: 8px;
            padding: 6px 0px;
        }
        QMenu::item {
            padding: 8px 32px 8px 20px;
            border-radius: 4px;
            margin: 2px 6px;
        }
        QMenu::item:selected {
            background-color: #0f3460;
        }
        QMenu::separator {
            height: 1px;
            background: #0f3460;
            margin: 4px 12px;
        }
        QMenu::indicator {
            width: 14px;
            height: 14px;
        }

        /* ===== 状态栏 ===== */
        QStatusBar {
            background-color: #0d1b2a;
            color: #a0b0d0;
            font-size: 12px;
            border-top: 1px solid #0f3460;
            padding: 2px 8px;
        }
        QStatusBar QLabel {
            color: #a0b0d0;
            font-size: 12px;
        }

        /* ===== 进度对话框 ===== */
        QProgressDialog {
            background-color: #16213e;
            color: #e0e0e0;
        }
        QProgressDialog QLabel {
            color: #e0e0e0;
            font-size: 13px;
        }
        QProgressDialog QPushButton {
            background-color: #0f3460;
            color: #e0e0e0;
            border: 1px solid #1a4a8a;
            border-radius: 6px;
            padding: 6px 20px;
            min-width: 70px;
        }
        QProgressDialog QPushButton:hover {
            background-color: #1a4a8a;
        }
        QProgressBar {
            border: 1px solid #0f3460;
            border-radius: 4px;
            background-color: #0d1b2a;
            text-align: center;
            color: #e0e0e0;
            min-height: 18px;
        }
        QProgressBar::chunk {
            background: qlineargradient(x1:0, y1:0, x2:1, y2:0,
                stop:0 #e94560, stop:1 #533483);
            border-radius: 3px;
        }

        /* ===== 消息框 ===== */
        QMessageBox {
            background-color: #16213e;
        }
        QMessageBox QLabel {
            color: #e0e0e0;
            font-size: 13px;
        }
        QMessageBox QLabel#qt_msgbox_label {
            color: #e0e0e0;
            font-size: 13px;
            min-width: 320px;
        }
        QMessageBox QLabel#qt_msgboxex_icon_label {
            min-width: 0px;
            min-height: 0px;
            max-width: 40px;
            max-height: 40px;
            margin-right: 8px;
        }
        QMessageBox QPushButton {
            background-color: #0f3460;
            color: #e0e0e0;
            border: 1px solid #1a4a8a;
            border-radius: 4px;
            padding: 5px 20px;
            min-width: 70px;
        }
        QMessageBox QPushButton:hover {
            background-color: #1a4a8a;
        }

        /* ===== 对话框通用 ===== */
        QDialog {
            background-color: #16213e;
            color: #e0e0e0;
        }

        /* ===== 输入框 ===== */
        QLineEdit {
            background-color: #0d1b2a;
            color: #e0e0e0;
            border: 1px solid #0f3460;
            border-radius: 4px;
            padding: 5px 8px;
            selection-background-color: #533483;
        }
        QLineEdit:focus {
            border-color: #e94560;
        }

        /* ===== 下拉框 ===== */
        QComboBox {
            background-color: #0d1b2a;
            color: #e0e0e0;
            border: 1px solid #0f3460;
            border-radius: 4px;
            padding: 5px 8px;
            min-height: 24px;
        }
        QComboBox:hover {
            border-color: #533483;
        }
        QComboBox::drop-down {
            subcontrol-origin: padding;
            subcontrol-position: top right;
            width: 20px;
            border-left: 1px solid #0f3460;
            border-radius: 0px;
        }
        QComboBox::down-arrow {
            image: url(:/icons/down-arrow.svg);
            width: 12px;
            height: 8px;
        }
        QComboBox::down-arrow:hover {
            image: url(:/icons/down-arrow.svg);
        }
        QComboBox QAbstractItemView {
            background-color: #16213e;
            color: #e0e0e0;
            border: 1px solid #0f3460;
            selection-background-color: #0f3460;
            selection-color: #ffffff;
            outline: none;
        }

        /* ===== 复选框 ===== */
        QCheckBox {
            color: #e0e0e0;
            spacing: 8px;
        }
        QCheckBox::indicator {
            width: 18px;
            height: 18px;
            border-radius: 4px;
            border: 2px solid #0f3460;
            background-color: #0d1b2a;
        }
        QCheckBox::indicator:checked {
            background-color: #e94560;
            border-color: #e94560;
        }
        QCheckBox::indicator:hover {
            border-color: #533483;
        }

        /* ===== 分组框 ===== */
        QGroupBox {
            color: #a0b0d0;
            border: 1px solid #0f3460;
            border-radius: 6px;
            margin-top: 12px;
            padding-top: 16px;
            font-weight: bold;
        }
        QGroupBox::title {
            subcontrol-origin: margin;
            subcontrol-position: top left;
            padding: 2px 10px;
            color: #e94560;
        }

        /* ===== 表单布局标签 ===== */
        QFormLayout QLabel {
            color: #a0b0d0;
        }

        /* ===== 按钮框 ===== */
        QDialogButtonBox QPushButton {
            background-color: #0f3460;
            color: #e0e0e0;
            border: 1px solid #1a4a8a;
            border-radius: 6px;
            padding: 6px 20px;
            min-width: 80px;
        }
        QDialogButtonBox QPushButton:hover {
            background-color: #1a4a8a;
        }

        /* ===== 滚动条 ===== */
        QScrollBar:vertical {
            background: #0d1b2a;
            width: 10px;
            border-radius: 5px;
        }
        QScrollBar::handle:vertical {
            background: #0f3460;
            border-radius: 5px;
            min-height: 30px;
        }
        QScrollBar::handle:vertical:hover {
            background: #533483;
        }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
            height: 0px;
        }
        QScrollBar:horizontal {
            background: #0d1b2a;
            height: 10px;
            border-radius: 5px;
        }
        QScrollBar::handle:horizontal {
            background: #0f3460;
            border-radius: 5px;
            min-width: 30px;
        }
        QScrollBar::handle:horizontal:hover {
            background: #533483;
        }
        QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
            width: 0px;
        }

        /* ===== 工具提示 ===== */
        QToolTip {
            background-color: #16213e;
            color: #e0e0e0;
            border: 1px solid #533483;
            border-radius: 4px;
            padding: 4px 8px;
            font-size: 12px;
        }

        /* ===== SpinBox ===== */
        QSpinBox, QDoubleSpinBox {
            background-color: #0d1b2a;
            color: #e0e0e0;
            border: 1px solid #0f3460;
            border-radius: 4px;
            padding: 4px 8px;
        }
        QSpinBox:focus, QDoubleSpinBox:focus {
            border-color: #e94560;
        }

        /* ===== 文件对话框 ===== */
        QFileDialog {
            background-color: #16213e;
        }
        QFileDialog QLabel {
            color: #e0e0e0;
        }
        QFileDialog QPushButton {
            background-color: #0f3460;
            color: #e0e0e0;
            border: 1px solid #1a4a8a;
            border-radius: 6px;
            padding: 6px 16px;
        }
        QFileDialog QPushButton:hover {
            background-color: #1a4a8a;
        }
        QFileDialog QTreeView, QFileDialog QListView {
            background-color: #0d1b2a;
            color: #e0e0e0;
            border: 1px solid #0f3460;
            selection-background-color: #0f3460;
        }
        QFileDialog QComboBox {
            background-color: #0d1b2a;
            color: #e0e0e0;
            border: 1px solid #0f3460;
        }
    )";

    qApp->setStyleSheet(qss);

    openFileBtn->setObjectName("openFileBtn");
    playBtn->setObjectName("playBtn");
    stopBtn->setObjectName("stopBtn");
    muteBtn->setObjectName("muteBtn");
    subtitlesBtn->setObjectName("subtitlesBtn");
    playlistBtn->setObjectName("playlistBtn");
    currentLabel->setObjectName("currentLabel");
    timeSplitLabel->setObjectName("timeSplitLabel");
    durationLabel->setObjectName("durationLabel");
    volumnLabel->setObjectName("volumnLabel");
    addFilesBtn->setObjectName("addFilesBtn");
    selectDirBtn->setObjectName("selectDirBtn");
    removeSelectedBtn->setObjectName("removeSelectedBtn");
    clearListBtn->setObjectName("clearListBtn");
    listSubtitleBtn->setObjectName("listSubtitleBtn");
    playlistWidget->setObjectName("playlistWidget");

    volumnSlider->setMaximumWidth(100);
    volumnSlider->setMinimumWidth(60);

    videoWidget->setMinimumHeight(300);
}

void MainWindow::showMessage(const QString& title, const QString& text, QMessageBox::Icon icon) {
    QMessageBox msgBox(this);
    msgBox.setWindowTitle(title);
    msgBox.setText(text);
    msgBox.setIcon(icon);
    msgBox.setIconPixmap(QPixmap());

    QGridLayout* layout = qobject_cast<QGridLayout*>(msgBox.layout());
    if (layout) {
        layout->setColumnMinimumWidth(0, 0);
        layout->setHorizontalSpacing(12);
        layout->setContentsMargins(18, 18, 18, 12);
    }

    QLabel* textLabel = msgBox.findChild<QLabel*>(QStringLiteral("qt_msgbox_label"));
    if (textLabel) {
        textLabel->setWordWrap(true);
        textLabel->setMinimumWidth(320);
        textLabel->setMaximumWidth(560);
    }

    msgBox.exec();
}

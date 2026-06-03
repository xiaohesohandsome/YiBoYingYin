# 奕播影音 YiBoYingYin

基于 Qt6 + FFmpeg + whisper.cpp 的视频字幕生成与翻译工具。支持自动语音识别（ASR）、多引擎翻译、字幕嵌入视频等功能。

## 功能特性

- **语音识别** — 集成 whisper.cpp (支持 CUDA 加速)，自动从视频/音频生成字幕
- **多引擎翻译** — 支持百度翻译、腾讯云翻译、本地 CTranslate2 离线翻译
- **字幕嵌入** — 将字幕硬编码到视频中，支持 SRT/VTT 格式
- **批量处理** — 支持批量视频字幕生成与翻译
- **音频预处理** — 自动降噪、分段，提升识别准确率

## 系统要求

| 组件 | 要求 |
|------|------|
| 操作系统 | Windows 10/11 64-bit |
| 显卡 (可选) | NVIDIA GPU (CUDA) 用于加速 whisper 推理 |
| Python (可选) | 3.10–3.12，仅本地翻译模式需要 |

## 快速使用

1. 从 [Releases](../../releases) 页面下载 `YiBoyingyin_v1.0_portable.zip`
2. 解压到任意目录，双击 `YiBoyingyin.exe` 运行
3. 下载 Whisper 模型（必选），参考 [使用说明](使用说明.txt)
4. 配置翻译服务（可选），支持在线 API 或本地离线翻译

> 详细配置说明见压缩包内的 `使用说明.txt` 或 `使用说明.docx`

## 模型下载

Whisper 模型从以下地址下载（选择其一）：

- [Hugging Face](https://huggingface.co/ggerganov/whisper.cpp) （官方，需科学上网）
- 百度网盘: `https://pan.baidu.com/s/1x5YPlb8xNZvIS-Rhgx1BbA?pwd=tq22` 提取码: `tq22`

推荐模型：`ggml-medium.bin`（1.5 GB，平衡速度与质量）

## 从源码构建

### 依赖

- Qt 6.5+ (MSVC2022 64-bit)
- CMake 3.16+
- Visual Studio 2022
- [FFmpeg](https://ffmpeg.org/download.html) (shared libraries)
- [SDL2](https://www.libsdl.org/) (development libraries)

### 构建步骤

```bash
# 1. 克隆仓库（含子模块）
git clone --recursive https://github.com/xiaohesohandsome/YiBoYingYin.git
cd YiBoYingYin

# 2. 准备第三方库
#    - 将 FFmpeg 开发包解压到 ffmpeg/ (include/ 和 lib/)
#    - 将 SDL2 开发包解压到 SDL/ (include/ 和 lib/x64/)
#    - SDL2.dll 和 FFmpeg DLL 放到对应目录

# 3. 使用 VS2022 开发者命令行配置构建
cmake -G "NMake Makefiles JOM" ^
  -DCMAKE_BUILD_TYPE=Release ^
  -DCMAKE_PREFIX_PATH="D:/Qt/6.8.3/msvc2022_64" ^
  -B build/Release

cmake --build build/Release --config Release

# 4. 打包（可选）
windeployqt build/Release/YiBoyingyin.exe --release --compiler-runtime
```

## 项目结构

```
YiBoYingYin/
├── main.cpp                     # 入口
├── mainwindow.h/cpp             # 主窗口
├── videoplayer.h/cpp            # 播放器核心
├── videoplayer_audio.cpp        # 音频解码 (FFmpeg)
├── videoplayer_video.cpp        # 视频解码 (FFmpeg + SDL2)
├── whispersubtitle.h/cpp        # Whisper 语音识别封装
├── translationmanager.h/cpp     # 翻译管理 (百度/腾讯/本地)
├── localtranslator.h/cpp        # 本地翻译进程管理
├── subtitleembedder.h/cpp       # 字幕嵌入
├── subtitleconverter.h/cpp      # 字幕格式转换
├── subtitlebatchworker.h/cpp    # 批处理
├── audiopreprocessor.h/cpp      # 音频预处理
├── errorhandler.h/cpp           # 错误处理
├── local_translate.py           # 本地翻译 Python 脚本
├── resources.qrc                # Qt 资源文件
├── CMakeLists.txt               # 构建配置
├── ffmpeg/                      # FFmpeg 头文件和库 (需自行下载)
├── SDL/                         # SDL2 头文件和库 (需自行下载)
├── whisper/                     # whisper.cpp 子模块
├── icons/                       # 图标资源
└── 使用说明.txt                  # 用户使用说明
```

## 许可证

本项目代码采用 [MIT License](LICENSE)。

依赖库的许可证：
- [Qt](https://www.qt.io/licensing/) — LGPL v3 / GPL v3
- [FFmpeg](https://ffmpeg.org/legal.html) — LGPL / GPL
- [SDL2](https://www.libsdl.org/license.php) — zlib License
- [whisper.cpp](https://github.com/ggerganov/whisper.cpp) — MIT License
- [CTranslate2](https://github.com/OpenNMT/CTranslate2) — MIT License

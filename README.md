# PhotoLib

PhotoLib 是一款面向 Windows 的本地图片管理软件（界面参考 macOS「照片」App）。**原图留在本地原目录，不强制移动或复制**；通过 SQLite 索引提供按时间浏览、逻辑相簿、文件夹、收藏、标签与本地离线人脸聚类。

技术栈：Qt 6.8.3 (QML / Qt Quick) + C++17 (MinGW 13.1) + SQLite (WAL) + ONNX Runtime（SCRFD + ArcFace 离线模型内置）。

## 下载即用

前往 [GitHub Releases](https://github.com/1542301924/photolib/releases) 下载最新版本：

| 文件 | 说明 |
| --- | --- |
| `PhotoLib.exe` | 单文件免安装版（约 44 MB）。首次启动会将运行时自解压到 `%LOCALAPPDATA%\PhotoLib\runtime_<hash>`，之后直接运行 |
| `PhotoLib-Setup.exe` | NSIS 安装包（每用户安装到 `%LOCALAPPDATA%\Programs\PhotoLib`，无需管理员权限，含卸载程序） |

系统要求：Windows 10 / 11 64 位。

## 功能特性

- **时间线浏览**：按年 / 月 / 全部照片分层浏览，支持明 / 暗主题切换。
- **不破坏原图**：原图保留在本地文件夹；「从图库移除」只删除索引记录（经二次确认），**不会删除或移动磁盘上的原图和文件夹**。已用全目录文件路径 + 大小 + SHA-256 快照自动化测试验证（`PhotoLibRemoveSafetyTests`）。
- **整理方式**：逻辑相簿（含树状嵌套）、来源文件夹、收藏、标签。
- **格式支持**：JPEG / PNG 等常见格式，以及 HEIC（libheif 静态解码）和相机 RAW（LibRaw）。
- **本地离线人脸聚类**：内置 `scrfd.onnx`（人脸检测）与 `arcface_mbf.onnx`（特征提取），全部在本机 CPU 推理，不上传任何照片。
- **字体大小可调**：默认 115%，支持顶栏 `Aa` 菜单、设置页滑块/五档预设（85%–150%）以及快捷键 `Ctrl+=` / `Ctrl+-` / `Ctrl+0`，重启后保留设置。
- **照片查看器与信息面板**：大图预览、缩放、EXIF 信息查看等。

## 界面预览

| 年度 / 时间线 | 照片网格（暗色） | 大图查看器 |
| --- | --- | --- |
| ![年度视图](docs/screenshots/year_light.png) | ![暗色网格](docs/screenshots/all_dark.png) | ![查看器](docs/screenshots/viewer.png) |

## 数据保存位置与隐私

- **图库数据目录**：默认在程序所在目录下的 `data/`（便携模式，包含 `photolib.sqlite` 数据库、缩略图缓存和界面设置）。若该目录不可写（例如放在需要管理员权限的目录），自动回退到 `%LOCALAPPDATA%\PhotoLib\data`。
- **界面设置**：保存在 `<data>/PhotoLib/PhotoLib.ini`（如字体缩放 `ui/fontScale`）。
- **卸载行为**：卸载程序只清理程序文件；可选择是否删除安装目录下的 `data` 文件夹，**不会触碰用户原始照片所在文件夹**。静默卸载默认保留 `data`。
- **隐私**：照片索引、人脸特征与缩略图全部保存在本机，无云端上传。

## 从源码构建

### 依赖

1. Windows 10/11 x64 + MinGW 13.1（Qt 自带 `Tools/mingw1310_64`）。
2. Qt **6.8.3** MinGW 64-bit（组件：Core, Gui, Qml, Quick, QuickControls2, Sql, Concurrent, Test）及 Qt Tools 的 CMake、Ninja。
3. 静态编解码库：`libheif`、`libde265`、`LibRaw`、`libjpeg`（`.a` 与头文件放在同一前缀目录，通过 `CODECS_PREFIX` 指定）。
4. ONNX Runtime Windows x64 原生库（提供 `onnxruntime.dll`；头文件已包含在 `third_party/onnxruntime`）。
5. （可选）NSIS 3.x：用于生成安装包。

### 配置与编译

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="E:/Dev/Qt/6.8.3/mingw_64" \
  -DCODECS_PREFIX="E:/Dev/deps/install" \
  -DONNXRUNTIME_DLL="E:/Dev/deps/ort/runtimes/win-x64/native/onnxruntime.dll"

cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

> 默认路径按 `E:\Dev\...` 预置；如果环境不同，可通过 `-DCMAKE_PREFIX_PATH=...`、`-DCODECS_PREFIX=...`、`-DONNXRUNTIME_DLL=...` 指定，或用环境变量覆盖打包脚本路径。

### 一键打包（单文件版 + NSIS 安装包）

先确保 `build/` 已按上面配置完成，且至少执行过一次 `windeployqt` 将 Qt 运行库部署到 `dist/stage/`（`dist/stage` 需包含 Qt6 DLL、QML 插件与 `platforms/` 等）。

```bash
python tools/package_all.py
```

产物输出到 `release/`：

- `release/PhotoLib.exe`：单文件免安装版（`tools/build_single_file.py` 将 `dist/stage` 压入 ZIP 并链接静态引导器 `src/bootstrap/Bootstrap.cpp`）。
- `release/PhotoLib-Setup.exe`：NSIS 安装包（`installer/photolib.nsi`）。

打包脚本支持以下环境变量覆盖本机工具路径：

| 环境变量 | 默认值 |
| --- | --- |
| `PHOTOLIB_QT_DIR` | `E:\Dev\Qt\6.8.3\mingw_64` |
| `PHOTOLIB_MINGW_DIR` | `E:\Dev\Qt\Tools\mingw1310_64\bin` |
| `PHOTOLIB_CMAKE_DIR` | `E:\Dev\Qt\Tools\CMake_64\bin` |
| `PHOTOLIB_NINJA_DIR` | `E:\Dev\Qt\Tools\Ninja` |
| `PHOTOLIB_NSIS` | `E:\Dev\tools\nsis-portable\nsis-3.10\Bin\makensis.exe` |

## 目录结构

```
src/
  core/         数据库、扫描、解码、EXIF、缩略图、图库控制与路径管理
  models/       Qt 数据模型（年/月/分组/侧边栏相簿）
  face/         离线人脸检测与聚类服务（ONNX Runtime）
  bootstrap/    单文件版自解压启动器（Win32 + 静态 zlib）
qml/            Qt Quick 界面（主题、侧边栏、顶栏、时间线、网格、查看器、弹窗）
assets/         应用图标与内置 ONNX 模型
installer/      NSIS 安装与卸载脚本
tools/          单文件封装与一键打包脚本
tests/          核心单元测试与「移除不误删本地文件」安全测试
docs/           需求与验收记录、README 截图
third_party/    miniz、zlib、onnxruntime C API 头文件
```

## 测试

- `PhotoLibTests`（`tst_core.cpp`）：核心数据库、扫描、EXIF、解码（含 HEIC 颜色保真测试 `testHeicColorFidelity`）等单元测试。
- `PhotoLibRemoveSafetyTests`（`tst_remove_safety.cpp`）：构造含中文嵌套目录、非图片文件、隐藏文件、空目录的测试图库，对整棵目录树做 SHA-256 快照，验证部分移除、重扫找回、全量移除、`removeSource` 均不改动磁盘文件，且数据库无孤儿关联记录。
- 界面与打包验证支持 `--qa-font <dir>` 自动化冒烟模式（字体档位切换、设置页、移除确认弹窗与数据库核对）。

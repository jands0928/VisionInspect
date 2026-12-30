# VisionInspect — 基于 Qt + OpenCV 的零件视觉检测系统

> 一个纯传统视觉（无深度学习依赖）的桌面工业视觉上位机：完成相机标定、像素当量标定、零件尺寸测量、外观缺陷检测、检测记录统计与 CSV 报表，并预留了 RK3568 嵌入式移植路线。

![C++](https://img.shields.io/badge/C%2B%2B-17-blue) ![Qt](https://img.shields.io/badge/Qt-6.8.3-41CD52) ![OpenCV](https://img.shields.io/badge/OpenCV-4.5.5-5C3EE8) ![SQLite](https://img.shields.io/badge/SQLite-3-003B57) ![Platform](https://img.shields.io/badge/Platform-Windows%2011%20x64-lightgrey)

## 目录

- [项目简介](#项目简介)
- [功能一览](#功能一览)
- [界面与工作流](#界面与工作流)
- [技术栈与运行环境](#技术栈与运行环境)
- [编译与运行](#编译与运行)
- [算法说明](#算法说明)
- [数据集与样本制作](#数据集与样本制作)
- [实测结果](#实测结果)
- [工程结构](#工程结构)
- [已知局限与后续计划](#已知局限与后续计划)
- [上传仓库前的注意事项](#上传仓库前的注意事项)
- [License / 致谢](#license--致谢)

---

## 项目简介

**VisionInspect** 是面向计算机视觉 / 嵌入式方向课程与校招的项目实践，围绕「打印的纸面工件（圆片 Ø30 mm / 矩形片 42×28 mm）」构建了一套完整的视觉检测流程：

- 用棋盘格完成相机内参与畸变标定（`findChessboardCornersSB` + `calibrateCamera`）；
- 用标准件（身份证 / 银行卡 / 硬币 / A4）完成像素当量（px/mm）标定，支持手动拖线与**自动识别参照物轮廓**两种方式；
- 基于轮廓、凸包、椭圆/最小外接矩形拟合实现零件尺寸测量与公差判定（OK / NG）；
- 基于纹理能量、二次曲面光照校正、形态学与轮廓缺失特征实现五类表面缺陷检测与标注；
- 用 SQLite 记录每次检测并导出 CSV 报表；
- 界面使用 Qt Widgets + QSS，全部用 C++ 实现，不依赖 Python/PyTorch 等深度学习运行环境。

## 功能一览

| 模块 | 页面 | 主要能力 |
|---|---|---|
| 相机 / 像素标定 | 图像与标定 | 打开图片、摄像头预览、棋盘格标定（内参、畸变、重投影误差）、畸变校正预览、手动画线标定 px/mm、**自动识别参照物轮廓标定 px/mm**、异常比例二次确认 |
| 几何测量 | 几何测量 | 色相走廊 + 低饱和暗区分割工件、凸包后圆/矩形分类、`fitEllipse` 直径 / `minAreaRect` 长宽与倾角、mm 换算、结果表、选中行公差判定 OK/NG、图上标注 |
| 缺陷检测 | 缺陷检测 | 纹理能量定位工件、二次曲面光照校正、暗/亮缺陷提取、轮廓缺失、边界厚暗块、PCA 伸长率等特征；划痕/污点/缺角/小孔/破损五类分类；多缺陷全部标框与处数统计；一键批量评测自带数据集 |
| 检测记录 | 检测记录 | 单张检测自动写入 SQLite、历史表、合格率与缺陷类型统计、UTF-8 BOM CSV 导出、清空记录 |

## 界面与工作流

主窗口为 `QTabWidget` 四页结构：

```
图像与标定 → 几何测量 → 缺陷检测 → 检测记录
```

推荐使用顺序：

1. **图像与标定**
   - 棋盘格标定：添加 `samples/calib/calib_01..10.jpg` → 执行标定 → 查看有效张数 / RMS 重投影误差；可勾选「预览时校正镜头畸变」。
   - 像素当量：打开含参照物的照片（如 `samples/measure/coin_card_01.jpg`）→ 选择参照物（如「身份证/银行卡 长边（85.60 mm）」）→ 点击「自动识别参照物并计算比例」，或手动沿参照物拖线后点「用当前线段计算比例」。
2. **几何测量**：打开同一张测量图 → 自动分割并输出每个工件的类型、主/次尺寸（mm）、圆度或长宽比 → 选中某行输入名义尺寸与公差 → 判定所选行（OK 绿 / NG 红）。
3. **缺陷检测**：打开一张缺陷样本图（或点「评测 samples 目录下的 61 张样本」批量跑）→ 查看红框位置、缺陷处数与中文结论。
4. **检测记录**：切到该页自动刷新，查看统计与明细，可导出 CSV 或清空。

标定结果保存在可执行文件同目录的 `visioninspect.ini`；检测历史保存在同目录的 `visioninspect.db`。

## 技术栈与运行环境

| 组件 | 版本 / 说明 |
|---|---|
| 语言 | C++17 |
| GUI | Qt 6.8.3 Widgets（MinGW 64-bit，Qt Creator 可选） |
| 视觉库 | OpenCV 4.5.5（MinGW x64 构建，含 calib3d / imgproc / imgcodecs / videoio / sql） |
| 数据库 | SQLite（通过 Qt `QSQLITE` 驱动） |
| 构建 | qmake（`VisionInspect.pro`） |
| 测试平台 | Windows 11 x64 |

OpenCV 用到的模块：`core`、`imgproc`、`imgcodecs`、`videoio`、`calib3d`（运行期还依赖 `features2d`、`flann`，`.pro` 中已自动拷贝对应 DLL）。

## 编译与运行

### 1. 准备 OpenCV

下载/解压 OpenCV 4.5.5 MinGW x64 构建（含 `include/`、`x64/mingw/lib`、`x64/mingw/bin`），例如放到：

```
D:/study/OpenCV455/OpenCV-MinGW-Build-OpenCV-4.5.5-x64
```

然后修改 `VisionInspect.pro` 顶部的 `OPENCV_DIR` 指向你自己的路径（若就是上述路径则无需修改）：

```qmake
OPENCV_DIR = D:/study/OpenCV455/OpenCV-MinGW-Build-OpenCV-4.5.5-x64
```

`.pro` 的 post-link 步骤会自动把所需的 `libopencv_*455.dll`、`opencv_videoio_ffmpeg455_64.dll` 拷贝到输出目录 `bin/`，无需手动配置 PATH。

### 2. 编译

**Qt Creator**：打开 `VisionInspect.pro` → 选择 Qt 6.8.3 MinGW 64-bit 套件 → 构建 / 运行。

**命令行（Git Bash）**：

```bash
export PATH="/d/study/Qt/6.8.3/mingw_64/bin:/d/study/Qt/Tools/mingw1310_64/bin:$PATH"
mkdir -p build/Desktop_Qt_6_8_3_MinGW_64_bit_Debug
cd build/Desktop_Qt_6_8_3_MinGW_64_bit_Debug
qmake ../../VisionInspect.pro -spec win32-g++ "CONFIG+=debug" "CONFIG+=qml_debug"
mingw32-make -j4
./bin/VisionInspect.exe
```

可执行文件位于 `build/.../bin/VisionInspect.exe`。

### 3. 运行

双击 `bin/VisionInspect.exe`（或在 Qt Creator 里 Ctrl+R）。首次运行会在 exe 同目录自动创建 `visioninspect.ini`（保存后出现）与 `visioninspect.db`。

## 算法说明

### 1. 相机标定（`calibpage.cpp`）

- 棋盘格模板：10 列 × 14 行方格、每格 19 mm，内角点 **9×13**（`print/棋盘格_纯A4_19mm.pdf`）。
- 大图先缩到最长边 1600 做角点检测；`findChessboardCornersSB` 失败时回退 `findChessboardCorners + cornerSubPix`。
- 内角点两维均奇数，棋盘 180° 对称；统一按首尾角点 y 坐标方向翻转，保证多视角角点顺序一致，避免 RMS 虚高。
- `calibrateCamera` 得到内参矩阵与畸变系数，并按缩放比例还原到原图分辨率；勾选「预览时校正镜头畸变」时调用 `undistort`（先输出到独立 `Mat`，避免 `dst`/`src` 同内存断言）。
- 标定结果保存到 `visioninspect.ini` 的 `[calib]` 段；实测 10 张真实棋盘格照片 RMS ≈ 0.464 px（1600 检测尺度，等价原图约 1.1 px）。

### 2. 像素当量（px/mm）

- **手动线标定**：在图像画布上拖动一条线段（`ImageCanvas`），选参照物长度（1 元 25.00、5 角 20.50、1 角 19.00、身份证长 85.60 / 短 53.98、A4 宽 210 / 高 297，或自定义），`px/mm = 线段像素长度 / 已知毫米数`。比例超出 3~30 时弹窗二次确认，防止选错参照物。
- **自动参照物标定**（推荐）：用与测量页相同的色相走廊分割找到工件轮廓；参照物为硬币类时取最大圆形轮廓的 `fitEllipse` 平均直径，为卡片/A4 时取最大矩形轮廓的 `minAreaRect` 长边或短边。实测 `coin_card_01.jpg` 自动得 11.741 px/mm。

### 3. 几何测量（`measurepage.cpp`）

1. 背景色相估计：取图像四边 4 px 像素的 HSV 色相中位数 `hbg`；
2. 前景分割：`色相偏差 > hueTol` 或 `(S < sThresh && V < vThresh)` 判为工件；对核心前景做 4 px 邻域膨胀内的低饱和像素补全（找补金属高光边缘）；滑块「分割阈值」可调；
3. 轮廓过滤：忽略贴边轮廓、底部 12% 水印区、面积过小/过大区域；
4. 凸包后几何拟合：
   - 长宽比 < 1.2 → 圆形：`fitEllipse` 取长短轴平均值为直径，圆度 = 短轴/长轴；
   - 否则 → 矩形：`minAreaRect` 取长边/短边，记录长宽比与倾角；
5. 按 `px/mm` 换算毫米，结果表显示；选中行输入名义主尺寸与公差 ± 判定 OK/NG，图上绘制轮廓/中心十字/标签（NG 红 / OK 绿）。

### 4. 缺陷检测（`defectdetector.cpp`）

纯传统视觉、无神经网络：

1. **工件定位**：灰度图（最长边 800）做 `GaussianBlur(σ=3)` → 取 abs 高频 → 15×15 均值得到「纹理能量」（印刷网点纹理比纸面平滑背景能量高）→ 阈值 3.0 + 开/闭运算得到工件掩膜 → 最大连通域填充 → 凸包；
2. **轮廓缺失**：`凸包 − 工件掩膜`，开运算去毛刺；统计最大缺失面积比 `missA`、伸长率 `missEl`、缺失区平均残差 `missMeanRes`（缺角露白纸 > 0，边缘墨渍 < 0）；
3. **内部缺陷**：对凸包内缩 6% 的区域做 6 参数二次曲面拟合（迭代 4 次剔除暗缺陷），残差图：
   - 暗缺陷 `resid < -25`；亮缺陷 `resid > 15`；
   - 每个连通域计算面积比、PCA 伸长率、残差峰值、是否贴边（`E2` 强腐蚀区域内/外）；
4. **边界厚暗块**：整个凸包内残差 < -25 后用大核（约 2.2% 工件尺寸）开运算去掉细黑印刷轮廓，剩下的厚块用于检测压在角部的污点；
5. **规则分类**（按优先级）：

```
missA > 0.025                                         → 破损
bdPeak > 80 && bdA > 0.0015 && darkEl < 4             → 污点（边缘墨渍）
小孔：内部小暗点（darkNear=0, darkA≤0.0015, darkEl<4, 峰值条件）
   或贴边小点（darkNear=1, missA<0.001, 峰值 45~90）  → 小孔
missA > 0.0015 的轮廓缺失通道：
   亮细长（missEl>15 且 brightEl>5）或
   （missA<0.006 且 4≤darkEl≤8 且 darkPeak>160）       → 破损
   其余                                                 → 缺角
darkPeak > 80 && darkA > 0.0015：
   darkEl > 8 → 划痕；否则 → 污点
brightA > 0.0002 && brightPeak > 20                    → 缺角
其他                                                    → 正常
```

6. **多缺陷**：同类型所有显著连通域都画红框，标签显示 `NG: CHIP x2`，结果 `defectCount` 记录缺陷处数；
7. **批量评测**：`DefectPage::runBatchEvaluation()` 扫描 `samples/` 下 61 张单件样本，输出 OK 误检 / NG 检出 / 类型正确与平均耗时。

### 5. 检测记录（`inspectiondb.cpp` / `recordspage.cpp`）

- SQLite 表 `records(id, created_at, image, type, name_zh, is_ng, miss_a, dark_a, bright_a)`；
- 每次单张检测自动插入（批量评测不写历史）；
- 记录页顶部统计总数、OK/NG 数、合格率、缺陷分布，可导出带 UTF-8 BOM 的 CSV。

## 数据集与样本制作

`samples/` 目录（**体积约 173 MB，上传仓库前请阅读文末注意事项**）：

| 目录 | 内容 | 数量 |
|---|---|---|
| `samples/calib/` | 打印棋盘格不同角度/距离实拍（1844×4096） | 10 |
| `samples/measure/` | 身份证 + 1 元硬币同框照（2 张）、单独身份证、单独硬币 | 4 |
| `samples/ng_scratch/` | 划痕（黑色记号笔画线） | 10 |
| `samples/ng_stain/` | 污点（墨滴） | 10 |
| `samples/ng_chip/` | 缺角（剪去边缘/角部，圆片+矩形片） | 10 |
| `samples/ng_hole/` | 小孔/麻点 | 10 |
| `samples/ng_tear/` | 破损/裂纹 | 10 |
| `samples/ok/` | 完好件：2 张单件照 + 从整页图裁出的 9 张（另保留整页合影 `ok_sheet_01.jpg`） | 12 |

- 打印模板在 `print/`：`棋盘格_纯A4_19mm.pdf`（标定用）、`缺陷工件模板_纯A4.pdf`（一页 12 件：圆 Ø30 mm / 矩形 42×28 mm，用于裁切制作缺陷样本）；
- 样本准备步骤、拍照要求、命名与 ground truth 表见 `print/样本准备说明.md` 与 `samples/ground_truth.csv`；
- 项目**不需要**额外下载公开数据集；标准件（身份证 85.60×53.98 mm、1 元硬币 Ø25.00 mm、A4 210×297 mm）本身即国标真值。

## 实测结果

> 说明：以下为当前数据集上的自测结果，规则参数在同一批 61 张样本上调整过，属于样本内结果；换新照片应重新留验证集检查泛化。

### 相机标定（10 张实拍棋盘格）

- 有效图像：10/10，角点 117 个/张全部找到；
- 重投影误差 RMS：0.464 px（1600 检测尺度）；
- 内参：fx ≈ 2798.26，fy ≈ 2795.73，cx ≈ 917.74，cy ≈ 2048.57；畸变 k1≈0.211，k2≈-1.455。

### 几何测量（`coin_card_01.jpg`，自动参照物标定）

| 工件 | 实测 | 真值 | 误差 |
|---|---|---|---|
| 身份证（矩形） | 85.60 × 53.96 mm | 85.60 × 53.98 mm | 0 / -0.02 mm |
| 1 元硬币（圆形） | Ø 24.55 mm（圆度 0.977） | Ø 25.00 mm | -0.45 mm（25±0.5 判 OK） |

比例标定：11.741 px/mm；单张测量耗时约 17 ms。

### 缺陷检测（61 张：OK 11 + NG 50）

| 指标 | 结果 |
|---|---|
| OK 误检 | 11/11 判正常（误检 0） |
| NG 检出 | 50/50 全检出（有无缺陷） |
| 类型正确 | 61/61（划痕 10/10、污点 10/10、缺角 10/10、小孔 10/10、破损 10/10） |
| 平均耗时 | 约 180~200 ms/张（缺陷分析工作分辨率最长边 800） |

## 工程结构

```
VisionInspect/
├─ VisionInspect.pro        # qmake 工程；OpenCV 路径、模块链接、运行库 DLL 自动拷贝
├─ main.cpp                 # 入口
├─ mainwindow.h/.cpp/.ui    # 主窗口 + QTabWidget 四页
├─ cvutils.h                # Mat↔QImage、中文路径读写（imdecode/imencode + QFile）
├─ imagecanvas.h/.cpp       # 图像画布：等比显示 + 鼠标拖线取像素长度 + 长度标签
├─ calibpage.h/.cpp/.ui     # 图像与标定页
├─ measurepage.h/.cpp/.ui   # 几何测量页
├─ defectdetector.h/.cpp    # 缺陷检测算法（特征 + 规则，无界面依赖，可单测）
├─ defectpage.h/.cpp/.ui    # 缺陷检测页 + 批量评测
├─ inspectiondb.h/.cpp      # SQLite 检测记录库（单例）
├─ recordspage.h/.cpp/.ui   # 检测记录页
├─ print/                   # 可打印 PDF 模板 + 样本准备说明
├─ samples/                 # 标定 / 测量 / 五类缺陷 / OK 样本（约 173 MB）
├─ 扩展_RK3568移植说明.md    # 嵌入式移植路线存档（暂未实施）
└─ build/.../bin/           # 构建产物 VisionInspect.exe + OpenCV DLL + ini/db
```

源码规模约 4400 行（含 `.ui`）。

## 已知局限与后续计划

- **缺陷规则依赖当前样本**：61/61 为样本内拟合结果；建议增加留出验证集（新拍照片先不调参测试），并补充更多位置/大小/光照的缺陷样本。
- **背景分割**：测量页的色相走廊分割针对彩色背景（黄皮革）效果好；换纯白纸背景时需调整分割阈值或换背景估计方式。
- **几何测量精度**：手机拍摄 + 打印边缘下约 ±0.5 mm；要更高精度需亚像素边缘/圆拟合、更平整的拍摄（正俯拍、均匀光）和卡尺真值标定。
- **缺陷检测是规则基线**：缺角/破损等边界缺陷特征较手工；后续可加小窗口分类器（HOG+SVM / 小 CNN）或公开数据集（DAGM 2007、KolektorSDD2、MVTec AD）做对照实验。
- **RK3568 移植**：资料（OpenCV 4.10 源码、预编译库、工具链）和路线已整理到 `扩展_RK3568移植说明.md`，当前仅 Windows 桌面版。
- **摄像头**：`视频` 页支持素材 640×480 预览；缺陷/测量主流程目前以单张图片为主。

## 上传仓库前的注意事项（重要）

1. **不要提交 `build/`**：里面是 90+ MB 编译产物、`bin/*.dll` 和本机生成的 `visioninspect.ini/db`。请在 `.gitignore` 中忽略（仓库已附带 `.gitignore`）。
2. **不要直接提交 `samples/` 全部内容**：约 173 MB，GitHub 单仓限制/推送慢；且包含**身份证、银行卡、个人物品照片**（隐私），以及你自己的棋盘格/作业样本。
   - 建议：只提交少量脱敏示例（如每类 1~2 张，且删除/替换身份证相关图），大文件放网盘/Git LFS 或用脚本生成；
   - 或者将 `samples/` 加入 `.gitignore`，README 保留数据集说明与模板 PDF，别人可用 `print/` 里的模板自行采集复现。
3. **OpenCV SDK 不进仓库**：`VisionInspect.pro` 里自行配置 `OPENCV_DIR` 指向本地路径即可。
4. 若保留 `print/` 模板 PDF，可一并上传，体积很小（约 150 KB）。
5. 提交前检查 `visioninspect.ini` / `visioninspect.db` 不要误入暂存区。

## License / 致谢

- 第三方：Qt 6.8.3（LGPLv3）、OpenCV 4.5.5（Apache-2.0）、SQLite（Public Domain）。
- 课程资料中的打印模板与样本准备方法由本人整理；样本照片为本人拍摄，仅用于课程项目演示。

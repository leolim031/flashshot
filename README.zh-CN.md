<p align="center"><img src="docs/images/icon.png" width="96" alt=""></p>
<h1 align="center">Flashshot</h1>
<p align="center">
  一个只盯着一个数字做的 Windows 截图工具：按下按键后你要等多久。<br>
  <a href="README.md">English</a> · <b>简体中文</b>
</p>

<table>
  <tr>
    <td align="center"><b>4.8 ms</b><br>按键 → 遮罩出现</td>
    <td align="center"><b>31.9 ms</b><br>按键 → 画面冻结</td>
    <td align="center"><b>1.1 MB</b><br>单个 exe，免安装</td>
    <td align="center"><b>0</b><br>第三方依赖</td>
  </tr>
</table>

![矩形截图并原地标注](docs/images/annotate.jpg)

## 有多快

![按键到遮罩出现 4.8 ms，比眨眼快 20 倍](docs/images/speed.zh.svg)

60 Hz 显示器一帧是 16.7 ms。遮罩在**你按下按键的那一帧之内**就出现，两帧之后换成冻结的画面。你来不及反应，更谈不上等。

数据是空闲的双屏桌面（合计 4480 × 1440 像素）上 20 次的中位数。

| 阶段 | 中位数 |
|---|---|
| 按键 → 暗色遮罩可见 | **4.8 ms** |
| 抓取桌面（DXGI Desktop Duplication） | 24.1 ms |
| 按键 → 冻结帧上屏 | **31.9 ms** |
| 同上，使用 GDI 兜底时 | 71.1 ms |
| 启动后第一次截图，遮罩可见 | 3.6 – 6.8 ms |

快在哪里：

- **先显示，后抓屏。** 遮罩立刻出现，并被标记为不参与屏幕捕获，所以随后的抓屏里没有它。桌面还没拷贝完，你已经看到反馈了。
- **所有东西都是热的。** 程序常驻托盘。遮罩窗口、Direct3D / Direct2D 设备、全尺寸交换链、着色器、字形缓存都在启动时建好，第一次截图和第一百次一样快。
- **全程走 GPU。** DXGI Desktop Duplication 抓帧，Direct2D 绘制；GDI 只是兜底。
- **能晚做的都不放在热路径上。** 窗口列表每次截图只读一次，悬停只查内存。剪贴板先放位图，PNG 编码、保存文件和 OCR 都在后台线程跑。
- **原生代码。** C++20 加纯 Win32，静态链接 CRT，没有运行时和框架要加载。

程序运行时可以在自己的机器上测：

```powershell
build\flashshot.exe --cmd "bench 20 bench.txt"
```

机器忙的时候数字会变大，尤其是抓屏，它要等下一个呈现的帧。

## 功能

<table>
  <tr>
    <td width="55%"><img src="docs/images/freeform.jpg" alt="任意形状截图"></td>
    <td>
      <h3>四种截图模式</h3>
      <p>矩形、窗口、全屏、任意形状。模式条在整个截图过程中一直显示，选定之后也能随时换。它由遮罩绘制，不会进截图。</p>
      <p>延时截图：3、5、10 秒。</p>
    </td>
  </tr>
  <tr>
    <td>
      <h3>原地标注</h3>
      <p>选区留在原处，工具条出现在旁边。画笔、荧光笔、矩形、椭圆、箭头、直线、文字、马赛克 / 模糊、序号、打叉、打勾、橡皮、尺子和量角器。</p>
      <p>画完的图形都能再选中、移动、缩放、删除。支持撤销和重做。每次改动都会自动更新剪贴板，关掉就能直接粘贴。<kbd>Ctrl</kbd>+<kbd>S</kbd> 保存。</p>
    </td>
    <td width="55%"><img src="docs/images/annotate.jpg" alt="截图上的标注"></td>
  </tr>
  <tr>
    <td width="55%"><img src="docs/images/editor.jpg" alt="粘贴了图片的编辑窗口"></td>
    <td>
      <h3>粘贴后直接标注</h3>
      <p>复制任意图片，按 <kbd>Shift</kbd>+<kbd>PrtSc</kbd>，它就在编辑窗口里打开，用的是同一套工具。<kbd>Ctrl</kbd>+<kbd>V</kbd> 可以继续贴图，作为可移动的图层。支持拖入文件、裁剪、缩放和平移。</p>
    </td>
  </tr>
  <tr>
    <td>
      <h3>攒多张，一次复制</h3>
      <p>想留的截图点「存入列表」。从托盘、模式条或编辑窗口打开列表，可以一键复制全部、一键清空，也可以单独删除某一张。重启后列表还在。</p>
      <p>多张图片以 PNG 文件的形式粘贴，所以目标程序要能接收文件。</p>
    </td>
    <td width="55%"><img src="docs/images/list.zh.jpg" alt="截图列表：缩略图、复制全部、清空"></td>
  </tr>
  <tr>
    <td width="55%"><img src="docs/images/ocr.jpg" alt="识别出的文字行高亮"></td>
    <td>
      <h3>提取文字</h3>
      <p>使用 Windows 自带的识别器，离线 OCR。点一行复制那一行，也可以复制全部。同一行的单元格用制表符分隔。支持中文和英文。</p>
    </td>
  </tr>
  <tr>
    <td>
      <h3>取色器</h3>
      <p>默认关闭。在模式条上打开后，光标旁出现 17 × 17 像素的放大镜和坐标。<kbd>C</kbd> 复制颜色，<kbd>Shift</kbd> 在 <code>#RRGGBB</code> 和 <code>RGB(r, g, b)</code> 之间切换。</p>
    </td>
    <td width="55%"><img src="docs/images/picker.jpg" alt="带颜色读数的放大镜"></td>
  </tr>
</table>

## 快捷键

| 按键 | 作用 |
|---|---|
| <kbd>PrtSc</kbd> | 截图（可在设置里改） |
| <kbd>Shift</kbd>+<kbd>PrtSc</kbd> | 打开编辑窗口并带入剪贴板里的图片 |
| <kbd>Enter</kbd> / <kbd>Ctrl</kbd>+<kbd>C</kbd> / 双击 | 复制并关闭 |
| <kbd>Ctrl</kbd>+<kbd>S</kbd> | 另存为 |
| <kbd>Ctrl</kbd>+<kbd>Z</kbd> / <kbd>Ctrl</kbd>+<kbd>Y</kbd> | 撤销 / 重做 |
| 方向键 | 选区移动 1 像素，按住 <kbd>Shift</kbd> 移动 10 像素 |
| 右键 | 逐级退回：结束文字输入 → 取消工具 → 取消选中 → 重新选区域 |
| <kbd>Esc</kbd> | 关闭；已选定的区域留在剪贴板里 |

## 构建与运行

需要 Visual Studio 2022（MSVC 工具集）和 Windows 10/11 SDK。不用 CMake，也不用下载任何东西。

```powershell
.\build.ps1          # Release -> build\flashshot.exe
.\build.ps1 -Test    # 逻辑单测
.\build.ps1 -Dbg     # 调试版
```

运行 `build\flashshot.exe`，它会待在托盘里。Windows 11 把 <kbd>PrtSc</kbd> 分配给了系统自带的截图工具，所以第一次运行时程序会先询问，再关闭那项系统设置。快捷键、自动保存目录（默认 `图片\Screenshots`）、PNG / JPG、开机自启都在托盘菜单的设置里。

## 说明

- 界面有简体中文和英文，第一次启动时选择，之后可以在设置里换。
- 在 Windows 11 上开发和测试。
- 源码结构和规则见 [AGENTS.md](AGENTS.md)；行为细节和 IPC 测试命令见 [docs/behavior.md](docs/behavior.md) 和 [docs/testing.md](docs/testing.md)。

# Flashshot

Windows 本地截图工具，速度第一：常驻托盘，热键 → 冻结全屏 → 选区 → 原地标注 → 复制 / 保存。另有编辑窗口，把剪贴板里的图片粘贴进来标注，以及 OCR、取色、延时截图、截图列表（攒多张一次复制）。

## 规则

- C++20 + 原生 Win32 + Direct2D / DirectWrite / WIC / DXGI，零第三方依赖，`/MT` 单 exe。不引入新依赖、不加 CMake。
- 速度指标不能退步：按键 → 遮罩可见 ≤ 10 ms，按键 → 冻结帧 ≤ 50 ms（双屏 4480×1440 实测中位数约 5 ms / 32 ms）。动了抓屏或遮罩启动流程后跑 `bench` 对比。
- 启动顺序固定为「先显示后抓屏」：`Overlay::Prepare` 显示排除出捕获的透明遮罩 → `Capturer::Capture` → `Overlay::SetFrame`。
- DXGI 抓屏必须等到 `LastPresentTime != 0` 的帧，否则是黑帧；失败回退 GDI。
- 标注逻辑只写在 `src/canvas/`，遮罩和编辑窗口共用；不要在宿主里复制工具代码。
- 纯逻辑（几何、撤销、文本整理）放进不依赖窗口的 `.cpp`，登记到 `tests/sources.txt` 并在 `tests/logic_tests.cpp` 加检查。
- 界面有简体中文和英文：所有用户可见文字都在 `src/i18n.h` 的 `FS_STRINGS` 表里，中英两列都要写，代码里用 `T(S::Id)` 取，不写字面量。英文用美式拼写。工具条按钮只放图标 + tooltip，不加说明性副标签。
- 静态工具条的 tooltip 经 `RetitleBar` 按 id 重取，换语言不重建工具条；不要把格式化出的临时字符串指针存进 `TbItem::tip`。
- 系统的「PrtSc 打开截图工具」设置、开机自启注册表项只在用户自己点击确认时才写，开发和测试过程中不改。测试时也不能替用户留下 `config.ini` 里的 `lang`（见 docs/testing.md「保护真实配置」）。
- `/W4` 零警告。

## 构建与测试

```powershell
.\build.ps1          # Release → build\flashshot.exe（会先停掉正在运行的同一个 exe）
.\build.ps1 -Test    # 纯逻辑单测
.\build.ps1 -Dbg     # 调试版
```

交互功能用 IPC 驱动常驻实例验证：`build\flashshot.exe --cmd "<命令>"`，命令见 [docs/testing.md](docs/testing.md)。测试产物放 `work/`，验证完删除。

## 目录

```
src/main.cpp        入口、单实例、命令行转发
src/app.*           托盘、热键、截图流程、延时倒计时、IPC 命令
src/config.*        %APPDATA%\Flashshot\config.ini
src/i18n.*          界面字符串表（中 / 英）、当前语言
src/settings.*      设置窗口、热键名称、开机自启
src/capture/        DXGI / GDI 抓屏、窗口列表
src/gfx/            D3D11 + D2D 设备、交换链、离屏渲染
src/ui/             自绘工具条、图标、文字、短提示
src/overlay/        遮罩：四种选区模式、放大镜取色、原地标注宿主
src/canvas/         标注引擎：图形模型、渲染、工具、尺子 / 量角器
src/editor/         编辑窗口：粘贴、图层、裁剪、缩放平移
src/list/           截图列表：存储、列表窗口、多图复制
src/ocr/            Windows.Media.Ocr 识别与结果视图
src/output/         WIC 编解码、剪贴板、保存对话框
tests/              纯逻辑单测
res/                manifest、图标、资源脚本
```

## 文档索引

- [docs/testing.md](docs/testing.md)：要验证交互行为、写自动化用例、查工具条按钮 ID 时读。
- [docs/behavior.md](docs/behavior.md)：要改按键、鼠标、工具条等交互行为，或确认某个功能现在怎么工作时读。

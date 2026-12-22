# 开发与发布

## 构建环境

首版目标为 Windows x64。需要 PowerShell 7、Visual Studio 2022 或更新版本的 C++ 桌面开发工作负载、Windows SDK（含 winsqlite3）、CMake 3.24+ 和 Ninja。CMake 和 Ninja 可随 Visual Studio 安装，也可加入 PATH。测试 CLI 需要 Python 3.9+，只使用标准库。最终用户无需安装开发工具。

```powershell
.\scripts\build.ps1
.\scripts\build.ps1 -Configuration Debug -BuildDir .\build-debug
```

脚本用 vswhere 定位本机工具。默认 Release，输出到 `build` 并运行 CTest。使用 `-Fresh` 刷新构建目录的 CMake 缓存并重新编译。构建脚本仅在当前 PowerShell 进程载入 Visual Studio 开发环境。

也可以在 x64 开发者终端下直接使用 CMake。

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

## 代码边界

| 目录 | 职责 |
| --- | --- |
| `src/core` | 任务模型、本地日期、默认时间、提醒与状态转换。使用 C++20 标准库 |
| `src/storage` | SQLite 表结构、并发写入、排序、版本检查和设置。Windows 链接系统 winsqlite3 |
| `src/windows` | 数据目录、窗口通知、原生控件、托盘、DPI 和屏幕边界 |
| `src/cli` | Windows 宽字符参数、JSON 和退出码 |
| `skills/nooklet-tasks` | Agent 的操作边界和命令示例 |

后续移植可复用核心与存储层，另行实现窗口、数据目录、通知和进程入口。当前只验证 Windows。新增公共头文件时同步维护 CMake 里的显式依赖，避免本地化 MSVC 输出导致 Ninja 漏掉头文件变动。

任务标识是 SQLite 整数主键，更新使用 `id + revision` 作为条件。数据库按 `PRAGMA user_version` 识别版本，拒绝打开高于当前支持范围的数据库。窗口平时按整分钟刷新，在 CLI 成功写入时提前刷新。没有网络请求或后端服务。

## 测试

- CTest 的 `core` 验证闰日、跨年、17:00 边界、跨午夜提醒、静音和归档。所有断言在 Release 下生效。
- `storage` 验证独立连接、版本冲突、持久化和设置，`desktop` 在隐藏窗口里测试真实控件、归档、撤销、缩放与绘图对象回收。
- 检测到 Python 时，`cli` 会测试中文路径、并发创建、版本冲突、字段更新、错误码和 JSON。
- 在已登录 Windows 桌面中，使用以下命令执行完整进程测试。测试通过独立窗口检查焦点转移、托盘单击与双击、三边动画的中间尺寸及中断恢复，不会移动系统鼠标。测试使用临时数据库，退出后检查位置恢复。空闲采样以进程工作集、私有提交量和累积 CPU 时间表示，受硬件及系统缓存影响。

```powershell
.\scripts\build.ps1 -DesktopSmoke -IdleSeconds 65
```

需要更新截图时，在构建目录运行 `.\desktop_tests.exe --screenshots`，检查输出后只复制示例图到 `docs/screenshots`。图标已随源码提供，重新绘制图标可使用安装了 Pillow 的 Python 执行 `assets/make_icon.py`。

请在提交前运行测试，检查 `git diff --check`。报告问题时附 Windows 版本、显示缩放、重现步骤和预期行为，避免上传真实任务库或私人任务内容。

## 本地 Release

1. 更新 `VERSION`、README 中的包名和 `CHANGELOG.md`，提交后确认工作区干净。
2. 在 Git 仓库根目录运行 `.\scripts\release.ps1 -DesktopSmoke -IdleSeconds 65`。无交互桌面的构建环境可以省略 `-DesktopSmoke`，再在桌面会话复核。
3. 脚本用 `git archive` 导出当前提交，在全新目录构建并运行测试。接着将程序和文档按清单打包，解压验证版本和独立 Skill 安装，最后在 `dist` 输出 Windows 包、源码包及 SHA-256 清单。二进制包里的 `REVISION` 对应该次提交。中间文件仅在已忽略的 `build` 下。
4. 检查校验值和解压运行结果后再打带说明的版本标签，如 `git tag -a v0.1.1 -m "Nooklet v0.1.1"`。脚本不推送、不创建远端 Release。

使用 PowerShell 在 `dist` 下校验两个 ZIP。

```powershell
Get-Content .\Nooklet-v0.1.1-SHA256SUMS.txt | ForEach-Object {
    $expected, $file = $_ -split '  ', 2
    if ((Get-FileHash -Algorithm SHA256 -LiteralPath $file).Hash -ne $expected) {
        throw "校验失败 $file"
    }
    Write-Host "通过 $file"
}
```

替换为其他版本时同步修改上方文件名。代码采用 [MITNC-1.0](LICENSE) 许可，贡献请沿用项目许可。

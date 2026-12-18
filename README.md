# DST Renderer Mod

适用于《饥荒联机版》Windows x64 客户端 **Build 768513**，包含本机开房时的客户端渲染。独立运行，无需安装 StarveJIT 或订阅创意工坊。游戏继续使用自己的 Lua、模拟和网络代码。插件不带崩溃上报。

> **当前源码为 r2，尚未发布。** 本机安全软件在构建时报告了 DLL 告警，仍待核查。请勿安装该构建。原有 ZIP 是上一版，仍使用旧设置。详见 [验证记录](tests/validation-768513.md)。

## 安装和卸载

1. 退出游戏和本机服务器，将 ZIP **完整解压**到单独文件夹。不要直接在压缩包里运行，也不要解压到 `bin64`。
2. 双击 **`install.bat`**。脚本优先检查解压目录及上两级目录，再查找 Steam 注册表和游戏库。若未找到，按提示粘贴包含 `bin64` 的游戏根目录，按回车确认。
3. 看到“安装成功”后，从 Steam 启动 64 位客户端。打开 `%LOCALAPPDATA%\DSTRender.log` 查看最近一次启动的 `ON`、`OFF` 或 `SKIP`。进入世界后可检查 `AnimMeshCache first upload`。
4. **卸载**时退出游戏，双击同一份发布包里的 **`uninstall.bat`**。更新插件前先用原包卸载。游戏更新后仍可卸载旧插件。

如果有多份游戏副本，可以在解压目录打开 PowerShell，明确指定要操作的游戏目录。将以下命令中的 `Install` 换成 `Status` 或 `Uninstall` 即可查询状态或卸载。

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\setup.ps1 Install -GameRoot "D:\SteamLibrary\steamapps\common\Don't Starve Together"
```

仅将项目放进 mods 目录不会启用渲染优化。安装只会添加 `bin64\dbghelp.dll`。完整版 StarveJIT 及部分其他工具也使用这个文件名，不能同时安装。脚本会拒绝覆盖或卸载内容不同的文件，请先使用对应工具的卸载程序。请勿替换 Windows 系统目录里的同名文件。

安装时校验客户端 SHA-256。运行时检查进程名、PE 架构、时间戳、映像大小和入口点。未匹配时，DLL 仅转发系统 dbghelp 调用。代码签名或虚表校验失败会跳过对应优化。新版游戏需要重新核对渲染代码和数据布局。

## 渲染行为

- 动画网格缓存复用局部空间顶点，合并同一动画内的绘制，支持换装、隐藏层、独立符号颜色、子动画和同级附件。缓存未覆盖的帧会回退至原逐元素绘制。启用时绕过原版 FastAnim，回退较多时可能变慢。
- 模板写入和整体半透明合成适用于超过 8 个元素且符合渲染状态要求的帧。**整体合成会改变半透明图层重叠区域的亮度**。如需原版逐元素透明效果，可单独关闭 `DST_RENDERER_ANIM_COMPOSITE`。
- 保留窗口缩放时的深度及模板缓冲释放修复。动画仍支持原生 Bloom 和符号发光。额外的 Bloom 遮挡剔除、Uniform 缓存和骨骼上传裁剪已移除。
- CPU 源数据和 GPU 网格各有 64 MiB 上限。索引、驱动开销和临时合成纹理另计。首次上传或编译着色器会增加开销。日志中的 `saved_draws` 是相对逐元素绘制的估计值，不能换算成实际 FPS 增幅。

### 配置

r2 只读取 `DST_RENDERER_*`。如果之前设置了 `STARVEJIT_DST_*`，请按下表迁移对应选项。设置后重启客户端。使用 `DST_RENDERER_DISABLE=1` 可临时停用全部优化，替代原总开关 `STARVEJIT_DST_ENGINE_OPT=0`。以下开关默认开启，设为 `0` 可关闭。

| 环境变量 | 功能 |
|---|---|
| `DST_RENDERER_OPT_ANIM_MESH_CACHE` | 动画网格缓存及相关合批，关闭后恢复 FastAnim |
| `DST_RENDERER_ANIM_CHILDREN` | 父动画分段及子动画缓存 |
| `DST_RENDERER_ANIM_SIBLINGS` | 同级附件合批 |
| `DST_RENDERER_ANIM_CHILD_ADVANCE` | 跳过已合批子动画的重复准备 |
| `DST_RENDERER_ANIM_SYMBOL_EFFECTS` | 独立符号颜色、光照及 Bloom |
| `DST_RENDERER_ANIM_SKIP_TRANSPARENT` | 跳过无输出的全透明颜色绘制 |
| `DST_RENDERER_ANIM_STENCIL` | 合批写入模板 |
| `DST_RENDERER_ANIM_COMPOSITE` | 整体半透明合成 |
| `DST_RENDERER_OPT_RENDERBUFFER_RELEASE` | 深度及模板缓冲释放修复 |

`DST_RENDERER_ANIM_MESH_ENTRIES` 支持 512、4096、8192，默认 8192。`DST_RENDERER_ANIM_MESH_PAGES` 支持 2 到 5，默认 5。设为 2 可关闭扩展图集着色器。

## 开发与验证

### Windows 一键编译

将源码放在游戏的 `mods\DST-Renderer-Mod` 下，双击项目根目录的 **`build.bat`**。需要 64 位 Python 3 和 pip。首次运行时，脚本通过 pip 获取 Zig 0.13.0 和 pefile 2024.8.26，按 `tools/requirements-win64.txt` 中的 SHA-256 校验后安装到 `build\toolchain`。之后会复用本地工具。

脚本先校验客户端，再编译并运行单元测试。全部通过后才会编译 `build\dbghelp.dll`，检查导入和导出并显示文件的 SHA-256。脚本不会加载、安装或打包插件，也不会修改防护设置。手动编译仍可能触发前述安全告警。若出现告警，请停止并查看安全软件的事件记录。即使静态检查通过，仍需核查告警后才能使用。

仅做测试和客户端校验时，在项目根目录的 PowerShell 中运行 `.\build.bat --unit-only`，不会生成插件 DLL。

### 手动运行测试

在 Windows x64 上使用 Python 3.13 和 Zig 0.13.0，目标为 x86_64-windows-gnu。以下命令仅构建测试程序并校验客户端，不生成或加载插件 DLL。Zig 已在 PATH 时可省略 `--cc`。仅运行单元测试时可省略 `--client` 和 pefile。

```powershell
python -m pip install pefile
python build.py --cc "C:\tools\zig.exe" --unit-only --client "..\..\bin64\dontstarve_steam_x64.exe"
```

以下命令在临时目录用纯文本文件代替 DLL，验证安装脚本的版本检查、冲突保护和卸载行为。只读取游戏目录中的客户端文件。

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tests\test_setup.ps1 -GameRoot "..\.."
```

### 源码结构

- `src/mesh.h`、`src/atlas.h`、`src/fade.h` 管理动画网格、多图集与半透明合成。`src/animation.inc` 负责动画绘制入口和子动画步进。
- `src/profile_768513.h` 记录客户端地址和校验数据。游戏更新时需要同步核对 `src/animation_entries.S` 的五个函数入口、`src/install.inc` 的绑定、渲染结构布局、着色器指纹和安装脚本的客户端哈希。
- `tools/proxy.py` 根据 `tools/dbghelp_names.txt` 生成转发入口和导出定义。名称清单取自 Windows x64 系统 dbghelp 的具名导出，另含 3 个兼容名称。运行时转发代码位于 `src/forward.c` 和 `src/forward.S`。
- 打包流程将 r2 命名为 `DST-Renderer-Mod-768513-win64-r2.zip`，与旧包分开。发布前需完成 DLL 安全核查、导出和导入校验、双击安装与卸载测试以及离线世界实测。

动画功能来自本地 StarveJIT fork 的渲染提交 5f9e951、db85a3b、dd208d2、3b758f1。保留原 MIT 版权声明和许可，见 LICENSE。

## English quick start

Source revision r2 is unreleased pending review of an antivirus alert. Do not install the flagged build. Windows x64 client build 768513 only. Close the game, extract the full ZIP outside bin64 and double-click `install.bat`. If automatic detection fails, paste the path to the game folder containing bin64. Launch from Steam and check `%LOCALAPPDATA%\DSTRender.log`. To remove it, close the game and double-click `uninstall.bat` in the same package. Other bin64 dbghelp proxies, including StarveJIT, conflict with this DLL. Whole-animation fading can change translucent overlaps. Set `DST_RENDERER_ANIM_COMPOSITE=0` for per-element opacity or `DST_RENDERER_DISABLE=1` to bypass all hooks.

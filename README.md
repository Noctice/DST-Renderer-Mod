# DST Renderer Mod

适用于《饥荒联机版》Windows x64 客户端 **Build 768513**，包含本机开房时的客户端渲染。独立运行，无需安装 StarveJIT 或订阅创意工坊。游戏继续使用自己的 Lua、模拟和网络代码。插件不带崩溃上报。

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
- 模板写入和整体半透明合成适用于超过 8 个元素且符合渲染状态要求的帧。**整体合成会改变半透明图层重叠区域的亮度**。如需原版逐元素透明效果，可单独关闭 `STARVEJIT_DST_ANIM_COMPOSITE`。
- 其他功能包括 Bloom 遮挡剔除、GLES2 Uniform 缓存和骨骼上传裁剪，以及窗口缩放时的深度及模板缓冲释放修复。
- CPU 源数据和 GPU 网格各有 64 MiB 上限。索引、驱动开销和临时合成纹理另计。首次上传或编译着色器会增加开销。日志中的 `saved_draws` 是相对逐元素绘制的估计值，不能换算成实际 FPS 增幅。

### 配置

保留原 fork 的环境变量名，启动游戏前设置并重启客户端。将 `STARVEJIT_DST_DISABLE=1` 可临时停用全部优化。以下开关默认开启，设为 `0` 可关闭。

| 环境变量 | 功能 |
|---|---|
| `STARVEJIT_DST_ENGINE_OPT` | 所有渲染优化 |
| `STARVEJIT_DST_OPT_ANIM_MESH_CACHE` | 动画网格缓存及相关合批，关闭后恢复 FastAnim |
| `STARVEJIT_DST_ANIM_CHILDREN` | 父动画分段及子动画缓存 |
| `STARVEJIT_DST_ANIM_SIBLINGS` | 同级附件合批 |
| `STARVEJIT_DST_ANIM_CHILD_ADVANCE` | 跳过已合批子动画的重复准备 |
| `STARVEJIT_DST_ANIM_SYMBOL_EFFECTS` | 独立符号颜色、光照及 Bloom |
| `STARVEJIT_DST_ANIM_SKIP_TRANSPARENT` | 跳过无输出的全透明颜色绘制 |
| `STARVEJIT_DST_ANIM_STENCIL` | 合批写入模板 |
| `STARVEJIT_DST_ANIM_COMPOSITE` | 整体半透明合成 |
| `STARVEJIT_DST_OPT_BLOOM_CULL` | Bloom 遮挡剔除 |
| `STARVEJIT_DST_OPT_UNIFORM_CACHE` | Uniform 缓存和骨骼上传裁剪 |
| `STARVEJIT_DST_OPT_RENDERBUFFER_RELEASE` | 深度及模板缓冲释放修复 |

`STARVEJIT_DST_ANIM_MESH_ENTRIES` 支持 512、4096、8192，默认 8192。`STARVEJIT_DST_ANIM_MESH_PAGES` 支持 2 到 5，默认 5。设为 2 可关闭扩展图集着色器。

## 从源码构建

已在原生 Windows x64 使用 Python 3.13、Zig 0.13.0 的 Windows GNU 目标和 `-O2` 验证。在项目根目录运行。Zig 已在 PATH 中时可省略 `--cc`。

```powershell
python build.py --cc "C:\tools\zig.exe" --test
python -m pip install pefile
python build.py --cc "C:\tools\zig.exe" --client "..\..\bin64\dontstarve_steam_x64.exe" --package
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tests\test_setup.ps1 -GameRoot "..\.."
```

单独编译和单元测试无需游戏或 pefile。打包时会运行原生测试，核对客户端、同目录 libGLESv2.dll 和生成的代理 DLL，再输出 `dist` 下的 ZIP 及 SHA-256。适配新版本时请一起检查 `src/sj_render_768513.h`、`src/render.inc`、`src/dst_renderer.c`、着色器指纹、`tools/verify.py` 和安装脚本。网格算法注释保留部分原始 765779 地址以便对照历史提交。

源自 StarveJIT v1.2.7 及本地 fork 的渲染提交 5f9e951、db85a3b、dd208d2、3b758f1。沿用 MIT 许可，见 LICENSE。

## English quick start

Windows x64 client build 768513 only. Close the game, extract the full ZIP outside bin64 and double-click `install.bat`. If automatic detection fails, paste the path to the game folder containing bin64. Launch from Steam and check `%LOCALAPPDATA%\DSTRender.log`. To remove it, close the game and double-click `uninstall.bat` in the same package. Other bin64 dbghelp proxies, including StarveJIT, conflict with this DLL. Whole-animation fading can change translucent overlaps. Set `STARVEJIT_DST_ANIM_COMPOSITE=0` for per-element opacity or `STARVEJIT_DST_DISABLE=1` to bypass all hooks.

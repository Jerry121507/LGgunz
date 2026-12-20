# LGgunz 1.27

macOS、Windows 和浏览器共用的单人练习版。仓库包含游戏源码、预编译的 WebAssembly 客户端、Town 和 Thunderstruck 地图，以及 R-99 替换资源和三套人物皮肤。

## 单人网页版

**[打开 LGgunz 在线练习](https://jerry121507.github.io/LGgunz/)** · 无需登录。选地图后点「开始练习」，点击画面锁定鼠标。选择 Thunderstruck 还可以开始 60 秒 LG 挑战。首次加载需要下载游戏资源，想断网玩可在大厅点「下载离线包」。

### 本机运行

在项目根目录运行以下命令，或在 Mac 上双击 [Start LGgunz Web.command](./Web/Start%20LGgunz%20Web.command) 启动已有网站。首次没有构建文件时，启动器会自动生成。

```sh
python3 Web/build.py
python3 Web/serve.py --open
```

浏览器打开 [本机大厅](http://127.0.0.1:8145/)。网站可独立部署到 HTTPS 静态空间。离线包、个人导入、更新和测试见 [网页说明](./Web/README.md)。

## Windows x64

1. 在 [Releases](https://github.com/Jerry121507/LGgunz/releases) 下载 Windows x64 压缩包，完整解压后打开 Gunz 文件夹。也可克隆整个仓库。
2. 双击根目录的 `Start GunZ Windows.cmd`，保留启动器窗口。已附 Python 嵌入运行环境。
3. 在 Edge 或 Chrome 中选地图并点击“开始练习”。进入游戏后点击画面捕获鼠标。

如果浏览器没有自动打开，把启动器显示的本机地址复制到浏览器。更多操作见 [Windows 启动说明](./Windows%20启动说明.txt)。

## Apple Silicon Mac

可从 [Releases](https://github.com/Jerry121507/LGgunz/releases) 下载 macOS arm64 压缩包。完整解压后保留 LGgunz 文件夹，在 macOS 14 或更新版本上打开 GunZ.app。应用使用本地签名，未经 Apple 公证。

从源码打包需要 Xcode 命令行工具和 Python 3。在仓库根目录运行以下命令。

```sh
bash MacApp/build.sh
open GunZ.app
```

首次打包直接使用仓库中的客户端和 Town.data。请将生成的 GunZ.app 保留在仓库根目录，以便加载同级地图、皮肤和外部资源。详见 [Mac 本地运行说明](./本地运行说明.txt)。

## LG 挑战

- 在大厅选中 Thunderstruck，点击「LG 挑战」。也可以在这张地图自由练习时按 Esc，选择「LG 挑战」。
- 3 秒准备后计时 60 秒。按住攻击键，手动跟踪移动的 Bot。激光弹药无限，每命中 1 秒得 100 分，满分 6,000 分。命中率按命中时长占开火时长的比例计算。
- 玩家和 Bot 只能在 X 249.4–2323.4、Y 892.6–2537.8 的区域内活动，地面高度为 Z 643.2。允许跳跃。
- 打开设置时计时继续。可按 Esc 重新挑战或返回大厅。结算后个人最佳成绩自动保存在本机。

## 枪械皮肤

在大厅打开「枪械皮肤」，点「导入皮肤」选择文件，拖动预览旋转查看。调整枪口方向、翻转和大小后点「使用皮肤」，下次进入地图时生效。选择和各模型的调整值保存在本机。

支持内嵌 PNG 或 JPG 贴图的未压缩 GLB 2.0 静态三角网格，最多 6 万个三角形、6.5 万个顶点、64 种材质。只读取基础颜色和第一套 UV，忽略动画。也可以单独导入符合 R-99 UV 布局的 PNG 或 JPG 贴图。每个文件最大 32 MB。

导入会复制文件到游戏目录下的 Weapons。可点「打开文件夹」移走不需要的副本，再回大厅刷新。请保留随游戏提供的 model_ogz.mrs。个人导入的文件不会自动提交或加入 Windows 导出包，换电脑时可另行复制。

「跟随资源设置」保持原有行为。「原版枪械」恢复原版模型。单独选择 R-99 或导入皮肤时，主副武器均使用所选外观，底层武器名称、图标、音效和伤害保持原设置。普通练习中的激光仍由控制台指令 lighting gun 开启。

## 开始练习

- 在「视角」里拖动滑块，或点右侧数值框输入正负数和小数。水平、垂直、前后距离和倾斜角度都能超出原滑块范围，按回车或点到别处保存。水平、垂直和倾斜的正值分别向右、向上和向右倾斜。「前后距离」默认 0 cm，正值把枪推远，负值把枪拉近。枪械移出画面时，点「重置位置和角度」即可归零。
- 在「画面 → 地图画质 → 纯白模型」调节「白模纹理强度」。0% 隐藏贴图，100% 完整显示表面纹理。默认显示灰度纹理，打开「彩色纹理」保留原贴图的颜色。「白模明暗」独立控制光照。

- 在「画面 → 角色状态显示」切换左上角完整面板和底部纯数字血量。「视角」中的居中射击开关独立于人称选择。
- 在 Thunderstruck 按 F2 打开控制台。练习 Bot 名为 fx。`bot mode hybrid` 开启综合步法，`bot mode original` 恢复原版。用 `coords on` 显示坐标。
- 输入 `lighting gun` 后按住左键持续发射激光，松开即停。输入 `lighting gun off` 关闭。练习指令还包括 `aim body`、`aim head`、`aim off` 和 `spread off`。
- 「伤害 → 命中血雾」支持调整大小、浓度、颜色及[导入自定义贴图](./Effects/BloodMist/使用说明.txt)。

- 按 V 切换第一、第三人称。在“设置 → 视角”调整持枪位置和倾斜角度。第一人称隐藏本人的开火烟雾、枪口火光和抛壳。
- 在“设置 → 伤害”预览或关闭 Bot 伤害数字。可选连击累计、短时合并或逐次显示，调整动画、字号、时长和普通命中、爆头的颜色。设置自动保存到本机。
- 进入 Thunderstruck 后，练习 Bot 会随机移动。按 Esc 打开设置，选择“控制台”，输入 `bot here` 召回，或用 `bot speed 0` 暂停。输入 `help` 查看指令。
- `size 1.2` 改变玩家大小，`speed 1.5` 调整地速，`ammo on` 开启无限子弹，`reset` 恢复练习参数。指令仅在本次练习中生效。
- 大厅的「人物皮肤」和「枪械皮肤」可分别选择。可从设置返回大厅，也可在 Mac 按 ⌘L、Windows 按 F3。

## 一次构建，三端使用

游戏核心位于 [whiplash-gunz/src](./whiplash-gunz/src)。在开发环境配置好 Emscripten 和 CMake 后，修改 C++ 只需构建一次 WebAssembly。随后重新打包 Mac 应用，Windows 启动器会在启动时读取同一份构建清单。网页端运行 Web/build.py 即可导出新的静态文件。

```sh
(cd whiplash-gunz && bash build-wasm-client.sh release)
bash MacApp/build.sh
python3 Web/build.py
```

- [MacApp](./MacApp) 中的大厅、设置和枪械页面由三端共用。原生窗口和系统接口分别由 Swift 和 [Windows 启动器](./Windows) 处理。
- 提交游戏构建时同步更新 `whiplash-gunz/build-release` 内的 HTML、`hash_manifest.json` 和清单引用的文件。带新哈希的文件可能需要用 `git add -f` 加入版本控制。
- 在 Mac 上双击 `Export GunZ Windows.command` 可以打包当前 Windows 版本。导出前检查 Maps 和 Skins 文件夹，导出工具也会包含其中未被 Git 跟踪的本地资源。
- 两台电脑分别使用独立副本时，需同步仓库或重新传输导出包。设置、壁纸及历史备份均留在本机。

## 来源

客户端基于 [LostMyCode/whiplash-gunz](https://codeberg.org/LostMyCode/whiplash-gunz) 的 `b22cb87ab09bc0fe15743ad0e04851a04b9856f2` 和本地修改。保留了[上游许可证](./whiplash-gunz/LICENSE)及 [Python 许可证](./Windows/runtime/LICENSE.txt)。

Thunderstruck 原地图由 Till Merker 制作。R-99 外观改自 NAJWAN_ID 的 [Apex Legend R99](https://sketchfab.com/3d-models/apex-legend-r99-6baf5164fb4547fab3bf93fe2489b005)，采用 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)，已转换模型格式、调整比例与枪口位置、烘焙材质并生成剪影图标。各项游戏资源的权利归原权利人所有。

练习步法参考 [Nacl AimTrainingTool](https://github.com/chris0214/Nacl-AimTrainingTool)，随包保留 [MIT 许可](./whiplash-gunz/src/wasm/Nacl-LICENSE.txt)。沙耶模型由 R. Star 制作，AsterPhenexII 转换，详见皮肤包内 Credits.txt。

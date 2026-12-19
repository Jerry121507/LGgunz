# LGgunz 1.26

macOS 和 Windows 共用的离线单人练习版。仓库包含游戏源码、预编译的 WebAssembly 客户端、Town 和 Thunderstruck 地图，以及 R-99 替换资源和三套人物皮肤。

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

## 开始练习

- 在「画面 → 角色状态显示」切换左上角完整面板和底部纯数字血量。「视角」中的居中射击开关独立于人称选择。
- 在 Thunderstruck 按 F2 打开控制台。练习 Bot 名为 fx。`bot mode hybrid` 开启综合步法，`bot mode original` 恢复原版。用 `coords on` 显示坐标。
- 输入 `lighting gun` 后按住左键持续发射激光，松开即停。输入 `lighting gun off` 关闭。练习指令还包括 `aim body`、`aim head`、`aim off` 和 `spread off`。
- 「伤害 → 命中血雾」支持调整大小、浓度、颜色及[导入自定义贴图](./Effects/BloodMist/使用说明.txt)。

- 按 V 切换第一、第三人称。在“设置 → 视角”调整持枪位置和倾斜角度。第一人称隐藏本人的开火烟雾、枪口火光和抛壳。
- 在“设置 → 伤害”预览或关闭 Bot 伤害数字。可选连击累计、短时合并或逐次显示，调整动画、字号、时长和普通命中、爆头的颜色。设置自动保存到本机。
- 进入 Thunderstruck 后，练习 Bot 会随机移动。按 Esc 打开设置，选择“控制台”，输入 `bot here` 召回，或用 `bot speed 0` 暂停。输入 `help` 查看指令。
- `size 1.2` 改变玩家大小，`speed 1.5` 调整地速，`ammo on` 开启无限子弹，`reset` 恢复练习参数。指令仅在本次练习中生效。
- 在大厅“资源替换”中切换 R-99 等替换内容。人物皮肤可单独选择。可从设置返回大厅，也可在 Mac 按 ⌘L、Windows 按 F3。

## 一次构建，两端使用

游戏核心位于 [whiplash-gunz/src](./whiplash-gunz/src)。在开发环境配置好 Emscripten 和 CMake 后，修改 C++ 只需构建一次 WebAssembly。随后重新打包 Mac 应用，Windows 启动器会在启动时读取同一份构建清单。

```sh
(cd whiplash-gunz && bash build-wasm-client.sh release)
bash MacApp/build.sh
```

- [MacApp](./MacApp) 中的大厅和设置页面由两端共用。原生窗口和系统接口分别由 Swift 和 [Windows 启动器](./Windows) 处理。
- 提交游戏构建时同步更新 `whiplash-gunz/build-release` 内的 HTML、`hash_manifest.json` 和清单引用的文件。带新哈希的文件可能需要用 `git add -f` 加入版本控制。
- 在 Mac 上双击 `Export GunZ Windows.command` 可以打包当前 Windows 版本。导出前检查 Maps 和 Skins 文件夹，导出工具也会包含其中未被 Git 跟踪的本地资源。
- 两台电脑分别使用独立副本时，需同步仓库或重新传输导出包。设置、壁纸及历史备份均留在本机。

## 来源

客户端基于 [LostMyCode/whiplash-gunz](https://codeberg.org/LostMyCode/whiplash-gunz) 的 `b22cb87ab09bc0fe15743ad0e04851a04b9856f2` 和本地修改。保留了[上游许可证](./whiplash-gunz/LICENSE)及 [Python 许可证](./Windows/runtime/LICENSE.txt)。

Thunderstruck 原地图由 Till Merker 制作。R-99 外观改自 NAJWAN_ID 的 [Apex Legend R99](https://sketchfab.com/3d-models/apex-legend-r99-6baf5164fb4547fab3bf93fe2489b005)，采用 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)，已转换模型格式、调整比例与枪口位置、烘焙材质并生成剪影图标。各项游戏资源的权利归原权利人所有。

练习步法参考 [Nacl AimTrainingTool](https://github.com/chris0214/Nacl-AimTrainingTool)，随包保留 [MIT 许可](./whiplash-gunz/src/wasm/Nacl-LICENSE.txt)。沙耶模型由 R. Star 制作，AsterPhenexII 转换，详见皮肤包内 Credits.txt。

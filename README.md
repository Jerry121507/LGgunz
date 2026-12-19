# LGgunz

macOS 离线单人练习版 1.10。包含原生大厅、Town 资源、客户端源码和对应的 WebAssembly 构建文件。

## 在 Mac 上运行

使用 Apple Silicon Mac、macOS 14 或更高版本。需安装 Xcode 命令行工具和 Python 3。在仓库根目录执行以下命令。

```sh
bash MacApp/build.sh
open GunZ.app
```

首次打包直接使用仓库中的客户端文件和 Town.data。进入大厅后按回车开始练习。游戏中按 B 选枪，按 V 切换视角，按 Esc 打开设置，按 ⌘L 返回大厅。更多操作见[本地运行说明](./本地运行说明.txt)。

## 开发

- Swift 外壳、界面、设置和选枪面板位于 [MacApp](./MacApp)。修改后退出应用并重新打包。
- C++ 客户端位于 [whiplash-gunz/src](./whiplash-gunz/src)。修改后需配置 Emscripten 和 CMake，运行下列命令。提交新的构建时请一并更新 hash_manifest.json 和其中引用的文件。
- Maps、Model、Interface 和 Sound/BGM 用于本机扩展。个人设置、导入的壁纸、历史备份和编译缓存仅保存在本机。

```sh
(cd whiplash-gunz && bash build-wasm-client.sh release)
bash MacApp/build.sh
```

## 来源

客户端基于 [LostMyCode/whiplash-gunz](https://codeberg.org/LostMyCode/whiplash-gunz) 的 `b22cb87ab09bc0fe15743ad0e04851a04b9856f2` 和本地修改。上游[许可证](./whiplash-gunz/LICENSE)保留在源码目录。游戏资源仅供私人离线使用，未附带再分发授权。

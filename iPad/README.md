# LGgunz 1.26 · iPad 离线版

目标设备为横屏 iPad，最低系统版本设为 iPadOS 17。游戏使用 UIKit 和 WKWebView 加载应用包中的 WebAssembly 客户端，资源请求由应用内的 `gunzlocal://town` 协议处理。游戏不需要 Mac、局域网、网站或浏览器缓存。安装工具、签名和首次设备验证可能需要网络。

## 直接在 iPad 上试运行

1. 安装 Apple 的 Swift Playground，将导出的 `LGgunz-iPad-1.26.zip` 传到 iPad 的“文件”中，存到“我的 iPad”。
2. 轻点 ZIP 解压。用 Swift Playground 打开 `LGgunz.swiftpm`，横屏全屏运行。详见 [Apple 的运行说明](https://support.apple.com/en-ca/guide/playgrounds-ipad/itc650868b1f/ipados)。
3. 在大厅选择地图，点“开始练习”。项目已包含游戏文件，iPad 上不需要 Python。此方式由 Swift Playground 运行项目。

## 安装带主屏幕图标的独立应用

1. 在 Mac 上安装完整 Xcode 和 iOS 平台组件。保留完整 LGgunz 仓库，打开 `iPad/LGgunz.xcodeproj`。
2. 选择 LGgunz 目标，在 Signing & Capabilities 下选自己的 Team。若应用标识冲突，改为自己的唯一标识。
3. 连接并选择 iPad，按系统提示完成信任、开发者模式和签名，按 ⌘R。在 Xcode 的构建阶段，`prepare.py` 会自动生成应用内的 Site 文件夹。
4. 安装完成后，在有效签名期内可从主屏幕启动。在飞行模式重新启动应用，分别进入两张地图检验离线运行。

## 操作

- 左侧摇杆移动，滑动画面转向，开火时按住按钮拖动可同时瞄准。右侧可跳跃、换弹、副攻、切换武器，底部可直接选择近战或主武器。
- 右上角眼睛按钮切换视角。点左边的设置按钮，在「操控」中调整滑动灵敏度、按钮大小和不透明度，或隐藏触控按钮。设置按钮一直保留。
- 外接键鼠默认使用 WASD、空格、R、V 和 Esc，左键攻击，右键副攻，滚轮切换武器。进入地图后游戏接管鼠标，进入设置时释放。键位可重绑。使用 iPadOS 的 GameController 接口，触控板或系统手势的行为可能不同。
- 大厅的资源开关控制打包的武器、界面和音效替换。可以独立选择 Town、Thunderstruck 及人物皮肤。扩展资源在 Mac 上打包时读取。
- 如遇设备内存不足，先降低「画面」中的渲染比例或地图画质。游戏目标帧率受屏幕、WebKit 和设备性能限制。

## 开发和测试

在仓库根目录执行以下命令，生成新的 Swift Playground ZIP。

```sh
python3 iPad/export_playground.py
```

生成物在 `iPad/build/LGgunz-iPad-1.26.zip`。打包会包含当前 Maps、Skins 和兼容的替换文件。资源来源见上级 README 和包中的 Credits 文件。

在 Mac 上测试本地 WebKit 运行流程，最后一项需 Python Playwright 和 Google Chrome。

```sh
python3 iPad/prepare.py iPad/build/Site
swiftc iPad/OfflineGame.swift iPad/Tests/OfflineSmoke.swift -o iPad/build/smoke
iPad/build/smoke "$PWD/iPad/build/Site"
python3 iPad/Tests/touch.py
```

本地测试覆盖双地图启动、角色移动、模拟输入、视角切换、皮肤与返回大厅。锁屏时测试程序用定时器驱动动画帧。此测试不能验证 iPad 的实际刷新率、系统鼠标捕获、音频或签名安装。当前版本尚未在 iPad 上编译和实测。

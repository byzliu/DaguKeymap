# 小米平板 5 Pro 12.4 原装键盘与蓝牙鼠标映射

适配 `dagu` 国行 HyperOS `OS2.0.10.0.ULZCNXM`（Android 14，arm64）。映射运行在 LSPosed 的系统框架作用域，按原装键盘的名称、VID `15d9` 和 PID `00a3` 选择设备。

| 原装键盘 | 前台应用收到 |
| --- | --- |
| 左下角四圆圈 | 左 Win / Android 左 Meta，支持按住组合 |
| 左 Alt + 1、2、3、4、5、6、7、8、9 | F1、F2、F3、F4、F5、F6、F7、F8、F9 |
| 左 Alt + 0、减号、等号 | F10、F11、F12 |
| 左上角 Esc | 标准 Escape，Android 键码 111、Linux 扫描码 1 |
| 左 Alt 与右 Alt 一起按住 | 两个独立的修饰键，左右顺序均可 |
| 长按字母、数字、空格、编辑或方向键 | 按照系统的重复延时和间隔连续输入 |

按住左 Alt 可以连续使用整排功能键。先松左 Alt 也能正常结束已按下的 F 键。单按左 Alt 时，在松开时发送一次 Alt 按下和抬起。左 Alt 搭配其他普通按键时，在搭配键之前送出 Alt；左 Alt 搭配鼠标点击、拖动或滚动也会送出 Alt。原厂 Fn 和消费控制设备继续处理亮度、音量和媒体键。

## 设置与测试

打开桌面上的“原装键盘映射”进入设置。总开关“启用键盘映射”和五个功能开关默认开启。点击任一开关后，新的按键立即采用新的设置；关闭总开关会保留各分项选择。开关存放在设备保护存储中，可以跨重启保留。

“标准 Esc”让标着 Esc 的物理键将 Escape 送给前台。关闭此项后，该键使用小米的平板按键逻辑。“左右 Alt 组合”支持两个 Alt 同时按住并以任意顺序松开。

“长按连发”让只处理普通单击的应用也能接收文字、编辑和方向键的重复输入。短按只发出一次，松键或焦点变化会停止连发。关闭该项后，按住键使用 Android 原生的持续按下和 repeatCount，这也适用于需要持续按住单个方向的游戏。Win、Alt、Ctrl 等修饰键保持按住语义，Ctrl/Alt/Win 快捷键走原生重复策略。

切换到“键位测试”可核对 Esc 的键码和扫描码、A 的连发次数、双 Alt 的按住与松开顺序，以及 F1–F12 的按下和抬起。测试页只在前台统计这些测试键，清空按钮会重置本轮结果。

设置页的“蓝牙鼠标”有两个独立的全局开关，默认开启，升级时保留原来的键盘选项。

| 鼠标选项 | 开启后的效果 |
| --- | --- |
| 反转鼠标滚轮 | 反转物理鼠标的竖向滚轮，保留每次滚动的幅度与水平滚动方向。 |
| 侧键前进／后退 | 后侧键发送一次 Alt + ←，前侧键发送一次 Alt + →。Windows 浏览器和文件资源管理器使用这两个快捷键浏览历史。平板应用按自身对这两个快捷键的支持处理。 |

关闭任一鼠标选项即可恢复该项的系统处理。固件报告为外置蓝牙鼠标的设备适用，原装键盘盖触摸板仍使用系统滚动设置。

## 安装与停用

1. 在 Magisk 的“模块”页面选择“从本地安装”，选择 `DaguKeymap-1.2.1-Magisk.zip`，然后重启。
2. 在 LSPosed 的“模块”页面启用“原装键盘映射”，勾选“系统框架”，再重启一次。
3. 从已启用的旧版本升级时沿用系统框架作用域。打开“原装键盘映射”即可切换设置或测试按键。

安装 ZIP 内含完整签名 APK。Magisk 把 APK 挂载到系统应用目录，供系统框架在 SELinux Enforcing 下加载。单独侧载同名 APK 会改变 Android 选用的包路径，重新安装或更新请使用 ZIP。

停用时在 LSPosed 关闭此模块并重启。完整卸载时再在 Magisk 移除 “Dagu Keyboard Mapper” 并重启。

Android 前台应用收到 Android 的 Meta 与 F 键事件。远程桌面是否向 Windows 会话转发这些键，由客户端的实体键盘处理决定。

## 构建

需要 Python 3.9+、JDK 17、Android SDK Platform 36、Build Tools 36.0.0、支持 arm64 的 Android NDK，以及 Xposed API 82 编译依赖。依赖的 SHA-256 为 `f48c635f1c7469fdec0e00ad2ea0b7a6b2f5b55065784a35b7ca3a84615e8e25`。[Xposed API 82 JAR](https://api.xposed.info/de/robv/android/xposed/api/82/api-82.jar)

```powershell
python tools/build.py --jdk C:/path/to/jdk-17 --sdk C:/path/to/android-sdk --ndk C:/path/to/android-ndk --xposed-api C:/path/to/api-82.jar
```

构建脚本也支持 Zig 0.13.0 的 Clang 驱动。用 `--zig /path/to/zig --android-libs /path/to/arm64-libs` 替代 `--ndk`，库目录需有相应 Android arm64 版本的 `libc.so` 与 `libdl.so`。交付版本通过此方式构建。

输出目录默认为 `build/`，包含签名 APK 和 Magisk 安装 ZIP。首次本地构建创建自己的签名身份，后续构建请保留 `module.p12` 和 `signing-password.txt`。源码包不包含发布私钥。

## 实现与回归测试

- `src/main/c/layer.c` 按实际扫描码配对按下与抬起，区分待决定的左 Alt 和已送出的左 Alt。输出同时使用 Android F 键码和对应的 Linux F 键扫描码。
- `src/main/c/bridge.c` 通过 LSPosed Native Hook API 对接该版本 InputDispatcher。安装回调前校验运行中的 `libinputflinger.so` GNU build ID `cab4902759b3a522629f435478e348b7`。不匹配时保持模块未激活。
- `src/main/java/dev/dagu/keymap/Module.java` 管理原装键盘热插拔，并在已解锁、屏幕可交互时让小米的窗口策略将 Win 组合送入前台。
- `src/main/c/repeat.c` 在专用 JVM 线程上按物理键的按住状态进行连发。焦点变化、设备重置和开关变化会取消待发送的重复。
- `src/main/c/mouse.c` 配对鼠标的按键和指针事件，避免一次侧键产生两次操作。修改滚轮或按钮状态时，桥接层使用此固件 `libinputflinger_base.so` 的事件复制和析构函数，保留同时上报的其他轴和指针数据。
- `src/main/java/dev/dagu/keymap/KeyTestActivity.java` 提供设置和前台键位测试，`OptionsProvider.java` 向系统模块提供只读的选项位图。

桌面 C 编译器可直接运行状态机回归测试。测试覆盖十二个映射、修饰键、交错松键、Alt+Tab、鼠标触发 Alt 及 Win 的连发策略。

```sh
cc -std=c11 src/main/c/layer.c tests/layer_test.c -o layer-test
./layer-test
```

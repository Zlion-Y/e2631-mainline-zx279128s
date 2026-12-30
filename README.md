# ZTE ZXHN E2631 · Linux 7.3.10

中兴巡天 AX3000（ZXHN E2631，ZX279128S，ARM Cortex-A9）的内核源码。
本分支以 [Linux stable v7.3.10](https://github.com/gregkh/linux/releases/tag/v7.3.10)
为基础，包含 [E2631 ZWRT r34](https://github.com/Zlion-Y/zte-e2631-openwrt/releases/tag/zwrt-25.12-20261231)
使用的内核补丁、设备树、板级配置。源码来源为
[固件仓库提交 edd34014c9](https://github.com/Zlion-Y/zte-e2631-openwrt/tree/edd34014c9cf2c61a76ef30e941f66f961bb711d)。

本仓库用于内核开发与调试。原厂网页包、原生升级包及 RAM 救援镜像从
[固件仓库的 Releases](https://github.com/Zlion-Y/zte-e2631-openwrt/releases) 获取。
历史 Linux 6.18.38 端口和早期启动记录在 [main](https://github.com/Zlion-Y/e2631-mainline-zx279128s/tree/main)。

## 构建

在 Linux 上准备 ARM EABI 交叉编译器和内核构建依赖。以下使用
`arm-linux-gnueabi-` 前缀，请按已安装工具链调整。

~~~sh
make O=build-e2631 ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- zxhn_e2631_defconfig
make O=build-e2631 ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- -j"$(nproc)" \
  zImage zte/zx279128s-zte-zxhn-e2631.dtb \
  zte/zx279128s-zte-zxhn-e2631-slot.dtb \
  zte/zx279128s-zte-zxhn-e2631-slot26.dtb
~~~

内核位于 `build-e2631/arch/arm/boot/zImage`，设备树位于同一目录下的
`dts/zte/`。缺省配置使用外部根文件系统。生成完整固件需要固件仓库的
用户空间、无线软件包和镜像封装流程。

| 设备树 | 用途 |
| --- | --- |
| `zx279128s-zte-zxhn-e2631` | RAM 诊断，固件槽只读 |
| `zx279128s-zte-zxhn-e2631-slot` | 旧版固定布局，用于对照和排查 |
| `zx279128s-zte-zxhn-e2631-slot26` | r34 的可变槽位，SquashFS 按好块顺序读取 |

## 验证范围

已验证可移植 defconfig 的 ARM zImage 和三种设备树编译。r34 的完整 ZWRT
镜像已在 VID 63、FORESEE `cd:71` 样机完成网页首装和重启验收。
本分支独立编译产物的启动记录待补。

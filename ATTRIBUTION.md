# 开源来源、版权与许可证说明 / Attribution & Licenses

本仓库是 **Gemtek XG2010G** 的社区固件与 Wiro U-Boot 源码，由 **Orangeyoo**（Orangeyoo@50848）移植和维护。
它不是 Gemtek、Airoha、任何运营商、LinkEase/iStoreOS、pbs05 或 OpenWrt 的官方产品。

各文件和二进制组件继续适用其上游许可证与版权声明。本仓库原创的移植代码、设备树、构建脚本和文档，在没有其他文件级声明时采用 `GPL-2.0-or-later`；该许可不覆盖、也不重新授权第三方组件。上游许可证全文见 `COPYING`、`LICENSES/`，以及各软件包与源码目录内的声明。

**不在本仓库范围内**：Wiro 自动刷机、Wiro 救砖两个 Windows 工具及其服务端为赞助开发配套工具（用于分摊长期研发、真机与 AI Token 成本，保障项目持续更新），只以二进制形式在 Releases 中分发，不适用本仓库的开源许可证；不想赞助的用户可完全免费使用本仓库的开源固件与手动刷机方案。

Releases 中的固件 Wiro iStore 1.1 由本分支的代码构建；1.0 由改名前的代码构建，除设备名称相关的标识和文字外与 1.1 相同。

## 本项目原创部分（Orangeyoo）

| 位置 | 内容 |
|---|---|
| `target/linux/airoha/dts/an7581-gemtek-xg2010g-wiro.dts` | XG2010G 设备树（闪存布局、PON / 网口 / PCS / PHY 拓扑、复位与 LED GPIO） |
| `target/linux/airoha/image/an7581.mk`（`Device/gemtek_xg2010g-wiro`）、`an7581/base-files/` | 镜像配方、任何一项校验不过就拒绝写入的升级策略、端口默认角色 |
| `target/linux/airoha/patches-6.18/9999-423` … `9999-426`、`9999-26` | PPE 多 SerDes 端口选口、GDM4 每口独立 QoS 通道与缓冲背压、MIB 计数清零、10G USXGMII 链路复位修复 |
| `package/wiro-brand/`、`package/wiro-lanport/`（`wiro-netplan`、`luci-app-wiro-net`、`luci-proto-lanport`） | 出厂默认值；端口角色、多 WAN、单线多拨、链路聚合 |
| `package/airoha-pon/openwrt-pon-drivers/airoha-xpon/src/airoha-xpon-gpon*` | G.984 GPON 线路支持（协议层移植自 Sirherobrine23 airoha_kernel 的 GPON 驱动）与 `omci0` / `oam0` 链路类型 |
| `package/airoha-pon/openwrt-pon-userspace/luci-app-pon/.../view/pon/internet.js` | PON「上网设置」页面 |
| `project/` | 可复现构建、源码锁定、镜像校验（gate）与离线测试 |
| `uboot-1.0` 分支 | 基于 pbs05/uboot-an758x：Wiro 品牌的 Web 恢复控制台（三个标签页、分块进度、5 秒自动重启）、按住 Reset 1.5 秒进入恢复模式、默认地址 `192.168.255.1` |

## 上游项目

| 项目 | 在本项目中的用途 | 许可证 |
|---|---|---|
| [OpenWrt](https://openwrt.org) | 构建系统与基础系统（主线） | GPL-2.0-only 等，见各包 |
| [Linux](https://kernel.org) 6.18 | 内核：上游源码包 + 本树补丁集 | GPL-2.0 |
| [pbs05](https://github.com/pbs05)（openwrt-pon-drivers、openwrt-pon-userspace、ponwrt、uboot-an758x） | Airoha xPON 内核模块、PON 用户态（ponctl、pond）、LuCI PON / IPTV 应用、内核补丁 9999-420..422 与 748，以及 Wiro U-Boot 的 Web Recovery 基础 | GPL-2.0-only（驱动、用户态）；Apache-2.0（LuCI 应用） |
| [Sirherobrine23 airoha_kernel](https://github.com/Sirherobrine23/airoha_kernel) | AN7581 内核参考源码（子模块，不参与固件构建）；GPON PLOAM 协议层来源 | GPL-2.0 |
| [iStoreOS / LinkEase](https://github.com/istoreos/istoreos) | iStoreOS 基座：界面、iStore 商店、QuickStart | 见各包 |
| [U-Boot](https://source.denx.de/u-boot/u-boot) | 2026.07 基线、lwIP 网络栈 | GPL-2.0+ 等，见 `Licenses/` |
| [luci-theme-argon](https://github.com/jerrykuku/luci-theme-argon) | 界面主题 | 见原项目 |
| [OpenClash](https://github.com/vernesong/OpenClash)、[PassWall](https://github.com/Openwrt-Passwall/openwrt-passwall)、[Nikki](https://github.com/nikkinikki-org/OpenWrt-nikki) | 代理客户端 | 见原项目（Nikki 为 GPL-3.0-or-later） |
| [mwan3](https://github.com/openwrt/packages/tree/master/net/mwan3) / luci-app-mwan3 | 多 WAN 负载均衡与故障切换 | 见原项目 |
| [luci-app-dockerman](https://github.com/lisaac/luci-app-dockerman)、luci-lib-docker、luci-app-diskman | Docker 与磁盘管理界面 | AGPL-3.0，完整源码在本仓库 `package/` 下 |
| EN7572 光模块 MD32 固件（`A60993.elf.pm` / `A60993.elf.dm`） | 光前端控制器固件（二进制），随 pbs05 openwrt-pon-drivers 分发 | 见 [pbs05/openwrt-pon-drivers](https://github.com/pbs05/openwrt-pon-drivers) |

## 第三方源码的锁定方式

第三方源码以 git 子模块固定版本（见 `.gitmodules` 与 `project/source-lock.json`）。构建所需的少量修改提交保存在 Orangeyoo 账号下各上游项目的 fork 分支里，内容均为原创并与上游许可证兼容：

| fork 分支 | 内容 |
|---|---|
| `orangeyoo/packages` → `xg2010g-1.0` | `net/igmpproxy`：修复路由老化时的 use-after-free 崩溃；可配置的下游 IGMP 查询定时器 |
| `orangeyoo/luci` → `xg2010g-1.0` | 把 `contrib/package` 下的 4 个包移到顶层 `package/`，便于 OpenWrt feed 扫描（无内容改动） |
| `orangeyoo/airoha_kernel` → `xg2010g-1.0` | 参考用内核分支（不参与固件构建）：网口命名、PPE NBQ、SNFI 绑定 |
| `orangeyoo/openwrt-passwall` → `xg2010g-1.0` | 固定上游提交 `9af9f91f`，保证该提交始终可获取 |

## 致谢

感谢 [pbs05](https://github.com/pbs05)、[Sirherobrine23](https://github.com/Sirherobrine23)、[YYH2913](https://github.com/YYH2913)，感谢以上所有上游开源项目的作者，也感谢 AI 助手 GPT、Claude 和 GLM 在移植过程中提供的帮助。

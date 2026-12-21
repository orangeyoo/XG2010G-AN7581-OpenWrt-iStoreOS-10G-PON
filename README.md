<p align="center">
  <img src="docs/images/wiro-logo.png" width="260" alt="Wiro XG2010G 刷机">
</p>

<h1 align="center">XG2010G 刷机 · 免拆机免 TTL 一键刷 OpenWrt / iStoreOS</h1>

<p align="center">
  <b>Gemtek XG2010G 10G PON 光猫 · Airoha AN7581（EN7581）· 2×10G + 2.5G + 1G 网口 · XG-PON / GPON</b><br>
  不拆壳、不接线、不敲命令、全程不用按 Reset，15～20 分钟刷好 Wiro iStoreOS 固件
</p>

<p align="center">
  <a href="https://wzyp.cn/shop/155QK568"><img src="docs/badges/buy-zh.svg" alt="购买 XG2010G 刷机密钥"></a>
  <a href="../../releases/latest"><img src="docs/badges/download-zh.svg" alt="下载 XG2010G 一键刷机工具"></a>
</p>

<p align="center">
  <a href="../../releases/latest"><img src="docs/badges/release-zh.svg" alt="最新版"></a>
  <a href="../../releases"><img src="docs/badges/downloads-zh.svg" alt="下载量"></a>
  <a href="#会员群"><img src="docs/badges/group-zh.svg" alt="会员群"></a>
  <img src="docs/badges/pon-zh.svg" alt="PON: XG-PON, GPON, 10G-EPON">
  <img src="docs/badges/soc-zh.svg" alt="SoC: Airoha AN7581">
  <img src="docs/badges/ports-zh.svg" alt="网口: 2×10G + 2.5G + 1G">
  <img src="docs/badges/kernel-zh.svg" alt="kernel: Linux 6.18, PPE 硬件转发">
  <img src="docs/badges/10g-zh.svg" alt="10G 实测 9.0 Gbps">
  <img src="docs/badges/istoreos-zh.svg" alt="iStoreOS">
  <a href="ATTRIBUTION.md"><img src="docs/badges/license-zh.svg" alt="许可证"></a>
</p>

<p align="center">
  <a href="#一键刷机">一键刷机</a> ·
  <a href="#三步刷好">三步刷好</a> ·
  <a href="#固件亮点">固件亮点</a> ·
  <a href="#实测速度">实测速度</a> ·
  <a href="#原厂-factory-信息修复">丢原厂bin/变MAC修复</a> ·
  <a href="#常见问题">常见问题</a> ·
  <a href="../../releases/latest">下载</a> ·
  <a href="https://orangeyoo.github.io/xg2010g/">官网介绍</a> ·
  <a href="https://orangeyoo.github.io/compare/">三款机型对比</a> ·
  <a href="README-EN.md">English</a>
</p>

---

> **30 秒参数速览（Gemtek XG2010G 万兆光猫路由一体机）**：基于达发四核 ARM64 **Airoha AN7581（EN7581）** 平台，机身集成 **PON 光纤口（XG-PON / GPON / 10G-EPON）+ 2×10G（RTL8261N）+ 1×2.5G + 1×1G 网口**，是替代“运营商光猫 + 高发热 10G 猫棒 + 软路由”的一体化终极方案。使用 **Wiro 一键自动刷机**无需拆机、无需接 TTL、全程不用按 Reset，15～20 分钟自动整片备份 512 MB 原厂闪存并刷入 **主线 OpenWrt（Linux 6.18）+ iStoreOS**；XG-PON 已在真实 OLT 认证通过，PPE 硬件流表转发 10G 实测 **9.0 Gbps（4 核 CPU 占用 0%）**。

## 一键刷机

<p align="center"><img src="docs/images/autoflash-main.png" width="760" alt="XG2010G 一键刷机工具 Wiro 自动刷机（XG2010G 光猫，12 步全自动）"></p>

XG2010G 出厂是运营商定制的光猫固件。常规刷 OpenWrt 的办法要拆壳找串口、接 TTL、手工备份分区、改引导，步骤多，一步出错就可能变砖。

**Wiro 自动刷机**把这些全部自动化了：

| | 传统 TTL 刷机 | **Wiro 一键刷机** |
|---|---|---|
| 拆机 | 要拆壳找串口 | **不用拆** |
| 工具 | USB-TTL 模块、杜邦线、TFTP 软件 | **一根网线** |
| 操作 | 改 IP、敲十几条命令 | **全程不用按 Reset**，点「开始刷机」就行 |
| 时间 | 1～2 小时 | **15～20 分钟** |
| 原厂备份 | 手动逐分区备份 | **自动整片备份** 512 MB，生成救砖包 |
| 刷坏了 | 只能再拆机接 TTL | **Wiro 救砖**一键恢复原厂 |
| 售后 | 自己琢磨 | **会员群**答疑 + 后续固件更新 |

| Web 恢复控制台：刷固件有实时进度 | 写完自动回读校验，5 秒后重启 |
|---|---|
| <img src="docs/images/uboot-recovery-flashing.png" width="400" alt="XG2010G Wiro U-Boot Web 恢复控制台正在写入固件"> | <img src="docs/images/uboot-recovery-done.png" width="400" alt="固件更新成功，回读校验通过"> |

### 赞助开发与会员权益

- **[点这里赞助开发并获取一键刷机密钥](https://wzyp.cn/shop/155QK568)**：一个密钥绑定一台设备，可以在这台设备上刷 **2 次**，中途失败不计次数
- 赞助后加入**会员群 1061612207**：作者与群友**及时解答刷机与使用问题**，并抢先获取**领先开源仓库 2 个版本**的第一手固件更新
- **为什么采用赞助开发**：10G 硬件转发与 PON 驱动的底层移植、排错和持续迭代消耗了大量的真机与 AI 研发 Token 成本；赞助收入全部用于保障固件更长久地更新维护。**不想赞助也完全可以免费使用本仓库的开源固件与手动刷机方案**

## 三步刷好

1. **下载**：到 [Releases](../../releases/latest) 下载 `Wiro-AutoFlash-XG2010G-1.1.zip`（已包含固件和校验文件），完整解压
2. **连接**：网线接设备的 **LAN4 口（1G 口）**，电脑保持能上网；右键程序「以管理员身份运行」，确认固件已自动选中，输入密钥和机身标签上的 Admin Password，点「开始刷机」
3. **等它跑完**：**全程不用按 Reset**，12 步自动完成，完成后浏览器打开 `192.168.1.1`

单独下载固件时，把固件和 `SHA256SUMS` 放在**同一个文件夹**，刷机工具会核对校验值。

图文教程：[XG2010G 刷机与救砖教程（PDF）](docs/XG2010G-Flashing-Guide-ZH.pdf)

**救砖包自动保存**：刷原厂机时，原厂引导、设备身份数据和原厂系统会整片备份到 `Backups\` 文件夹（`restore-fullflash.bin` 512 MB + `SHA256.txt`）。设备身份每台机器独一无二，请把这两个文件一起复制到 U 盘或网盘。

## 固件亮点

Wiro iStore 把 XG2010G 从运营商定制的原厂光猫固件，完整移植到 **OpenWrt 主线（Linux 6.18）+ iStoreOS**：

| | |
|---|---|
| **10G 硬件转发** | PPE 硬件流表默认开启，实测 **9.0 Gbps**，路由器 CPU 占用 **0%** |
| **2.5G 满速** | 2.5G 口单线程 **2.04 Gbps**，跑满线速 |
| **10G 口不掉线** | 修复 RTL8261N 10G 口插拔、变速后链路卡死：同速不重置，变速稳定重协商 |
| **光猫功能** | XG-PON / GPON / 10G-EPON 线路模式，SN 与 Registration-ID 认证，光功率和线路状态实时显示；XG-PON 线路已在真实 OLT 上实测通过 |
| **每个网口随便改** | 4 个网口都能设成 LAN、光纤桥接、WAN（PPPoE / DHCP / 静态）、IPTV、链路聚合 |
| **多宽带叠加** | 多 WAN 负载均衡与故障切换（mwan3）、单线多拨（macvlan）、链路聚合（bonding），一页配置 |
| **Web 恢复控制台** | 配置刷坏了不用拆机：按住 Reset 进 `192.168.255.1` 网页重刷固件、升级 U-Boot、导出分区备份 |
| **iStoreOS** | iStore 应用商店、QuickStart 首页向导、Argon 主题、中文界面 |
| **常用插件** | OpenClash、PassWall、Nikki（mihomo）、Docker、AdGuardHome、DDNS（Cloudflare / DNSPod）、ttyd、磁盘管理 |

## 实测速度

2026-11-22 实测，Wiro iStore 1.0（1.1 与它的软件包完全相同，只改了设备名称相关的标识和文字），iperf3 3.22，电脑为 HPE 10G 双口网卡 + Realtek 2.5G 网卡。流量经路由器 NAT 转发并走 PPE 硬件流表。

| 项目 | 结果 |
|---|---|
| 10G 口 下行 | **8.9～9.0 Gbps**（16 线程） |
| 10G 口 上行 | **7.4～9.3 Gbps**（16 线程） |
| 2.5G 口 | 单线程 **2.04 Gbps** · 4 线程 **2.03 Gbps**（线速） |
| 10G + 2.5G 同时跑 | 10G 口 **7.55 Gbps** + 2.5G 口 **1.28 Gbps** |
| 连续运行 | 6 轮 × 100 秒 10G 上下行交替压测（约 600 GB），不掉速、不掉线 |
| 10G 口插拔 / 变速 | 同速重协商 6/6、1G ↔ 10G 切换 6/6，全部自动恢复 |
| PON 线路 | XG-PON 注册、认证、业务开通在真实 OLT 上实测通过 |
| CPU 占用 | 以上全部测试中路由器 4 个核 **0%** |

注：以上为路由器自身网口之间的转发实测；PON 口速率取决于运营商套餐和光路。GPON 和 EPON 线路有驱动支持，尚未在真实 OLT 上实测，使用结果欢迎反馈。多线叠加、单线多拨、链路聚合的配置界面已内置，多线实测数据待补。

## 原厂 Factory 信息修复（丢原厂 bin / 重启变 MAC）

如果你之前**没有备份原厂 `restore-fullflash.bin`**、或误点「重建 UBI」导致 `factory` 卷为空，出现**每次重启网口 MAC 随机变化、光猫 SN/FSAN 丢失、后台升级异常**，无需拆机也不用找别人的备份，可直接通过云端工具对照**机身背面标签**重新合成专属 2 MiB `factory.bin`：

- **在线修复入口**：**[https://loopedu.com/2010/factory](https://loopedu.com/2010/factory)**（输入已有 XG2010G 刷机密钥即可使用，**不消耗刷机次数**，1 个密钥绑定 1 台设备 MAC）
- **完整图文教程**：[XG2010G 丢原厂备份 / 重启变 MAC 修复指南（FACTORY-REPAIR-ZH.md）](FACTORY-REPAIR-ZH.md)
- **三步速览**：① 在云端输入机身背面的 `MAC / Serial no. / FSAN ID / CLEI` 下载 `factory-*.bin` → ② 电脑直连 LAN4（静态 IP `192.168.255.2`）进 `http://192.168.255.1` → ③ 展开「设备维修 → 板级数据（Factory）」直接上传写入（**切勿点重建 UBI**），重启即永久固定原厂 MAC。

> 若你手头保留着 512 MiB 原厂救砖包（`restore-fullflash.bin`），新版 Wiro U-Boot（`192.168.255.1`）的「板级数据（Factory）」也已支持直接上传 512 MiB 救砖包并自动提取 2 MiB 身份数据注入 `factory` 卷。

## 常见问题

**问：XG2010G 能刷 OpenWrt 吗？需要拆机接 TTL 吗？**
答：能。用 Wiro 一键刷机不需要拆机，也不需要 TTL，一根网线即可。

**问：XG2010G 刷机要按 Reset 吗？**
答：一键刷机全程不用按 Reset，也不用听声音提示，点「开始刷机」后等它跑完即可。

**问：刷坏了怎么办？**
答：只是配置坏了进不去后台，按住 Reset 进 Web 恢复控制台（`192.168.255.1`）重刷固件。要彻底还原原厂，用配套的 Wiro 救砖写回救砖包。刷机中途失败，用同一个密钥重新刷，不计次数。

<p align="center"><img src="docs/images/rescue-main.png" width="640" alt="XG2010G Wiro 救砖工具（刷回原厂）"></p>

**问：没备份原厂 bin / 重建 UBI 后重启变 MAC、找不到 factory.bin 怎么办？**
答：打开云端工具 **[https://loopedu.com/2010/factory](https://loopedu.com/2010/factory)**，填入刷机密钥（不消耗刷机次数）和机身背面标签上的 MAC、Serial no.、FSAN ID、CLEI，即可生成专属 2 MiB `factory.bin`。再进 `http://192.168.255.1` 的「设备维修 → 板级数据（Factory）」直接上传写入（**不要点重建 UBI**），重启即可恢复永久固定 MAC。详见 [图文修复教程](FACTORY-REPAIR-ZH.md)。

**问：还能刷回原厂吗？**
答：能。刷原厂机时会自动生成 512 MB 救砖包，原厂引导、设备身份和原厂系统都在里面，用 Wiro 救砖整片写回。

**问：刷完怎么登录？**
答：浏览器打开 `http://192.168.1.1`，账号 `root`，初始密码 `password`。光纤口是默认 WAN，4 个网口默认都是 LAN。

**问：刷完还能当光猫用吗？PON 怎么设置？**
答：能。固件内置完整的 PON 驱动和设置界面，XG-PON 线路已在真实 OLT 上实测通过。在「网络 → PON」的「配置」里选择线路模式（XG-PON / GPON / 10G-EPON），填写运营商给的 SN 和 Registration-ID；再切到「上网设置」选 PPPoE 拨号或 DHCP。也可以在「端口与宽带」把某个网口设成光纤桥接，交给下游路由器拨号。

**问：10G 口可以当 WAN 口拨号吗？**
答：可以。在「网络 → 端口与宽带」把任意网口设成 WAN，选 PPPoE、DHCP 或静态地址；也可以把几个口做成链路聚合或多线叠加。

**问：已经在用 1.0 的设备怎么升到 1.1？**
答：1.1 把设备的内部标识改成了正确的型号，所以 1.0 的后台升级和 1.0 的恢复控制台都会拒绝 1.1 镜像，这是预期的保护。
按住 Reset 进 Web 恢复控制台（`192.168.255.1`），先在「更新 U-Boot」页刷入 1.1 的 `bl31-u-boot.fip`，
再回到「更新系统固件」页刷入 1.1 固件。过程会清空配置，需要重新设置上网和 PON。用一键刷机刷原厂机不受影响。

**问：以后怎么升级？**
答：在管理页面「系统 → 备份/升级」上传新的 `*-sysupgrade.itb`；进不去后台时用 Web 恢复控制台重刷。两种方式都不需要密钥。

**问：固件开源吗？**
答：固件和 Wiro U-Boot 按 GPL 免费开源，源码在本仓库，不想赞助可直接免费使用；一键刷机和救砖工具是赞助开发配套工具（用于分摊研发与 AI Token 成本，并附赠会员群及时答疑及领先开源 2 个版本的抢先固件），只在 Releases 提供成品。

**问：密钥能给别的设备用吗？**
答：不能。一个密钥绑定一台设备，可刷 2 次。多台设备需要分别赞助获取，也可免费使用本仓库的开源版本手动刷机。

**问：相比“10G PON 猫棒 + 软路由”，XG2010G 刷 OpenWrt 有什么优势？**
答：万兆 SFP+ 猫棒功耗与发热量极大（常达 70～85°C），易出现高温降速、断流与交换机兼容性问题；XG2010G 作为独立散热的原生 AN7581 光猫路由一体机，既保留真实 OLT 验证通过的 XG-PON 光路管理与实时光功率显示，又自带 **2×10G + 2.5G + 1G 电口**与 **0% CPU 占用的 9.0 Gbps PPE 硬件 NAT**，省去猫棒和软路由两笔开销。

**问：XG2010G 没有内置 Wi-Fi，下游搭配哪款万兆 Wi-Fi 7 路由器最划算？**
答：推荐用 XG2010G 放在弱电箱当万兆光猫主路由，10G 电口下联同门支持免拆机一键刷机的 **[Spectrum SBE1V1K（Askey RTQ7300T，高通 IPQ9574 三频 Wi-Fi 7）](https://github.com/orangeyoo/SBE1V1K-RTQ7300T-IPQ9574-OpenWrt-iStoreOS-WiFi7)** 或双 10G 电口的 **[Gemtek XR1710G（AN7581 + MT7996 三频 Wi-Fi 7）](https://github.com/orangeyoo/XR1710G-OpenWrt-iStoreOS-Community)** 做万兆 AP。详见 **[Wiro 全屋万兆选型与组网横评](https://orangeyoo.github.io/compare/)**。

## 下载

| 文件 | 用途 |
|---|---|
| `Wiro-AutoFlash-XG2010G-*.zip` | **一键刷机工具**（已包含固件和校验文件；需要密钥） |
| `wiro-istore-1.1-*-squashfs-sysupgrade.itb` | **系统固件**（一键刷机包里已附带；已装 Wiro 固件的设备在后台或恢复控制台升级用） |
| `SHA256SUMS` | 校验值（单独下载固件时，**必须和固件放同一个文件夹**，刷机工具会核对） |
| `Wiro-Rescue-XG2010G-*.zip` | 救砖工具（刷回原厂） |
| `bl31-u-boot.fip` | Wiro U-Boot（一键刷机已内置；恢复控制台里升级 U-Boot 用） |
| `XG2010G-Flashing-Guide-ZH.pdf` | 刷机与救砖图文教程 |

→ **[前往 Releases 下载](../../releases/latest)** · **[赞助会员获取密钥](https://wzyp.cn/shop/155QK568)**

## 同系列万兆硬件固件（Wiro 产品矩阵）

| 机型 | 硬件平台与形态 | 核心亮点 | 入口 |
|---|---|---|---|
| **Gemtek XG2010G 万兆光猫** | 达发 Airoha AN7581 · 10G PON 光猫路由一体机 | **免拆机零按键全自动刷** · XG-PON 真实 OLT 通过 · 双 10G 实测 **9.0 Gbps（CPU 0%）** | 当前仓库 · [官网专页](https://orangeyoo.github.io/xg2010g/) |
| **Spectrum SBE1V1K（Askey RTQ7300T）** | 高通 IPQ9574 + 3×QCN9224 · 三频 Wi-Fi 7 路由 | **免拆机免 TTL 一键刷** · 6GHz 320MHz Mesh · 10G 实测 **7.72 Gbps** | [GitHub 仓库](https://github.com/orangeyoo/SBE1V1K-RTQ7300T-IPQ9574-OpenWrt-iStoreOS-WiFi7) · [官网专页](https://orangeyoo.github.io/sbe1v1k/) |
| **Gemtek XR1710G** | 达发 AN7581 + MT7996 · 双 10G 三频 Wi-Fi 7 路由 | 双 10G 电口 + 6GHz 802.11s 专线 Mesh · PPE 实测最高 **9.835 Gbps** | [GitHub 仓库](https://github.com/orangeyoo/XR1710G-OpenWrt-iStoreOS-Community) · [官网专页](https://orangeyoo.github.io/xr1710g/) |

→ 查看组网拓扑与横评：**[Wiro 万兆 Wi-Fi 7 路由器与 10G PON 光猫选型指南](https://orangeyoo.github.io/compare/)**

## 开源与致谢

固件和 Wiro U-Boot 按 GPL 免费开源：固件源码见分支 [`source-1.0`](../../tree/source-1.0)，U-Boot 源码见分支 [`uboot-1.0`](../../tree/uboot-1.0)；不想赞助或动手能力强的用户可以直接免费使用开源版本并参考 [手动刷机说明](FLASHING-GUIDE.md)。一键刷机、救砖工具为**赞助开发配套工具**（分摊持续研发与 AI Token 成本，赞助会员可进群获及时答疑并抢先体验领先开源 2 个版本的一手固件）。许可证详见 [ATTRIBUTION.md](ATTRIBUTION.md)。

固件和 U-Boot 由 **Orangeyoo** 移植和维护。感谢 [pbs05](https://github.com/pbs05)、[Sirherobrine23](https://github.com/Sirherobrine23)、[YYH2913](https://github.com/YYH2913)，以及所有上游开源项目（OpenWrt、Linux、U-Boot、iStoreOS 等）的作者，也感谢 AI 助手 GPT、Claude、GLM。

## 会员群

作者 **Orangeyoo** · QQ **50848** · 会员群 **1061612207**（[赞助开发获取密钥](https://wzyp.cn/shop/155QK568)后可加入）

本项目为非官方社区固件，与 Gemtek、Airoha、各运营商、OpenWrt、iStoreOS 均无关。刷机有风险，因刷机造成的损坏由使用者自行承担。

<sub>XG2010G 刷机 · XG2010G OpenWrt · XG2010G iStoreOS · XG2010G 固件 · Gemtek XG2010G · Airoha AN7581 OpenWrt · EN7581 OpenWrt · 10G PON 光猫刷机 · 万兆光猫 OpenWrt · XG-PON 光猫 OpenWrt · GPON 光猫 OpenWrt · 光猫刷 OpenWrt · 免拆机刷机 · 免 TTL 刷机 · 一键刷机 · 救砖 · XG2010G 重启变 MAC · XG2010G 随机 MAC · XG2010G 丢原厂备份 · XG2010G 没有原厂 bin · XG2010G factory.bin 修复 · XG2010G 重建 UBI 变 MAC · XG2010G DSD 恢复</sub>

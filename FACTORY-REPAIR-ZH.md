# XG2010G 丢原厂备份 / 重启变 MAC / factory.bin 丢失修复教程

> 适用场景：**Gemtek XG2010G（Airoha AN7581 / EN7581）** 刷 OpenWrt / iStoreOS 后，因**未备份原厂 `restore-fullflash.bin`、误点「重建 UBI」、或从其他固件转刷导致 `factory` 卷为空（0 字节）**，出现以下症状：
> - 每次重启网口 **MAC 地址随机变化**（`br-lan` / `eth0` / `lan1~lan4` / `pon0` 变成随机 MAC）
> - 设备身份（`Serial no.` / `FSAN ID` / `CLEI`）丢失，光猫默认 SN 异常
> - Web 后台或部分升级校验异常

## 在线修复入口（Wiro 客户专属，不消耗刷机次数）

- **云端修复地址**：**[https://loopedu.com/2010/factory](https://loopedu.com/2010/factory)**
- **购买刷机密钥**：[https://wzyp.cn/shop/155QK568](https://wzyp.cn/shop/155QK568)（已有 XG2010G 刷机密钥可直接使用，**不消耗刷机次数**；1 个密钥永久绑定 1 台设备 MAC）

> 原理说明：只需对照 XG2010G **机身背面标签**填入 `MAC`、`Serial no.`、`FSAN ID`、`CLEI`，云端即可结合同型号原厂 PON/板级校准模板在内存中实时合成标准的 **2 MiB `factory-*.bin`**（偏移量与原厂 `dsd` 分区逐字节对齐），直接下载到本地，不占用服务器存储。

---

## 四步图文修复流程

### 第 1 步：查看机身背面标签，生成专属 `factory-*.bin`

翻转 XG2010G 查看底部白色标签，打开 **[https://loopedu.com/2010/factory](https://loopedu.com/2010/factory)**，输入刷机密钥和机身背面的 4 项参数（自动兼容大小写、中英文冒号/横杠，填错位数会实时提醒）：

1. **MAC 地址**（12 位十六进制，如 `00:58:28:B8:90:ED`）
2. **序列号 Serial no.**（17 位字母数字，如 `XG2010G2412002520`）
3. **FSAN ID**（12 位字母数字，如 `AXON10501E26`）
4. **CLEI**（10 位字母数字，通常为 `BVMN500GRA`）

点击下载生成专属的 `factory-序列号.bin`（精确 `2,097,152` 字节 / 2 MiB）。

<p align="center"><img src="docs/images/factory-label-guide.jpg" width="680" alt="XG2010G 机身背面标签 MAC 序列号 FSAN ID CLEI 位置说明"></p>

### 第 2 步：电脑直连 LAN4 并进入 Wiro U-Boot 恢复控制台

1. 网线一端接电脑，另一端接 XG2010G 的 **LAN4（1G 口）**。
2. 将电脑有线网卡 IPv4 设为静态：`192.168.255.2`，子网掩码 `255.255.255.0`（网关、DNS 留空）。
3. 进入恢复模式：设备先**断电** → 插电后看 10G 口指示灯，**黄灯跳闪、绿灯熄灭时按住 RESET 不放** → 待面板绿色状态灯**快闪约 5 秒后松开**。
4. 浏览器打开 `http://192.168.255.1` 进入 Wiro U-Boot 恢复控制台。

### 第 3 步：直接上传「板级数据（Factory）」并重启

> **重要提醒：千万不要点击「重建 UBI」！** 重建 UBI 会清空现有固件和全部配置；直接上传板级数据仅覆盖 `factory` 卷，不影响现有系统与配置。

1. 展开页面下方「**设备维修（一般不需要）**」，找到「**板级数据（Factory）**」。
2. 点击「**选择文件**」，选中第 1 步下载的 `factory-*.bin`（2.0 MiB）。
3. 点击「**上传并写入**」，等待页面底部「操作进度」提示写入并回读校验完成。
4. 写完后点击上方「**启动系统**」（或「**重启**」）。

<p align="center"><img src="docs/images/factory-uboot-guide.png" width="720" alt="XG2010G Wiro U-Boot 恢复控制台上传板级数据 Factory 操作示意"></p>

### 第 4 步：开机验证修复成功

将电脑有线网卡改回「**自动获取 IP 地址**」，等待约 1 分钟后浏览器访问 `http://192.168.1.1`：
- `pon0` 固定为机身标签上的原厂 MAC，`lan1 ~ lan4` 依次 `+1 ~ +4`；
- 重启 1～2 次后各网口 MAC 不再随机变化，光猫页面 SN / FSAN 显示正常，即修复完成。

---

<sub>关键词：XG2010G 重启变 MAC · XG2010G MAC 地址随机变化 · XG2010G 丢原厂备份 · XG2010G 没有原厂 bin · XG2010G restore-fullflash.bin 丢失 · XG2010G factory.bin 修复 · XG2010G 重建 UBI 变 MAC · XG2010G factory 卷为空 · XG2010G DSD 恢复 · Gemtek XG2010G AN7581 factory repair</sub>

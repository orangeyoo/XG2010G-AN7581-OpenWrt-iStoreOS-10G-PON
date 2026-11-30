# 工程说明与构建指南 / Engineering notes and build guide

本目录保存 Gemtek XG2010G 的 Wiro iStore 固件的构建脚本、配置种子、源码锁、测试和文档。面向用户的介绍见仓库首页 [../README.md](../README.md)。

English: this directory holds the build tooling, configuration seeds, source lock, tests and documentation. "快速开始" below is the supported way to reproduce the release build.

## 目录一览

| 路径 | 作用 |
|---|---|
| `scripts/sources.py` | 源码锁定与校验：`check` / `restore` / `configure` / `lock` / `bundle` |
| `scripts/build.py` | 串行构建入口：门禁 → 内核准备 → 全量编译 → 镜像校验，产物写入 `releases/<build-id>/` |
| `scripts/host_uci.py` | 用源码包里的 uci / libubox 编译主机版 `uci`，供离线测试使用（输出目录可用 `HOST_UCI_DIR` 指定） |
| `scripts/verify_images.py` | 镜像内容门禁：版本标识、PON 组件、升级策略、无关文件泄漏等 |
| `scripts/dts_driver_check.py` | 设备树与驱动绑定一致性检查 |
| `scripts/export_public.py` | 生成不含历史的公开源码快照，并拦截私钥、本机路径和构建主机名 |
| `config/xg2010g.config` | 可编辑的配置种子；`resolved.config` / `resolved.sha256` 记录发布版的最终配置 |
| `config/active-feeds.json`、`feed-packages.json` | 启用哪些 feed、安装哪些包 |
| `source-lock.json` / `source-lock.mk` | 子模块提交、内核源码包摘要、补丁集摘要 |
| `tests/` | 离线单元测试与契约测试 |
| `docs/` | PON 线路栈说明 |
| `recovery/` | Wiro U-Boot 恢复功能的源码锁与集成源码（完整 U-Boot 见 `uboot-1.0` 分支） |
| `provenance/import.json` | 基座提交与各子模块的来源记录 |

## 快速开始：复现发布版构建

环境：Ubuntu 22.04 / 24.04 或 WSL2，至少 80 GB 可用磁盘（全新克隆从零构建完成后实测占用约 63 GB）。首次构建需要联网下载源码包（约 5 GB）。

时间参考：主机工具约 6 分钟，交叉工具链约 17 分钟。工具链齐备之后，`build.py` 全程约 15 分钟。但全新环境的第一次全量编译还要从源码编译 PON 组件依赖的 Rust 工具链（含 LLVM）和 Go 工具链，在 88 逻辑核的机器上实测约 100 分钟，核数少的机器会更久。

```sh
# 1. 编译依赖（与 OpenWrt 主线相同，另加本树需要的 cmake 和 zstd）
sudo apt update
sudo apt install build-essential clang flex bison g++ gawk gcc-multilib g++-multilib \
  gettext git libncurses-dev libssl-dev python3 python3-setuptools python3-distutils \
  rsync unzip zlib1g-dev file wget curl cmake zstd subversion

# 2. 获取源码（含全部子模块）
git clone --recursive https://github.com/orangeyoo/XG2010G-AN7581-OpenWrt-iStoreOS-10G-PON.git
cd XG2010G-AN7581-OpenWrt-iStoreOS-10G-PON

# 3. 放入内核源码包，校验全部输入
mkdir -p dl
curl -L -o dl/linux-6.18.53.tar.xz https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-6.18.53.tar.xz
python3 -I project/scripts/sources.py check

# 4. 生成 feeds.conf 与包链接，并切换到发布版的最终配置
python3 -I project/scripts/sources.py configure
cp project/config/resolved.config .config

# 5. 下载全部源码包，编译主机工具与交叉工具链
#    以 root 身份构建必须带上这一行，否则 tools/tar 的 configure 会拒绝执行
export FORCE_UNSAFE_CONFIGURE=1
make -j"$(nproc)" download
make -j"$(nproc)" tools/compile
make -j"$(nproc)" toolchain/compile
#    主机版 apk 和 json-c 是主机包，tools/compile 不会生成；第 6 步一开始就要用
make -j"$(nproc)" package/libs/libjson-c/host/compile package/system/apk/host/compile

# 6. 构建（自带门禁：干净工作树、源码锁、配置摘要、离线测试、镜像校验）
python3 -I project/scripts/build.py --jobs "$(nproc)"
```

产物在 `releases/<build-id>/`：`*-squashfs-sysupgrade.itb`（升级与刷机用）、`*-initramfs-recovery.itb`（内存恢复镜像）、`sha256sums`、`*.manifest`，以及各阶段日志和 `evidence.json`。

说明：

- `build.py` 要求工作树干净、`.config` 与 `project/config/resolved.sha256` 一致，并先运行 `sources.py check` 和全部离线测试；任何一项不通过都不会开始编译。
- `make download` 要在 `build.py` 之前执行：`build.py` 的第一阶段要用 `dl/` 里的 uci / libubox 源码包编译主机版 `uci`。`airoha-pond` 依赖的 Rust 主机工具链在编译时还会从 static.rust-lang.org 下载 bootstrap 组件。
- 以 root 身份构建时，GNU 的 configure 会直接报错退出（`you should not run configure as root`），所以第 5 步先导出 `FORCE_UNSAFE_CONFIGURE=1`；`build.py` 也会自动设置。非 root 用户带上这一行同样没有影响。
- 主机版 `apk` 和 json-c 在本树里是主机包（`package/system/apk`、`package/libs/libjson-c`），`make tools/compile` 不会生成它们。第 6 步一开始就要用（编译主机版 `uci`、校验内核包版本号），所以第 5 步单独编一次；缺了它们 `build.py` 会在开头停下，并在日志里给出这条命令。
- 上述步骤已在一份全新的 `git clone --recursive` 副本里从零走通（Ubuntu 22.04、WSL2、root 用户）：下载、主机工具、交叉工具链、两个主机包、`build.py` 全量构建和镜像校验全部通过，固件清单 411 个包，与发布版一致。
- make 靠文件时间戳判断依赖。日志里出现 `Clock skew detected` 或 `modification time ... in the future`，说明构建期间系统时钟发生过跳变（WSL2 上偶见）。打包步骤现在在重跑时能拿到同样的环境，LuCI 包不会因此失败；重新运行 `build.py` 会从断点继续。
- 自己编出的镜像与 Release 里的镜像校验值不会相同，这是正常的：LuCI 包和 `base-files` 的版本号取自 git 历史，公开仓库是完整历史，而发布版的构建树里这些子模块只保留了截断的历史；内核模块版本里的 `VERMAGIC` 随构建环境变化；二进制里还带有构建目录、编译时间和工具链标记。源码内容和包的集合是一致的。

## 修改源码之后

提交各仓库 → 在主仓库更新子模块指针 → `python3 -I project/scripts/sources.py lock` → 运行 `sources.py configure` 并用 `make defconfig` 的结果更新 `project/config/resolved.config` 与 `resolved.sha256` → 再运行 `build.py`。同一时间只能运行一个 OpenWrt make，不要在编译进行中执行 feeds / defconfig。

## 测试与发布快照

```sh
python3 -I -m unittest discover -s project/tests -v
python3 -I sources/airoha-kernel/tools/testing/selftests/drivers/net/airoha_offline.py
python3 -I project/scripts/export_public.py --out ../xg2010g-public   # 生成公开快照，不会推送
```

测试的前置条件：FIT 镜像的三项契约测试要用主机工具 `mkimage`（`make tools/compile`），内核包版本号的一项要用主机版 `apk`，都在上面第 5 步里。恢复控制台的主机测试要用 U-Boot 里的 JSON 解析头文件，默认找仓库旁边的 `../uboot-an758x-pbs05/include`；公开仓库可以直接用 `uboot-1.0` 分支：

```sh
git worktree add ../xg2010g-uboot uboot-1.0
UBOOT_REF_INC="$PWD/../xg2010g-uboot/include" python3 -I -m unittest discover -s project/tests -v
```

不设置 `UBOOT_REF_INC` 且默认路径不存在时，这项测试自动跳过，不影响 `build.py`。

源码、离线测试、构建、镜像校验和硬件验证是不同的状态；构建通过不等于硬件验证通过。设备、序列号、闪存、bootloader、uenv、DSD 和校准数据的写入不在这份说明的授权范围内；工厂备份和密钥永远不进 Git 和 Releases。

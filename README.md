# 佳伯 Z1 Bootloader

佳伯 Z1（MT6572，工程名 `j72_z1`）的 Preloader 和 Little Kernel。源码基于 [MTK6572](https://github.com/li127832919/MTK6572/tree/a5e667b78cd7f3e01428faf6a740a94a780e611b)，构建所需的板级配置、镜像头模板和旧版 ARM GCC 随仓库提供。

## 编译

在 x86 Linux 上使用 Bash、GNU Make、Perl、Python 2/3、`bc` 和 `flock`。构建工具包含 32 位 Linux 程序，64 位系统需能运行这些程序。以下命令在仓库根目录执行。

### PMT 版

```sh
tools/j72_z1/build-preloader.sh pmt "$PWD/out/preloader-pmt"
tools/j72_z1/build-lk.sh "$PWD/out/lk-pmt"
```

### GPT 版

```sh
tools/j72_z1/build-preloader.sh gpt "$PWD/out/preloader-gpt"
JIABO_Z1_GPT=yes tools/j72_z1/build-lk.sh "$PWD/out/lk-gpt"
```

Preloader 镜像名为 `preloader_j72_z1.bin`，LK 镜像名为 `lk.bin`。两种版本都使用同一份板级配置。GPT 版支持读取 GPT，并在磁盘上没有 GPT 时回退到旧分区布局。

开机时按住跟读键进入启动菜单，默认选中 Recovery。用方向上、下键切换，按实体确认键进入选中的模式。GPT 版也可以在开机时按住复读键直进 Fastboot。

可用 `python3 tools/j72_z1/test-gpt.py` 在主机验证 GPT 解析。

# 手机号码估价工具

一款 Windows 桌面小工具，用数字规律估算手机号码的参考溢价。支持 41 个国家和地区。联网时下载公开号段表，号码校验、归属地匹配和估价都在本机完成。

![输入示例号码后的估值、号段和加分规则](docs/preview.png)

## 使用方法

1. 选择国家或地区。美国与加拿大共用 `+1`，请分别选择。
2. 输入一个号码，例如 `139 0100 8888`、`+86 139-0100-8888` 或 `0086 13901008888`。也支持全角数字、括号和部分地区的国内拨号前缀，例如日本的 `090-1234-5678`。
3. 按 **Enter** 估价。修改号码或切换地区会清除旧结果。错误输入会保留，方便修正。

**Esc** 清空并返回输入框，**Ctrl+A** 全选号码，**Tab / Shift+Tab** 切换控件。下拉列表展开时，Enter 和 Esc 由列表处理。焦点在清空按钮时，Enter 会执行清空。

区号须与所选地区一致。位数提示按去掉国际区号和国内拨号前缀后的号码计算。复杂的长途接入码、分机和多号码文本请先手动整理。

## 数据来源与隐私

启动时先读取当前用户的缓存目录 `%LOCALAPPDATA%\PhoneNumberValueEstimator\Cache`。仅对缺失、未通过解析校验或已满 **7 天** 的文件发起下载，程序持续运行时每小时检查一次。关闭程序后不会创建计划任务或常驻进程。

| 缓存文件 | 内容 |
| --- | --- |
| `rules.xml` | 各地区号码规则 |
| `cities.txt` | 中国大陆归属地前缀 |
| `carriers.txt` | 中国大陆运营商前缀 |

每个文件依次尝试 [Gitee 镜像](https://gitee.com/mirrors/libphonenumber/tree/master/resources)、[jsDelivr](https://cdn.jsdelivr.net/gh/google/libphonenumber@master/resources/) 和 [Google libphonenumber](https://github.com/google/libphonenumber/tree/master/resources)。不同网络下的可用性和镜像同步时间会有差异。

- WinHTTP 请求地址固定，**不上传号码或号码前缀**，不保存输入历史。数据服务可看到常规网络请求信息，例如 IP 地址。
- 有可用缓存时可直接估价，后台更新通过格式和条数检查后才替换对应文件。更新失败时保留旧缓存，写入失败时仍可使用本次下载的数据。
- 没有可用缓存时，估价最多等待约 5 秒，超时先用内置表。后台下载结束后，下次估价即可使用。要强制刷新，可退出程序，删除上述缓存文件后重新启动。
- 窗口右上角提示数据来源。“在线”表示本次下载，“缓存”表示读取磁盘，“本地”表示 EXE 内置表。可组合使用。大陆城市和运营商分别取最长匹配前缀，未命中时用内置数据补齐。
- 估价权重、币种和北美部分区号提示始终来自内置数据。镜像和内置表源自同一项目，可能同时缺少新号段。

| 内置数据 | 覆盖范围 |
| --- | --- |
| [移动号码规则](https://github.com/google/libphonenumber/blob/v9.0.46/resources/PhoneNumberMetadata.xml) | [41 个地区](tools/regions.csv)的 mobile 正则、长度、国内拨号前缀和示例 |
| [中国大陆归属地](https://github.com/google/libphonenumber/blob/v9.0.46/resources/geocoding/zh/86.txt) | 129,819 条 3 至 7 位移动前缀，341 个地名 |
| [中国大陆运营商](https://github.com/google/libphonenumber/blob/v9.0.46/resources/carrier/zh/86.txt) | 64 条前缀，反映原始号段分配 |

**覆盖限制**　校验通过仅表示符合所用规则，无法判断是否已分配、在网或可交易。部分地区移动和固定电话共用编号规则。大陆城市库对较新号段覆盖有限，查不到时只显示地区或运营商。携号转网后实际运营商可能不同。美国、加拿大仅有部分区号的地区提示，其他地区通常只显示国家或地区及区号。

## 估值怎么算

以去掉区号后的完整号码为准，从 0 分开始。下列三类可以叠加，每类只取一次。

| 规律 | 分值 |
| --- | --- |
| 最长连续相同数字 | 3 位 +100，4 位 +800，5 位 +3,000，6 位及以上 +15,000 |
| 最长连续递增数字 | 4 位 +250，5 位 +1,000，6 位及以上 +5,000，9 不接 0 |
| 最后四位 | AABB +150，ABAB +120，A 和 B 必须不同 |

以上均未命中时保持 0。命中后，中国大陆、香港、澳门和台湾地区按每个 8 加 15、每个 6 加 8、每个 4 减 5 调整。例如 `13901008888` 得 800 + 4 × 15 = 860。

最后乘以 [地区权重](tools/regions.csv) 和固定面额系数，四舍五入到整数。日本、韩国、印度尼西亚、越南的系数分别为 150、1,300、15,000、25,000，其余为 1。权重和系数为经验参数，未接入实时汇率或成交数据。**结果仅供娱乐，0 表示没有命中加分规则。**

## 编译与测试

建议使用 Windows 10 1607 或更高版本、Visual Studio 2026 的“使用 C++ 的桌面开发”工作负载、MSVC v145 和 Windows SDK。项目使用 C++20、Unicode 和 UTF-8。常规构建无需联网或单独下载号段文件。

打开 `PhoneNumberValueEstimator.sln`，选择 Release 和 x64 或 x86 后生成解决方案。也可以在仓库根目录的 **x64 Native Tools Command Prompt for VS** 中运行以下命令。

```bat
msbuild PhoneNumberValueEstimator.sln /p:Configuration=Release /p:Platform=x64
tests\run.cmd
x64\Release\PhoneNumberValueEstimator.exe
```

默认测试使用内置示例和模拟数据，覆盖全部地区、号码校验、估价、最长前缀、回退和缓存过期。另可运行 `x64\Release\tests\check.exe --live` 在独立临时目录验证联网下载、重启复用、单文件刷新和损坏检测。

## 发布与 Git 提交

**给用户发布**　按目标架构提供一个 Release 版 `PhoneNumberValueEstimator.exe` 即可。x64 产物位于 `x64\Release\`，x86 产物位于 `Release\`。Release 静态链接 MSVC 运行库，使用 Windows 自带的系统 DLL。内置号段表与第三方许可证已编入 EXE，按 Alt+空格选择“第三方许可”可查看。无需附带数据库、调试符号或缓存目录。

**提交源码**　请把 `Locations.bin`、`Cities.inc`、`Carriers.inc`、`Regions.inc`、`Data.rc` 和 `LICENSE-libphonenumber.txt` 与代码、工程文件及生成脚本一起提交。构建时资源编译器读取 `Locations.bin` 和许可证，不会自动下载或重新生成。索引中的地名编号对应 `Cities.inc` 的行序，更新时须同步提交。用户目录中的下载缓存无需提交。

## 维护

| 文件 | 用途 |
| --- | --- |
| `WinMain.cpp` | Win32 消息处理、GDI+ 绘制、键盘操作和异步查询状态 |
| `Cache.cpp` | 用户缓存路径、有效期、文件读取与原子替换 |
| `Online.cpp` | HTTPS 下载、格式检查、在线匹配和本地回退 |
| `Estimator.cpp` | 输入规范化、号段校验和估价 |
| `Location.cpp` | 本地城市二分查找、运营商和北美区号匹配 |
| `Regions.inc`、`Carriers.inc`、`Cities.inc` | 由 C++ 的 `#include` 在编译时引入的文本数据片段 |
| `Locations.bin`、`Data.rc` | 按前缀排序的二进制索引及其 Windows 资源声明，低 9 位存地名编号 |

内置数据由 [libphonenumber v9.0.46](https://github.com/google/libphonenumber/tree/v9.0.46) 的 XML 和中文映射表筛选、转换得到，版权归 The Libphonenumber Authors 所有，按 [Apache License 2.0](LICENSE-libphonenumber.txt) 分发。

要更新内置表，在 `tools/update.ps1` 修改版本号和对应的三个 SHA-256 校验值，按需编辑 `tools/regions.csv`（地区代码、名称、权重、币种），再用 PowerShell 7 运行以下命令。生成的三个 .inc 文件和 Locations.bin 需要一起更新，之后重新构建并运行测试。

```powershell
pwsh -File tools/update.ps1
```

离线生成时可追加 `-Cache 目录路径`，其中应包含同版本的 `PhoneNumberMetadata.xml`、`geocoding-zh-86.txt` 和 `carrier-zh-86.txt`。

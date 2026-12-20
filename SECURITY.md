# 安全策略

## 支持版本

当前受支持的版本为 `v0.7.0`。更早未打标签的开发快照不受支持，报告前请在
`v0.7.0` 上复现问题。

## 报告渠道

请通过以下私密渠道报告疑似安全漏洞：

- GitHub Private Vulnerability Reporting：
  https://github.com/JCore-Arch/MultiISA-bochs/security/advisories/new
- 电子邮件：`lijiajiang321@gmail.com`

请勿在公开 Issue 中披露尚未修复的宿主安全漏洞。报告中请尽量包含受影响版本、
复现步骤、输入镜像或配置，以及崩溃堆栈或内存错误信息。

## 覆盖范围

安全修复重点涵盖以下方面：

- 宿主机内存安全：CPU 后端、MMIO 设备模型、ELF/固件加载器以及内部调试器中的
  越界读写、整数溢出或除零崩溃；
- 外部镜像准备脚本：`tools/prepare_boot_images.sh` 的下载源校验与哈希完整性检查。

Bochs 定位为架构研究与系统调试模拟器。客户机代码、固件与外部镜像均按不可信
输入处理，但本项目不作为生产环境多租户安全隔离虚拟化边界。

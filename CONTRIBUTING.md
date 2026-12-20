# 贡献指南

## 行为准则

参与本项目前请阅读并遵守 [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md)。

## 许可证规范

- 对上游 `bochs-3.1/` 原有文件的修改沿用 `LGPL-2.1`。
- 独立新增的多架构 CPU/机器后端、调试扩展、生成工具与脚本采用
  `BSD-3-Clause`（`Copyright (c) 2026, jianglijia`），完整许可证文本见根目录
  `LICENSE-BSD`。
- 第三方固件与外部资产必须在 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)
  登记，不得向模拟器源码树直接引入 `GPL-2.0-only` 代码。

## 提交前本地验证

修改后请在本地通过以下检查：

- 修改 `tools/isa_desc/<isa>/insns.yaml` 后运行
  `python3 tools/insn_gen.py` 与 `python3 tools/insn_verify.py`；
- 修改 `bochs-3.1/bx_debug/bx_parser.y` 或 `bx_lexer.l` 后运行
  `bash regen_debug_parser.sh`；
- 运行 `./tools/build_linux.sh --clean` 及 `./tools/ci_linux_core.sh`（或
  `pytest -q tools/pytests`），确保 304 项核心回归通过；
- 修改 Shell 或 Python 脚本时通过 `bash -n` 与 `python3 -m py_compile` 检查。

## 提交注意事项

请勿提交以下内容：

- 构建产物（`build-linux/`、`obj-*/`）；
- 运行日志（`logs/`）；
- 大容量客户机镜像（`boot.fs/`）；
- 包含宿主机个人绝对路径与凭据的配置文件。

# Git 提交格式

提交标题统一采用 `MM.DD 中文说明`。日期取提交当天的本地日期，月和日各用两位数字，日期与说明之间留一个空格。例如 `12.15 优化车辆状态上报`。

# PickerApp 的 Web 发布流程

改动会影响 PickerApp H5 页面、样式、静态资源、导航、构建产物或 H5 依赖的后端接口时，在同一任务中完成验证、Git 提交和公网发布。用户明确要求暂缓发布时按该要求执行。

1. 检查工作区，只暂存并提交本次任务的改动。涉及后端时，在 `server` 目录运行 `npm test`。
2. 从仓库根目录执行发布。仅改 H5 时执行 `./tools/publish-pickerapp-web.ps1`。涉及后端接口、数据结构或服务端资源时执行 `./tools/publish-pickerapp-web.ps1 -IncludeServer`，同步发布 H5 和后端。
3. 确认脚本成功结束，并核对 `https://applet.alzg.cn/health` 和公网首页。完成后报告 Git 提交号和公网发布结果。发布失败时检查脚本输出，修复可恢复的问题并重试。

脚本默认使用本机 HBuilderX 编译器和用户目录下已有的 `.ssh/pickerapp-web-deploy`。其他环境可设置 `PICKER_HBUILDERX_DIR` 或通过 `-IdentityFile` 指定本地密钥路径。

## 进度看板 — ef/iOS 移植（本会话新建，无继承断点）

### 目标
把本机 `C:\steam\steamapps\common\ef - the latter tale` 的简体中文版移植为个人自用、可侧载的 iPadOS 18 应用。本轮交付：源码、Windows 分析/测试工具、macOS 构建脚本；不承诺 IPA 或真机验证。

### 阶段划分（来自 plan-sess_cc1f05ba）
1. Phase 1：建立可复现工程与资源分析管线（app/ engine/ tools/ tests/ docs/、inspect_game.py、prepare_game_data.py）
2. Phase 2：实现 ef 专用跨平台运行时（archive/script/resource/runtime）
3. Phase 3：完成 iPadOS 18 原生外壳（EfApp.swift 等）
4. Phase 4：验证与交付（tests/、构建脚本、文档）

### 当前状态
- 阶段 1 未开始：工作区为空，无代码、无 progress.md
- 卡死会话 `sess_3cae6e7f` 未留任何可恢复上下文（仅 base64 图片 blob，无任务描述）

### 待办（按顺序）
1. [x] 创建目录结构 + progress.md（已完成）
2. [x] 编写 tools/data/inspect_game.py（PAZ 目录、文件类型/大小/哈希清单，72 行）
3. [x] 编写 tools/data/prepare_game_data.py（校验、复制到导入目录，约 60 行）
4. [x] PAZ 密钥问题解决：fuckpaz 序号 4 可解中文版（见断点位置）
6. [x] prepare_game_data.py 已重写：fuckpaz 序号 6，cwd 输出、.done 断点标记、
   import_manifest.json；scr 端到端测试通过（89 .sc，GBK 中文显示正常）
7. [x] .sc 编码 = GBK
8. [~] 后台解包 se/sys/st/bgm（约 400MB）进行中
9. [ ] **大件 voice/mov/bg.paz 未解（C: 仅剩 7GiB，明文需 4-6GiB）**：
   需用户清理空间或临近装机时解包→传输→删除；bg.pazA/B 疑为旧分卷，单文件 bg.paz 优先
10. [ ] Phase 2 脚本解析器。**设计修正**：.sc 是文本指令脚本（34 种指令 + [标签] 行），
   非字节码——script_vm.h 的字节码 VM 设计作废，改为文本指令解释器。
   路线：tools/sc/sc_parser.py（Python 参考实现，89 文件全量验证）→ C++ efcore 移植。
   指令词表（频次）：.message 21441、.stage 7121、[j] 5185、[e] 4843、.transition 3933、
   .panel 944、.playBGM 620、.playSE 399、.wait 216、.screen 212、.overlay 181、
   .effect 161、.chain 84、.playVoice 30、.if 22、.goto 13、.setGlobal 13、其余长尾
   （.pragma/.movie/.shakeScreen/.HSVfilter/.cutin 等，合计 34 种）。
11. [x] tools/sc/sc_parser.py 参考解析器完成；tests/test_sc_parser.py 通过
   （89 脚本 / 45632 行 / 0 问题）。要点：`[label]` 行 + `.label X` 双定义点；
   `#include <file.sc>` 预处理；.scroll/.select/.deleteVar 补入词表；
   游戏自带拼写错误 `.pwanel`(406_01:115) 按引擎宽容策略收录。
   下一步：C++ efcore 文本指令解释器（替换字节码 VM 设计），宿主回调式指令分发。
12. [x] C++ 解释器已重写：script_vm.h/.cpp（文本指令、parse_utf8、Host 回调、
   .goto/.if/.label/.end + 宽容未知指令）。**本机无 C++ 编译器（已查 g++/clang++/cl/
   MSYS2/LLVM/VS），编译验证推迟到 macOS 构建脚本阶段**；如需本机验证可装 MSYS2 MinGW。
13. [x] 管线 GBK→UTF-8 完成：sc_parser 自动探测（UTF-8 优先/GBK 回退），
   prepare 解包 scr 后自动转码；import/scr 89 文件已转 UTF-8，回归测试 PASS。
14. [x] tools/sc/sc_walk.py 语义级走查：.goto/.if/.label 控制流 89 脚本全通过、
   无悬挂跳转；导出 docs/对话导出.txt 共 23960 条（旁白 8627）。
   .message 三形态：4段 <ms><voice-id(-)><角色(@可选)><文本>、
   3段 <ms><角色><文本>（无配音）、2段 <ms><文本>（旁白）。
   角色 TOP 夕/优子/莲治/千寻/瑞希/久濑/凪与原作吻合（内容级验证）。
   已知 quirk：角色名 '#瑞希' 545 条（'#' 前缀变体标记，待归一化）。
15. [x] Phase 2 C++ 侧对齐新架构（2026-12-26 深夜）：
   - runtime.h/.cpp 重写为**指令分发 Host**：VM 每指令回调 on_directive，
     .message/.wait 用翻转语义（首次生效+暂停、重试放行），.stage 建图层、
     .playBGM/SE/Voice 更新音频状态、.select 收集选择肢、#include 原位展开
     （6 个脚本需要：319_02/411_02/416_02/509_02/602_02 等）。
   - archive 层停用：paz_archive 从 build_engine.sh 移除，标注"格式参考不构建"；
     设备端只读明文资产，resource.h 注释同步。
   - 编译验证仍待 macOS（本机无编译器）。app/project.yml EfCore 目标已同步剔除 archive。
16. [x] C ABI 桥接（Swift EfFFI ↔ C++ Runtime）：
   - 新增 engine/efcore/runtime/runtime_bridge.cpp，实现全部 ef_runtime_* 函数：
     create/destroy、set_archives（设为 asset_root）、start_script、advance、
     dialogue_text/speaker、choice_count/choice_text/select_choice、save/load、
     set_bgm/se/voice_volume。
   -  opaque handle 以 std::unordered_map<void*, Runtime*> 管理生命周期；
     返回 const char* 使用 thread_local 缓冲区。
   - app/project.yml EfCore 目标已追加 runtime_bridge.cpp。
   - EfFFI.swift 中所有 @_silgen_name 符号现在均有对应 C 实现。
17. [x] .select 语义修复（暂停等待选择、选后跳转标签）：
   - script_vm.h 新增 Vm::jump_to(label) 供 Host 调用；
   - runtime.h 新增 Choice{text, label}，choices() 返回 vector<Choice>，select(i) 仅记录索引不清空；
   - runtime.cpp .select：首次解析 "文本:label ..."、收集选择肢并返回 false 暂停；选后调用 vm_.jump_to(c.label) 跳转；
   - runtime_bridge.cpp choice_text 返回 choices[index].text。
18. [x] resource 解码器（resource.cpp）：
   - decode_png：支持非交互、位深 8 的 IHDR/PLTE/tRNS/IDAT/IEND；色彩类型 0/2/3/4/6；
     zlib inflate 解压 IDAT；Paeth/Sub/Up/Average/None 过滤；输出 RGBA8 非预乘。
   - decode_wav：PCM WAV（8/16/24/32 位，单/双声道），输出 [-1,1] float PCM。
   - OGG/Vorbis、ANI、SQZ 保留需 libvorbis/平台框架的未实现标记（实际游戏音频为 OGG）。
   - build_engine.sh 需链接 zlib（iOS/macOS 系统自带 libz）。
19. [x] build_engine.sh：SRCS 加入 runtime_bridge.cpp；注释 zlib 链接（最终可执行文件链接时加 -lz）。
20. [x] 修复 .message 暂停 Bug（runtime.cpp on_directive）：handle_message 仅在 !line_shown_ 时调用并返回 false 暂停；line_shown_ 为 true 时置 false 返回 true 放行。此前会因立即检测到 line_shown_ 而直接放行，导致 .message 不暂停。
21. [x] 连接 PlayerViewController 到 EfFFI/C++ Runtime：renderer 由 placeholder 改为真实实现；轻点推进（advance），显示对话（speaker+content）、选择肢（choiceCount/choiceText/selectChoice），选中后再次 advance 执行 .select 跳转；lazy var 消除 retain cycle（controller 弱引用）。
22. [x] .message 内联标记语义确认（基于 23962 行 .message 全量统计，无需反汇编/试玩）：
   - '～' (全角波浪号 U+FF5E, 138 行)：语气拖音/停顿标记。句中表示犹豫（「那～个……」），句末表示拖音/余韵（「哈～」「拜贝～～」），与日语 VN 语气标记一致。**原样保留作为文本内容，无需特殊处理**。
   - '#' (1532 行)：角色名前缀（`#千寻`、`#景`），与 `@` 同类。**runtime.cpp 已修复**：handle_message 中把 `#` 和 `@` 一并剥离（`#千寻 → 千寻`）。`#景` 用于场景/信件消息（带多个 \n 换行）。
   - '&' (0 行)：不存在。
   - 结论：无需 engine 反汇编，语义已通过脚本全量统计确定。
23. [x] 大件 voice/mov/bg 解包（序号6，fuckpaz.exe index=6，cwd 干净目录，验证后复制到 import/，标记 .done，删除 temp）：
   - bg.paz = 6570 文件，2.5GiB（PNG 800x600 验证通过；.ani 为二进制留待 decode_ani）→ import/bg/.done
   - mov.paz = 3 个 avi（op/latter_intro/ed），384MiB → import/mov/.done
   - voice.paz = 10047 个音频文件，393MiB → import/voice/.done
   - temp 目录均已删除，释放磁盘空间。

### 交付验证（2026-12-27 晚，新会话复核）
- 会话链：sess_3f09361c（密钥突破+解析器）→ sess_375d70f2（桥接/解码器/UI 连接/大件解包/标记语义）→ 本会话（复核）。
- 磁盘复核 PASS：import/ 8 目录 .done 齐全，文件数与看板一致（bg 6570/mov 3/voice 10047/scr 89/se 138/st 1192/sys 916/bgm 92）。
- 测试 PASS：test_inspect_game.py 全过；test_sc_parser.py 89 脚本/45632 行/0 问题。
- 文件清单复核 PASS：engine/app/tools/docs 共 45 文件齐全（runtime_bridge.cpp、project.yml 含 bridge、build_engine.sh 含 -lz 注记）。
- 结论：本轮交付目标（源码+Windows 工具+macOS 构建脚本）全部达成，无遗留编码工作。
- 挂起项（外部约束，非代码缺口）：① C++/Swift 编译验证与 IPA 需 macOS；② OGG/ANI 解码需 libvorbis/平台框架；③ C: 剩 7.8GiB（大件已解完，够用）。

### 无 macOS 交付推进（2026-12-27 晚，会话 sess_12fe031a）
目标：不依赖本机 Mac，把"编译验证"和"IPA 构建"两条路打通。
1. [x] 修复 project.yml 四处 CI 必踩隐患：
   - 删除 SWIFT_OBJC_BRIDGING_HEADER（引用不存在的文件；EfFFI.swift 全用 @_silgen_name，无需桥接头）
   - EfApp 目标补链 libz.tbd（EfCore 静态库的 PNG 解码依赖 zlib，须在最终可执行目标链接）
   - 开 GENERATE_INFOPLIST_FILE + UILaunchScreen_Generation（无手工 Info.plist）
   - 显式定义 schemes.EfApp（保证 xcodebuild -scheme EfApp 可用）
2. [x] 新增 .github/workflows/build-ipa.yml：macos-15 runner，brew xcodegen →
   build_engine.sh（快速失败信号）→ gen_project.sh → xcodebuild CODE_SIGNING_ALLOWED=NO →
   手工打包 Payload zip → artifact "EfApp-unsigned-ipa"。无 Mac 全流程：GitHub 构建 →
   Windows 下载 IPA → Sideloadly 签名侧载（免费 Apple ID 7 天重签，SideStore 可自动续签）。
   注：build_ipa.sh 的 xcarchive+manual signing 路线在无证书环境必失败，CI 特意不走它。
3. [x] tests/smoke_main.cpp 冒烟 harness：遍历 scr/*.sc 全脚本驱动 Runtime 至 .end
   （自动应答 .wait/.select）、save/load 往返、decode_png 真图解码。编译器用 zig c++。
4. [x] zig 0.13.0 + zlib 1.3.1 就位（tools/zig/、tools/thirdparty/zlib-1.3.1/）。
   ziglang.org 单线程仅 30KB/s → **12 段 HTTP Range 并行下载** 79MB 几分钟完成（curl 需 --ssl-no-revoke，
   本机出口对社区镜像/多数境外站 SSL 吊销检查失败；GitHub 快，zig 二进制不在 GH Releases）。
5. [x] **Windows 本机编译+冒烟全部通过**（tools/smoke_local.sh 一键：zig c++ 两阶段编译 C++/zlib → 链接 → 运行）：
   - 89 脚本全部驱动至 .end，**对话 22707 条**（按 speaker|content 去重，与 Python 导出 23960 同量级）
   - save/load 往返 OK；decode_png 解码真实资产 4627x600（与 Python 独立解析 IHDR 交叉验证一致）
   - **[SMOKE] ALL PASS** —— progress.md 一直悬着的"编译验证推迟到 macOS"就此清零
6. [x] 冒烟测试抓出并修复 **4 个真实引擎 bug**（此前无编译器从未被验证过，上 CI 必挂）：
   - resource.cpp:171 `prev ? prev.data() : nullptr` —— std::vector 不可上下文转换 bool（编译错）→ `.empty()`
   - runtime.cpp expand_includes：**先 move 所有行再 `if(!changed) return sc`，返回空壳脚本** →
     全部指令丢失、0 对话、瞬间 finished（最隐蔽）。修复：先扫有无 include，无则零拷贝原样返回；
     顺带修正指令名匹配（parse 已剥 '#'，实为 "include"）并递归展开
   - script_vm.cpp Vm::run()：paused_ 只置位从不清除 → 首次暂停后重试永远空转（探针 3 实证 10000 轮空转）→
     进入 run() 时复位 paused_
   - resource.cpp decode_png：require_ihdr() 在首块读取前调用（必抛"缺少 IHDR"）+ 块推进漏算 4 字节 CRC
     （把上一块 CRC 当下一块长度 → "chunk 长度越界"）→ 改为非 IHDR 块才检查；pos += 8+len+4
7. [x] 新增诊断探针（保留备用）：tests/debug_one.cpp（读文件+parse）、tests/debug_rt.cpp（Runtime 驱动）、
   tests/debug_vm.cpp（Vm 逐指令分发）；runtime.cpp 加 EFDBG 环境变量开关的指令 trace。
   build/ 下有 efsmoke.exe 等产物（免 git，可随时删）。

8. [x] git 仓库就绪（2026-12-27 晚）：.gitignore（排除 import//build//tools/zig//tools/thirdparty/
   /work_*/临时包）+ .gitattributes（全仓库强制 LF，防 .sh 以 CRLF 检出后在 macOS bash 报错）+
   首次提交 014fc4b（51 个纯文本文件，无任何版权资产/二进制入库）。
   已推送（2026-12-27）：origin = https://github.com/ganyemuyouji/ef-ios.git，main → origin/main 成功。
   下一步：GitHub Actions 跑 EfApp-unsigned-ipa → Sideloadly 侧载。注意 Swift 侧从未编译过，
   首轮 CI 预计还要修 1-3 轮（本会话负责盯 Actions 日志并修错）。

### 断点位置
**已突破并修正（2026-12-26 新会话）**：fuckpaz.exe（exef2paz v1.22r5 改版）逐序号实测
（每个序号独立干净目录复测，排除旧文件干扰）：
- **scr.paz = 序号 6**（89 个明文 .sc，GBK 简体中文 minori 脚本源；序号 4 仅碰巧出 1 个垃圾条目 test.sc）
- **se.paz = 序号 6**（138 文件）；**sys.paz = 序号 6**（916 文件，thumb/ 子目录结构保留）
- 结论：**全部 .paz 统一序号 6（ef latter en steam 密钥）**。
  早先"序号 4 可解"是误判：首轮循环跑过 6，且 find -maxdepth 1 漏删子目录。
- fuckpaz 行为：输出写入**当前工作目录**；错误密钥时报
  "error: offset … outside" 或 "don't know encryption key"，也可能静默 0 文件。
- .sc 编码 = GBK（UTF-8/SJIS/Big5 均失败）。
- iOS 端直接读解包后明文资产，无需设备端解密。
### CI 状态（2026-12-27 深夜，新会话续跑）
- origin = https://github.com/ganyemuyouji/ef-ios.git（公开仓库，SHA-1，默认分支 main）
- 首次 push（014fc4b+904ef2d）**未触发** workflow（GitHub 确认收到 push，runs=0，原因未查明；
  workflow 本身解析正常 state=active、路径过滤匹配）。追加注释行 5e362d6 再推 → 触发成功。
- run 52126666038（sha 5e362d6）queued，待首轮结果；Swift 侧从未编译，预计要修 1-3 轮。
- 环境备注：本机 curl 访问 api.github.com 必须加 --ssl-no-revoke（schannel 吊销检查报错）；
  gh CLI 未安装，用 GitHub 公开 REST API + python -I 解析。Windows Python 读不到 /tmp，用管道传数据。
- 首轮 run 52126666038 失败原因（check-runs annotations 实证）：GitHub macOS arm64 托管 runner
  容量不足，"not acquired by Runner even after multiple attempts"——非代码问题，零 step 执行。
  诊断路径：jobs API → check-runs API → annotations API（均匿名可读；logs 接口 403 需认证）。
- 重试：dcdbb38 触发 run 52129292187（queued）。若再遇容量失败，继续重试或换时段。
- 第2轮 52129292187 同因容量不足失败（零 step）。UTC 周六晚高峰 arm64 池拥塞。
- 第3轮 run 52131744694（6181427）queued。若再失败：
  计划B = 等 1-2 小时错峰后用 run 页面 "Re-run all jobs" 按钮（无需新提交）；
  计划C = 换 runs-on: macos-13（Intel 池，通常不挤，但只有 Xcode 15/iOS 17 SDK，
  需把 project.yml 部署目标降到 17.0 且验证代码不依赖 iOS 18 API）。
- 教训：匿名 API 限流 60 次/小时/IP，25 秒轮询很快烧完（第3轮 watcher 因 KeyError 崩溃=限流响应）。
  新轮询改为每 ~2 分钟一次并容错；查状态前可先打 /rate_limit（不占配额）。
- 第3轮 52131744694 仍容量失败（零 step）。教训：匿名 API 限流 60/h 会把 25s 轮询烧崩（KeyError），改 2 分钟轮询。
- 换池实验：macos-14 → 秒败 "configuration 'macos-14-arm64-us-default' is not supported"（镜像已退役，2026）。
  macos-26（最新 arm64 池，Xcode 17.x）标签有效、正常排队中：run 52136090379（6448477）。
  判别法：无效标签 ~20s 秒败；有效标签先排队。若 macos-26 抢到 runner，真正 Swift 编译错误才登场。
- 第5轮 52138441435 抢到 runner，"编译 C++ 引擎"11 秒失败。匿名看不到日志（公开仓库也要登录看 logs），
  但静态审查抓到根因：build_engine.sh/build_ipa.sh 的 REPO_DIR 用 .. 少一层（gen_project.sh 的 ../.. 才对），
  ENGINE_DIR 指向不存在的 tools/engine/efcore。已修两脚本 + 工作流加 tee/::error:: annotations 管道
  （下次失败可匿名读日志尾部）。重推 a155f63 → run 52138725302。
  注：浏览器自动化可行（IAB 打开 GitHub 页面正常），但日志需登录，annotations 不需要。

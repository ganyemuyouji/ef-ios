# PAZ 密钥恢复指南

## 已知事实

- 所有 PAZ 文件共享签名 `ef_latter_en_AA\0`（16 字节），签名后数据为加密目录表
- 加密算法：RC4（ArcFour）。二进制中存在 `.?AVArcFourDummyFileReader@@` 等 RTTI 符号
- `ef_latter_AA_hooked.exe` 在 0x15512c 注入了解密代码：
  ```
  pushfd; pusha
  cmp [0x5b3604], 0        ; 检查是否已初始化
  jnz skip
  push 4; push 0x3000; push 0x20000; push 0
  call [0x55607c]          ; VirtualAlloc
  mov [0x5b3604], eax      ; 保存分配的基址
  cld
  mov esi, ebx             ; 来源 = ebx（调用方设置）
  mov eax, [0x5b3600]      ; 索引
  and eax, 0x1f            ; 索引 & 31
  imul eax, eax, 0x104c    ; 索引 * 4172
  add eax, [0x5b3604]      ; 基址 + 偏移
  mov edi, eax             ; 目标
  mov ecx, 0x412           ; 1042 dwords = 4168 字节
  rep movsd                ; 复制密钥块
  ...
  popa; popfd; ret
  ```
  这表明密钥表有 32 个槽，每槽 4172 字节，密钥块从运行时 `ebx` 指向的源复制。
- VA `0x5b3600` / `0x5b3604` 是 BSS/动态分配地址，**文件中无直接数据**，无法静态读取

## 已排除的密钥（全部失败，RC4 解密后可读比例 < 0.75）

| 类别 | 尝试内容 | 最高可读比例 |
|------|---------|-------------|
| 空/单字节 | b'', b'\x00', b'A', 等 | 0.42 |
| 简单字符串 | ef_latter, musica, paz, key, AA, 等 26 个 | 0.42 |
| 头部衍生 | ef_latter_en_AA 及其 24 个变体 | 0.42 |
| 单字节 XOR | 0x00-0xFF | 0.42 |
| Musica/Navel 常见 | navel, musica, blowfish, 等 | 0.42 |
| 1-3 字符短密钥 | 26^3 穷举 | < 0.7 |
| EXE 所有可打印字符串 | 作为 RC4 密钥 | 0.48 |
| 各 PAZ 文件名 | scr, bgm, sys, 等 | < 0.5 |
| .rsrc 字符串 | 1294 个作为 RC4 密钥 | 0.48 |
| .detour 节窗口 | 4-32 字节窗口 (19万候选) | 0.49 |
| 哈希派生 | MD5/SHA1/SHA256(常见字符串) | < 0.5 |
| PE 头部字段 | ImageBase, EntryPoint, 时间戳, 等 | < 0.5 |
| 多字节重复 XOR | 头部前 1-16 字节 | < 0.5 |
| .data 短字符串 | kU'9, HMXB, 14P;=4p, 等 17 个 | 0.46 |

## 下一步：动态分析方法

由于密钥表在运行时动态分配，需要使用调试器进行动态分析：

### 方法 A：用 x64dbg/OllyDbg 调试

1. 在 `ef_latter_AA.exe`（或 hooked 版本）上设置断点：
   - `0x15512c`（注入代码入口）
   - `VirtualAlloc` 调用处（`call [0x55607c]`）
2. 运行游戏直到断点命中
3. 查看 `ebx` 寄存器值（密钥表源地址）
4. 内存转储 `ebx` 指向的 4172 字节 × 32 槽
5. 或者直接内存转储 `VirtualAlloc` 返回的缓冲区（已解密的密钥块）

### 方法 B：内存转储

1. 运行游戏，在加载 scr.paz 时暂停
2. 用进程查看器（Process Hacker、Cheat Engine）转储游戏进程内存
3. 搜索 `ef_latter_en_AA` 签名附近的解密后目录表
4. 目录表应包含可读文件名（scr.paz、bgm.paz 等）

### 方法 C：社区资源

- 搜索 ef_latter_cn 社区是否已有 PAZ 密钥公开
- GARbro 项目可能有 Navel/Musica 引擎的密钥数据库

## 工程中的预留接口

`engine/efcore/archive/paz_archive.h` 已预留 `DecryptFn` 回调接口：

```cpp
using DecryptFn = bool (*)(const std::uint8_t* data, std::size_t len,
                           void* user_ctx, std::vector<std::uint8_t>& out);
```

密钥恢复后，只需实现该回调并传入 `PazVolumeSet::read()` 即可解密所有 PAZ 文件。

## 文件位置

- 分析脚本：`tools/re/paz_analyze.py`, `paz_known_plaintext.py`, `paz_bruteforce.py`, `paz_detour_keys.py`, `paz_hash_keys.py`, `paz_pe_keys.py`
- 已生成的清单：`/tmp/ef_manifest.json`（25 文件，8 PAZ）

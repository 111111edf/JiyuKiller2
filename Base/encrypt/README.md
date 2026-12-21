# encrypt 模块

本目录是 `base` 工程的密码学 / TLS 层，统一基于仓库内 vendored 的 **OpenSSL 3.5.9**
实现。公开头文件不包含 OpenSSL 头文件，调用方只需要包含本目录下的封装。

## 文件清单

| 文件 | 职责 |
| --- | --- |
| `crypto_buffer.h/.cpp` | 密码学二进制结果容器 `CryptoBuffer`：原始字节 + 十六进制 + Base64 |
| `digest.h/.cpp` | 摘要 / HMAC 通用核心（OpenSSL EVP），按算法枚举工作 |
| `md5.h/.cpp` | MD5 校验（128 位，仅兼容用途） |
| `sha1.h/.cpp` | SHA-1 校验（160 位，仅兼容用途） |
| `sha256.h/.cpp` | SHA-256 校验（256 位） |
| `sha512.h/.cpp` | SHA-512 校验（512 位） |
| `hmac_sha256.h/.cpp` | HMAC-SHA256 消息认证码 |
| `symmetric_cipher.h/.cpp` | 对称加密通用核心（OpenSSL EVP_CIPHER） |
| `aes.h/.cpp` | AES-128/192/256，CBC 与 GCM |
| `des.h/.cpp` | 3DES-EDE3-CBC（仅兼容旧协议） |
| `chacha20.h/.cpp` | ChaCha20-Poly1305 AEAD |
| `rsa.h/.cpp` | RSA 公钥加密 / 私钥解密，PKCS#1 v1.5 与 OAEP |
| `encrypt.h/.cpp` | TLS 客户端 / 服务端封装（原 `encrypt_openssl.*`） |
| `openssl_link.h` | 内部头文件：集中声明 MSVC 下 OpenSSL 及系统库的自动链接 |

## 统一输出：CryptoBuffer

所有摘要、密文、tag、明文结果都写入 `nbase::CryptoBuffer`，三种导出形式共用同一份字节：

```cpp
nbase::CryptoBuffer digest;
if (nbase::Sha256(text, digest)) {
    const std::string& raw = digest.Bytes();   // 原始字节
    std::string hex = digest.Hex();            // 小写十六进制
    std::string b64 = digest.Base64();         // 标准 Base64（带 '=' 填充）
}
```

- 十六进制复用 `nbase::BinaryToHexString`（`util/string_util.h`）；
- Base64 复用 `nbase::Base64Encode`（`util/base64.h`）；
- 不在本模块重复实现编码。

## 校验

```cpp
nbase::CryptoBuffer mac;
if (!nbase::HmacSha256(key, data, mac)) { /* 失败 */ }
std::string hex = mac.Hex();
```

需要其它摘要算法（SHA-224 / SHA-384 等）时使用通用核心：

```cpp
nbase::CryptoBuffer digest;
nbase::Digest(nbase::HashAlgorithm::kSha384, data, digest);
```

`digest.h` 是唯一实现摘要 / HMAC 的地方，各算法头文件只是按算法名提供薄封装；
新增算法只需扩展 `HashAlgorithm`，不要另写一套 EVP 调用。

## 对称加密

```cpp
// AES-256-CBC，PKCS#7 填充
nbase::CryptoBuffer cipher;
nbase::AesCbcEncrypt(key32.data(), key32.size(), iv16.data(), iv16.size(),
                     plain.data(), plain.size(), cipher, true);

// AES-256-GCM，带 AAD
nbase::CryptoBuffer cipher, tag;
nbase::AesGcmEncrypt(key32.data(), key32.size(), iv12.data(), iv12.size(),
                     plain.data(), plain.size(), cipher, tag,
                     aad.data(), aad.size());
```

- AES-CBC：密钥 16/24/32 字节，IV 16 字节，默认 PKCS#7；
- AES-GCM：密钥 16/24/32 字节，IV 推荐 12 字节，tag 固定 16 字节；
- 3DES-CBC：密钥 24 字节，IV 8 字节；
- ChaCha20-Poly1305：密钥 32 字节，nonce 12 字节，tag 16 字节。

AEAD 解密失败（tag / AAD / 密文被篡改）返回 `false`，输出参数保持不变。
`aes.h`、`des.h`、`chacha20.h` 都是 `symmetric_cipher.h` 的薄封装，不要绕过核心
重复拼 EVP 调用。

## RSA

```cpp
nbase::RsaKey key;
if (!key.LoadPrivateKeyPem(private_pem)) { /* key.LastError() */ }

nbase::CryptoBuffer cipher;
key.Encrypt(plain.data(), plain.size(), cipher,
            nbase::RsaPadding::kOaepSha256);
```

- 公钥：PEM `PUBLIC KEY`（SubjectPublicKeyInfo）或 DER；
- 私钥：PEM / DER（PKCS#8 或传统格式），加密私钥可传 `passphrase`；
- 若未提供口令，加密私钥直接失败，不会回落到控制台提示；
- RSA 单块明文长度受密钥长度限制，`MaxPlaintextSize()` 给出上界；大块数据请使用
  “随机对称密钥 + RSA 加密该密钥”的混合方案，本类不自动分块。

## TLS

`encrypt.h/.cpp` 是原来的 `encrypt_openssl.*`，提供 `TlsClient`、
`TlsServerContext`、`TlsServerSession`，语义未改；网络层（`http_util.cpp`、
`wss_util.cpp`）已切换到新文件名。

## 安全建议

- MD5、SHA-1、3DES 仅用于兼容旧协议，不要用于新设计；
- 新业务优先选择 SHA-256 / HMAC-SHA256、AES-GCM 或 ChaCha20-Poly1305；
- 认证加密（GCM / ChaCha20-Poly1305）必须校验 tag，失败时不要使用明文输出；
- 不要在日志中输出密钥、明文或未脱敏的密文。

## 依赖与构建

- OpenSSL 静态库位于 `Base/third_party/openssl/dist/<Platform>/<release_mt|release_md|debug_mtd>`（按运行库 `/MT`、`/MD`、`/MTd` 各一份，均启用函数级链接 `/Gy`）；
- MSVC 工程通过 `openssl_link.h` 的 `#pragma comment(lib, ...)` 自动链接
  `libssl` / `libcrypto` 及系统依赖；
- CMake 构建通过 `CMakeLists.txt` 的 `target_link_libraries(base INTERFACE ...)`
  传递同样的库；
- `base.vcxproj` / `base.vcxproj.filters` / `CMakeLists.txt` 均已包含本目录全部源文件。

## 已移除 / 替换的旧实现

- `encrypt.h` + `encrypt_impl.h`（旧的 `EncryptInterface` / `Encrypt_Impl` 框架）：
  全仓库无调用，且使用 OpenSSL 1.0 风格 API（栈上 `EVP_MD_CTX`、直接访问 `RSA` 结构），
  在 OpenSSL 3.x 下无法编译，已删除；
- `encrypt_openssl.h/.cpp`：改名为 `encrypt.h/.cpp`；
- 原手写 `sha256.h/.cpp`（标记“没有完成”，无调用）：重写为 OpenSSL 实现；
- 原自研 `yxDES`（`des.h/.cpp`，无调用）：替换为 OpenSSL 3DES 封装。

## 验证

本地验证程序位于 `Base/Temp/encrypt_verify/`（不参与工程编译），覆盖：

- MD5 / SHA-1 / SHA-256 / SHA-512 / SHA-224 / SHA-384 / HMAC-SHA256 已知向量；
- NIST SP 800-38A AES-CBC、NIST GCM、RFC 8439 ChaCha20-Poly1305；
- 3DES-CBC 与 Python `pycryptodome` 交叉比对；
- RSA 与 Python `cryptography` 双向交叉加解密，以及加密 PEM / DER 口令路径；
- `CryptoBuffer` 的十六进制 / Base64 编码；
- 参数校验、tag 篡改、AAD 不匹配等失败路径。

构建验证覆盖 x64 Debug/Release、Win32 Debug/Release，以及 CMake 构建；
运行验证覆盖 x64 与 x86（Win32）两套二进制。

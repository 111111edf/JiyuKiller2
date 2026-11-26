// encrypt/ 模块验证程序：已知测试向量 + 与 Python 的交叉校验。
// 该文件只用于本地验证，不参与 base 工程编译。

#include "base/encrypt/aes.h"
#include "base/encrypt/chacha20.h"
#include "base/encrypt/crypto_buffer.h"
#include "base/encrypt/des.h"
#include "base/encrypt/digest.h"
#include "base/encrypt/hmac_sha256.h"
#include "base/encrypt/md5.h"
#include "base/encrypt/rsa.h"
#include "base/encrypt/sha1.h"
#include "base/encrypt/sha256.h"
#include "base/encrypt/sha512.h"
#include "base/encrypt/symmetric_cipher.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

namespace {

int g_failures = 0;

void Check(const char* name, bool ok) {
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

void CheckHex(const char* name, const nbase::CryptoBuffer& value,
              const char* expected) {
    const std::string actual = value.Hex();
    const bool ok = actual == expected;
    Check(name, ok);
    if (!ok) {
        std::printf("     got      %s\n", actual.c_str());
        std::printf("     expected %s\n", expected);
    }
}

std::string FromHex(const char* hex) {
    std::string out;
    const size_t length = std::strlen(hex);
    out.resize(length / 2);
    for (size_t i = 0; i < out.size(); ++i) {
        unsigned int value = 0;
        std::sscanf(hex + i * 2, "%2x", &value);
        out[i] = static_cast<char>(value);
    }
    return out;
}

std::string ReadFile(const char* path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return std::string();
    }
    return std::string(std::istreambuf_iterator<char>(file),
                       std::istreambuf_iterator<char>());
}

bool WriteFile(const char* path, const std::string& data) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        return false;
    }
    file.write(data.data(), static_cast<std::streamsize>(data.size()));
    return file.good();
}

void TestChecksums() {
    nbase::CryptoBuffer digest;

    Check("md5 abc", nbase::Md5("abc", 3, digest));
    CheckHex("md5 abc value", digest, "900150983cd24fb0d6963f7d28e17f72");

    Check("sha1 abc", nbase::Sha1(std::string("abc"), digest));
    CheckHex("sha1 abc value", digest, "a9993e364706816aba3e25717850c26c9cd0d89d");

    Check("sha256 abc", nbase::Sha256(std::string("abc"), digest));
    CheckHex("sha256 abc value", digest,
             "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    Check("sha256 abc base64",
          digest.Base64() == "ungWv48Bz+pBQUDeXa4iI7ADYaOWF3qctBD/YfIAFa0=");

    Check("sha512 abc", nbase::Sha512(std::string("abc"), digest));
    CheckHex("sha512 abc value", digest,
             "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a"
             "2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f");

    Check("sha256 empty", nbase::Sha256(std::string(), digest));
    CheckHex("sha256 empty value", digest,
             "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");

    const std::string blob = FromHex("00010203ff");
    Check("md5 blob", nbase::Md5(blob, digest));
    CheckHex("md5 blob value", digest,
             "b59121341ab26766729b7f1d7f7e0c2f");
    Check("sha1 blob", nbase::Sha1(blob, digest));
    CheckHex("sha1 blob value", digest,
             "a9914682f2dbebcf8c1b94c7520ca21a5d59929e");
    Check("sha256 blob", nbase::Sha256(blob, digest));
    CheckHex("sha256 blob value", digest,
             "ff5d8507b6a72bee2debce2c0054798deaccdc5d8a1b945b6280ce8aa9cba52e");
    Check("sha512 blob", nbase::Sha512(blob, digest));
    CheckHex("sha512 blob value", digest,
             "5aa43bf0179ac73439bfa0b1eb45d33b88e52616a0fb9571e4aad0f35e9df5a3"
             "c6137f4d12cfdae80eae1aae36144b7dab8de6c3069ea257b4d307caed4b81ee");

    // 通用核心支持 SHA-224 / SHA-384。
    Check("sha224 abc", nbase::Digest(nbase::HashAlgorithm::kSha224,
                                      std::string("abc"), digest));
    CheckHex("sha224 abc value", digest,
             "23097d223405d8228642a477bda255b32aadbce4bda0b3f7e36c9da7");
    Check("sha384 abc", nbase::Digest(nbase::HashAlgorithm::kSha384,
                                      std::string("abc"), digest));
    CheckHex("sha384 abc value", digest,
             "cb00753f45a35e8bb5a03d699ac65007272c32ab0eded1631a8b605a43ff5bed"
             "8086072ba1e7cc2358baeca134c825a7");

    // RFC 4231 测试用例 1。
    const std::string key(20, '\x0b');
    Check("hmac rfc4231 1", nbase::HmacSha256(key, std::string("Hi There"),
                                             digest));
    CheckHex("hmac rfc4231 1 value", digest,
             "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7");

    Check("hmac key", nbase::HmacSha256(
                          std::string("key"),
                          std::string("The quick brown fox jumps over the lazy dog"),
                          digest));
    CheckHex("hmac key value", digest,
             "f7bc83f430538424b13298e6aa6fb143ef4d59a14946175997479dbc2d1a3cd8");

    // 十六进制编码沿用 BinaryToHexString：固定小写。
    nbase::CryptoBuffer raw(FromHex("00010203ff"));
    Check("crypto buffer hex lowercase",
          raw.Hex() == "00010203ff");
    Check("crypto buffer base64", raw.Base64() == "AAECA/8=");
    Check("crypto buffer bytes size", raw.Bytes().size() == 5);
}

void TestAesCbc() {
    const std::string key =
        FromHex("2b7e151628aed2a6abf7158809cf4f3c");
    const std::string iv = FromHex("000102030405060708090a0b0c0d0e0f");
    const std::string plain =
        FromHex("6bc1bee22e409f96e93d7e117393172a"
                "ae2d8a571e03ac9c9eb76fac45af8e51"
                "30c81c46a35ce411e5fbc1191a0a52ef"
                "f69f2445df4f9b17ad2b417be66c3710");
    const std::string expected =
        FromHex("7649abac8119b246cee98e9b12e9197d"
                "5086cb9b507219ee95db113a917678b2"
                "73bed6b8e3c1743b7116e69e22229516"
                "3ff1caa1681fac09120eca307586e1a7");

    nbase::CryptoBuffer cipher;
    Check("aes128cbc encrypt", nbase::AesCbcEncrypt(
                                   key.data(), key.size(), iv.data(),
                                   iv.size(), plain.data(), plain.size(),
                                   cipher, false));
    Check("aes128cbc nist value", cipher.Bytes() == expected);

    nbase::CryptoBuffer recovered;
    Check("aes128cbc decrypt", nbase::AesCbcDecrypt(
                                   key.data(), key.size(), iv.data(),
                                   iv.size(), cipher.Bytes().data(),
                                   cipher.Bytes().size(), recovered, false));
    Check("aes128cbc roundtrip", recovered.Bytes() == plain);

    // NIST SP 800-38A F.2.2 / F.2.3 单分组。
    const std::string key192 =
        FromHex("8e73b0f7da0e6452c810f32b809079e562f8ead2522c6b7b");
    Check("aes192cbc encrypt", nbase::AesCbcEncrypt(
                                   key192.data(), key192.size(), iv.data(),
                                   iv.size(), plain.data(), 16, cipher, false));
    CheckHex("aes192cbc nist value", cipher,
             "4f021db243bc633d7178183a9fa071e8");

    const std::string key256 =
        FromHex("603deb1015ca71be2b73aef0857d7781"
                "1f352c073b6108d72d9810a30914dff4");
    Check("aes256cbc encrypt", nbase::AesCbcEncrypt(
                                   key256.data(), key256.size(), iv.data(),
                                   iv.size(), plain.data(), 16, cipher, false));
    CheckHex("aes256cbc nist value", cipher,
             "f58c4c04d6e5f1ba779eabfb5f7bfbd6");

    // PKCS#7 填充：覆盖空输入与各种边界长度。
    const char* kSizes[] = {"0", "1", "15", "16", "17", "31", "32", "33"};
    const size_t sizes[] = {0, 1, 15, 16, 17, 31, 32, 33};
    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); ++i) {
        std::string data;
        for (size_t j = 0; j < sizes[i]; ++j) {
            data.push_back(static_cast<char>((j * 37 + i * 11) & 0xFF));
        }
        nbase::CryptoBuffer enc;
        nbase::CryptoBuffer dec;
        const bool ok =
            nbase::AesCbcEncrypt(key.data(), key.size(), iv.data(), iv.size(),
                                 data.data(), data.size(), enc, true) &&
            nbase::AesCbcDecrypt(key.data(), key.size(), iv.data(), iv.size(),
                                 enc.Bytes().data(), enc.Bytes().size(), dec,
                                 true) &&
            dec.Bytes() == data;
        Check((std::string("aes128cbc pkcs7 size ") + kSizes[i]).c_str(), ok);
        if (sizes[i] > 0) {
            // 无填充时只有分组整数倍才允许加密。
            const bool multiple = (sizes[i] % 16 == 0);
            const bool encrypted = nbase::AesCbcEncrypt(
                key.data(), key.size(), iv.data(), iv.size(), data.data(),
                data.size(), enc, false);
            Check((std::string("aes128cbc nopad handling ") + kSizes[i]).c_str(),
                  encrypted == multiple);
        }
    }

    // 参数校验。
    Check("aes rejects bad key size",
          !nbase::AesCbcEncrypt(key.data(), 15, iv.data(), iv.size(),
                                plain.data(), 16, cipher, true));
    Check("aes rejects bad iv size",
          !nbase::AesCbcEncrypt(key.data(), key.size(), iv.data(), 8,
                                plain.data(), 16, cipher, true));
    Check("aes rejects null input",
          !nbase::AesCbcEncrypt(key.data(), key.size(), iv.data(), iv.size(),
                                nullptr, 1, cipher, true));

    // 大数据（多分组 / 多千字节）往返，覆盖输出缓冲增长路径。
    std::string big(1024 * 1024 + 7, '\0');
    for (size_t i = 0; i < big.size(); ++i) {
        big[i] = static_cast<char>((i * 131 + 17) & 0xFF);
    }
    nbase::CryptoBuffer big_cipher;
    nbase::CryptoBuffer big_plain;
    Check("aes128cbc 1mb roundtrip",
          nbase::AesCbcEncrypt(key.data(), key.size(), iv.data(), iv.size(),
                               big.data(), big.size(), big_cipher, true) &&
              nbase::AesCbcDecrypt(key.data(), key.size(), iv.data(), iv.size(),
                                   big_cipher.Bytes().data(), big_cipher.Size(),
                                   big_plain, true) &&
              big_plain.Bytes() == big);

    nbase::CryptoBuffer big_tag;
    Check("aes128gcm 1mb roundtrip",
          nbase::AesGcmEncrypt(key.data(), key.size(), key.data(), 12,
                               big.data(), big.size(), big_cipher, big_tag) &&
              nbase::AesGcmDecrypt(key.data(), key.size(), key.data(), 12,
                                   big_cipher.Bytes().data(), big_cipher.Size(),
                                   big_tag.Bytes().data(), big_tag.Size(),
                                   big_plain) &&
              big_plain.Bytes() == big);
}

void TestAesGcm() {
    nbase::CryptoBuffer cipher;
    nbase::CryptoBuffer tag;

    // NIST GCM Test Case 1：空明文。
    const std::string zero_key(16, '\0');
    const std::string zero_iv(12, '\0');
    Check("aes128gcm empty encrypt",
          nbase::AesGcmEncrypt(zero_key.data(), zero_key.size(),
                               zero_iv.data(), zero_iv.size(), nullptr, 0,
                               cipher, tag));
    Check("aes128gcm empty ciphertext", cipher.Empty());
    CheckHex("aes128gcm empty tag", tag,
             "58e2fccefa7e3061367f1d57a4e7455a");

    nbase::CryptoBuffer recovered;
    Check("aes128gcm empty decrypt",
          nbase::AesGcmDecrypt(zero_key.data(), zero_key.size(),
                               zero_iv.data(), zero_iv.size(), nullptr, 0,
                               tag.Bytes().data(), tag.Size(), recovered));
    Check("aes128gcm empty roundtrip", recovered.Empty());

    // NIST GCM Test Case 2。
    const std::string zero_block(16, '\0');
    Check("aes128gcm block encrypt",
          nbase::AesGcmEncrypt(zero_key.data(), zero_key.size(),
                               zero_iv.data(), zero_iv.size(),
                               zero_block.data(), zero_block.size(), cipher,
                               tag));
    CheckHex("aes128gcm block ciphertext", cipher,
             "0388dace60b6a392f328c2b971b2fe78");
    CheckHex("aes128gcm block tag", tag,
             "ab6e47d42cec13bdf53a67b21257bddf");

    // NIST GCM Test Case 5：256 位密钥 + AAD。
    const std::string key = FromHex(
        "feffe9928665731c6d6a8f9467308308"
        "feffe9928665731c6d6a8f9467308308");
    const std::string iv = FromHex("cafebabefacedbaddecaf888");
    const std::string aad = FromHex("feedfacedeadbeeffeedfacedeadbeefabaddad2");
    const std::string plain = FromHex(
        "d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a72"
        "1c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b39");
    const std::string expected_cipher = FromHex(
        "522dc1f099567d07f47f37a32a84427d643a8cdcbfe5c0c97598a2bd2555d1aa"
        "8cb08e48590dbb3da7b08b1056828838c5f61e6393ba7a0abcc9f662");

    Check("aes256gcm aad encrypt",
          nbase::AesGcmEncrypt(key.data(), key.size(), iv.data(), iv.size(),
                               plain.data(), plain.size(), cipher, tag,
                               aad.data(), aad.size()));
    Check("aes256gcm aad ciphertext", cipher.Bytes() == expected_cipher);
    CheckHex("aes256gcm aad tag", tag,
             "76fc6ece0f4e1768cddf8853bb2d551b");

    Check("aes256gcm aad decrypt",
          nbase::AesGcmDecrypt(key.data(), key.size(), iv.data(), iv.size(),
                               cipher.Bytes().data(), cipher.Size(),
                               tag.Bytes().data(), tag.Size(), recovered,
                               aad.data(), aad.size()));
    Check("aes256gcm aad roundtrip", recovered.Bytes() == plain);

    // 认证失败必须返回 false。
    std::string bad_tag = tag.Bytes();
    bad_tag[0] ^= 0x01;
    Check("aes256gcm rejects bad tag",
          !nbase::AesGcmDecrypt(key.data(), key.size(), iv.data(), iv.size(),
                                cipher.Bytes().data(), cipher.Size(),
                                bad_tag.data(), bad_tag.size(), recovered,
                                aad.data(), aad.size()));
    Check("aes256gcm rejects short tag",
          !nbase::AesGcmDecrypt(key.data(), key.size(), iv.data(), iv.size(),
                                cipher.Bytes().data(), cipher.Size(),
                                tag.Bytes().data(), 8, recovered,
                                aad.data(), aad.size()));
    Check("aes256gcm rejects bad aad",
          !nbase::AesGcmDecrypt(key.data(), key.size(), iv.data(), iv.size(),
                                cipher.Bytes().data(), cipher.Size(),
                                tag.Bytes().data(), tag.Size(), recovered,
                                aad.data(), aad.size() - 1));

    std::string bad_cipher = cipher.Bytes();
    bad_cipher[0] ^= 0x01;
    Check("aes256gcm rejects bad ciphertext",
          !nbase::AesGcmDecrypt(key.data(), key.size(), iv.data(), iv.size(),
                                bad_cipher.data(), bad_cipher.size(),
                                tag.Bytes().data(), tag.Size(), recovered,
                                aad.data(), aad.size()));
}

void TestChaCha20() {
    const std::string key = FromHex(
        "808182838485868788898a8b8c8d8e8f"
        "909192939495969798999a9b9c9d9e9f");
    const std::string nonce = FromHex("070000004041424344454647");
    const std::string aad = FromHex("50515253c0c1c2c3c4c5c6c7");
    const std::string plain(
        "Ladies and Gentlemen of the class of '99: If I could offer you only "
        "one tip for the future, sunscreen would be it.");
    const std::string expected = FromHex(
        "d31a8d34648e60db7b86afbc53ef7ec2a4aded51296e08fea9e2b5a736ee62d6"
        "3dbea45e8ca9671282fafb69da92728b1a71de0a9e060b2905d6a5b67ecd3b36"
        "92ddbd7f2d778b8c9803aee328091b58fab324e4fad675945585808b4831d7bc"
        "3ff4def08e4b7a9de576d26586cec64b6116");
    const std::string expected_tag = FromHex("1ae10b594f09e26a7e902ecbd0600691");

    nbase::CryptoBuffer cipher;
    nbase::CryptoBuffer tag;
    Check("chacha20 encrypt",
          nbase::ChaCha20Poly1305Encrypt(
              key.data(), key.size(), nonce.data(), nonce.size(),
              plain.data(), plain.size(), cipher, tag, aad.data(), aad.size()));
    Check("chacha20 rfc8439 ciphertext", cipher.Bytes() == expected);
    Check("chacha20 rfc8439 tag", tag.Bytes() == expected_tag);

    nbase::CryptoBuffer recovered;
    Check("chacha20 decrypt",
          nbase::ChaCha20Poly1305Decrypt(
              key.data(), key.size(), nonce.data(), nonce.size(),
              cipher.Bytes().data(), cipher.Size(), tag.Bytes().data(),
              tag.Size(), recovered, aad.data(), aad.size()));
    Check("chacha20 roundtrip", recovered.Bytes() == plain);

    std::string bad_tag = tag.Bytes();
    bad_tag[15] ^= 0x80;
    Check("chacha20 rejects bad tag",
          !nbase::ChaCha20Poly1305Decrypt(
              key.data(), key.size(), nonce.data(), nonce.size(),
              cipher.Bytes().data(), cipher.Size(), bad_tag.data(),
              bad_tag.size(), recovered, aad.data(), aad.size()));
    Check("chacha20 rejects bad nonce size",
          !nbase::ChaCha20Poly1305Encrypt(
              key.data(), key.size(), nonce.data(), 8, plain.data(),
              plain.size(), cipher, tag, aad.data(), aad.size()));
}

void TestDes() {
    const std::string key = FromHex(
        "0123456789abcdeffedcba987654321089abcdef01234567");
    const std::string iv = FromHex("1234567890abcdef");
    const std::string plain("The quick brown fox jumps over the lazy dog");
    const std::string expected = FromHex(
        "c64e358b46fa685a2783f59e8981b90aa69317b82599d940096587fa34a1a091"
        "c27ae033bb1255ede1c9bcb2273e377f");

    nbase::CryptoBuffer cipher;
    Check("des3 encrypt", nbase::DesEde3CbcEncrypt(
                              key.data(), key.size(), iv.data(), iv.size(),
                              plain.data(), plain.size(), cipher, true));
    Check("des3 known ciphertext", cipher.Bytes() == expected);

    nbase::CryptoBuffer recovered;
    Check("des3 decrypt", nbase::DesEde3CbcDecrypt(
                              key.data(), key.size(), iv.data(), iv.size(),
                              cipher.Bytes().data(), cipher.Size(), recovered,
                              true));
    Check("des3 roundtrip", recovered.Bytes() == plain);
    Check("des3 rejects short key",
          !nbase::DesEde3CbcEncrypt(key.data(), 16, iv.data(), iv.size(),
                                    plain.data(), plain.size(), cipher, true));
    Check("des3 rejects bad iv",
          !nbase::DesEde3CbcEncrypt(key.data(), key.size(), iv.data(), 16,
                                    plain.data(), plain.size(), cipher, true));
}

void TestRsa() {
    const std::string msg = "RSA cross-check message: hello OAEP-SHA256";
    const std::string public_pem = ReadFile("rsa_public.pem");
    const std::string private_pem = ReadFile("rsa_private.pem");
    const std::string public_der = ReadFile("rsa_public.der");
    const std::string private_der = ReadFile("rsa_private.der");
    const std::string encrypted_pem = ReadFile("rsa_private_enc.pem");
    const std::string encrypted_der = ReadFile("rsa_private_enc.der");

    Check("rsa test files present",
          !public_pem.empty() && !private_pem.empty() && !public_der.empty() &&
              !private_der.empty() && !encrypted_pem.empty() &&
              !encrypted_der.empty());

    nbase::RsaKey public_key;
    Check("rsa load public pem", public_key.LoadPublicKeyPem(public_pem));
    Check("rsa public has public", public_key.HasPublicKey());
    Check("rsa public has no private", !public_key.HasPrivateKey());
    Check("rsa key size", public_key.KeySize() == 256);
    Check("rsa max pkcs1", public_key.MaxPlaintextSize(
                               nbase::RsaPadding::kPkcs1) == 245);
    Check("rsa max oaep1", public_key.MaxPlaintextSize(
                               nbase::RsaPadding::kOaepSha1) == 214);
    Check("rsa max oaep256", public_key.MaxPlaintextSize(
                                 nbase::RsaPadding::kOaepSha256) == 190);

    nbase::CryptoBuffer cipher;
    Check("rsa encrypt oaep256",
          public_key.Encrypt(msg.data(), msg.size(), cipher,
                             nbase::RsaPadding::kOaepSha256));
    Check("rsa ciphertext size", cipher.Size() == 256);
    Check("rsa write crosscheck ciphertext",
          WriteFile("rsa_cpp_oaep256.b64", cipher.Base64()));

    nbase::RsaKey private_key;
    Check("rsa load private pem", private_key.LoadPrivateKeyPem(private_pem));
    Check("rsa private has private", private_key.HasPrivateKey());
    Check("rsa private has public", private_key.HasPublicKey());

    nbase::CryptoBuffer decrypted;
    Check("rsa decrypt own ciphertext",
          private_key.Decrypt(cipher.Bytes().data(), cipher.Size(), decrypted,
                              nbase::RsaPadding::kOaepSha256));
    Check("rsa roundtrip", decrypted.Bytes() == msg);

    // Python(cryptography) 加密、C++ 解密。
    const struct {
        const char* file;
        nbase::RsaPadding padding;
        const char* name;
    } py_cases[] = {
        {"rsa_py_oaep256.bin", nbase::RsaPadding::kOaepSha256, "oaep256"},
        {"rsa_py_oaep1.bin", nbase::RsaPadding::kOaepSha1, "oaep1"},
        {"rsa_py_pkcs1.bin", nbase::RsaPadding::kPkcs1, "pkcs1"},
    };
    for (const auto& item : py_cases) {
        const std::string data = ReadFile(item.file);
        nbase::CryptoBuffer out;
        const bool ok = !data.empty() &&
                        private_key.Decrypt(data.data(), data.size(), out,
                                            item.padding) &&
                        out.Bytes() == msg;
        Check((std::string("rsa decrypt python ") + item.name).c_str(), ok);
    }

    // 错误填充方式必须失败。
    const std::string py_pkcs1 = ReadFile("rsa_py_pkcs1.bin");
    Check("rsa rejects wrong padding",
          !private_key.Decrypt(py_pkcs1.data(), py_pkcs1.size(), decrypted,
                               nbase::RsaPadding::kOaepSha256));
    Check("rsa last error set", !private_key.LastError().empty());

    // DER 与加密私钥。
    nbase::RsaKey der_public;
    Check("rsa load public der",
          der_public.LoadPublicKeyDer(public_der.data(), public_der.size()));
    nbase::RsaKey der_private;
    Check("rsa load private der",
          der_private.LoadPrivateKeyDer(private_der.data(), private_der.size()));
    Check("rsa der roundtrip",
          der_private.Decrypt(cipher.Bytes().data(), cipher.Size(), decrypted,
                              nbase::RsaPadding::kOaepSha256) &&
              decrypted.Bytes() == msg);

    nbase::RsaKey enc_pem_key;
    Check("rsa load encrypted pem",
          enc_pem_key.LoadPrivateKeyPem(encrypted_pem, "test-pass"));
    Check("rsa encrypted pem decrypt",
          enc_pem_key.Decrypt(cipher.Bytes().data(), cipher.Size(), decrypted,
                              nbase::RsaPadding::kOaepSha256) &&
              decrypted.Bytes() == msg);

    nbase::RsaKey enc_der_key;
    Check("rsa load encrypted der",
          enc_der_key.LoadPrivateKeyDer(encrypted_der.data(),
                                        encrypted_der.size(), "test-pass"));
    Check("rsa encrypted der decrypt",
          enc_der_key.Decrypt(cipher.Bytes().data(), cipher.Size(), decrypted,
                              nbase::RsaPadding::kOaepSha256) &&
              decrypted.Bytes() == msg);

    nbase::RsaKey wrong_pass;
    Check("rsa rejects wrong passphrase",
          !wrong_pass.LoadPrivateKeyPem(encrypted_pem, "wrong-pass"));
    Check("rsa wrong pass last error", !wrong_pass.LastError().empty());

    // 非 RSA 密钥必须在载入阶段被拒绝。
    nbase::RsaKey ec_key;
    Check("rsa rejects non-rsa key",
          !ec_key.LoadPrivateKeyPem(ReadFile("ec_private.pem")));
    Check("rsa non-rsa last error", !ec_key.LastError().empty());

    // 文件加载自动识别 PEM / DER。
    nbase::RsaKey file_public;
    Check("rsa load public file",
          file_public.LoadPublicKeyFile("rsa_public.der"));
    Check("rsa load public pem file",
          file_public.LoadPublicKeyFile("rsa_public.pem"));
    nbase::RsaKey file_private;
    Check("rsa load private file",
          file_private.LoadPrivateKeyFile("rsa_private.pem"));

    // 公钥不能解密；密文长度错误必须被拒绝。
    nbase::RsaKey only_public;
    Check("rsa load public only",
          only_public.LoadPublicKeyPem(public_pem));
    Check("rsa public cannot decrypt",
          !only_public.Decrypt(cipher.Bytes().data(), cipher.Size(),
                               decrypted, nbase::RsaPadding::kOaepSha256));
    Check("rsa rejects wrong ciphertext length",
          !private_key.Decrypt(cipher.Bytes().data(), cipher.Size() - 1,
                               decrypted, nbase::RsaPadding::kOaepSha256));
    Check("rsa rejects oversized plaintext",
          !public_key.Encrypt(std::string(191, 'a').data(), 191, cipher,
                              nbase::RsaPadding::kOaepSha256));
}

void TestCipherMetadata() {
    using nbase::CipherAlgorithm;
    Check("cipher key size aes128", nbase::CipherKeySize(
                                        CipherAlgorithm::kAes128Cbc) == 16);
    Check("cipher key size aes256", nbase::CipherKeySize(
                                        CipherAlgorithm::kAes256Gcm) == 32);
    Check("cipher iv size des", nbase::CipherIvSize(
                                    CipherAlgorithm::kDesEde3Cbc) == 8);
    Check("cipher block size aes", nbase::CipherBlockSize(
                                       CipherAlgorithm::kAes256Gcm) == 1);
    Check("cipher aead gcm",
          nbase::CipherIsAead(CipherAlgorithm::kAes128Gcm));
    Check("cipher aead chacha",
          nbase::CipherIsAead(CipherAlgorithm::kChaCha20Poly1305));
    Check("cipher not aead cbc",
          !nbase::CipherIsAead(CipherAlgorithm::kAes128Cbc));
    Check("hash name", std::strcmp(nbase::HashAlgorithmName(
                            nbase::HashAlgorithm::kSha256), "SHA256") == 0);
    Check("hash size", nbase::HashAlgorithmSize(
                           nbase::HashAlgorithm::kSha512) == 64);

    // 非法枚举值必须安全失败，而不是访问空指针。
    const CipherAlgorithm invalid = static_cast<CipherAlgorithm>(999);
    nbase::CryptoBuffer out;
    Check("cipher invalid algorithm",
          !nbase::SymmetricEncrypt(invalid, "0123456789abcdef", 16,
                                   "0123456789abcdef", 16, "x", 1, out));
}

}  // namespace

int main() {
    TestChecksums();
    TestAesCbc();
    TestAesGcm();
    TestChaCha20();
    TestDes();
    TestRsa();
    TestCipherMetadata();

    if (g_failures == 0) {
        std::printf("ALL TESTS PASSED\n");
        return 0;
    }
    std::printf("%d TEST(S) FAILED\n", g_failures);
    return 1;
}

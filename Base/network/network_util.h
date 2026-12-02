// Network utility function

#ifndef BASE_NETWORK_NETWORK_UTIL_H_
#define BASE_NETWORK_NETWORK_UTIL_H_

#include "nio_base.h"
#include <vector>
#include "base/base_export.h"

namespace nbase 
{
// 确保网络子系统已初始化（Windows 下为 Winsock，其它平台为空操作）。
// 线程安全、可重复调用；本库内部在需要的位置会自动调用，外部一般无需关心。
BASE_EXPORT bool EnsureNetworkInitialized();

// 获取本机IP地址
BASE_EXPORT bool GetIpAddressList(std::vector<uint32_t> &ip_addresses);
BASE_EXPORT bool GetIpAddressList(std::vector<std::string> &ip_addresses);

// 本机 IPv4 地址及其子网掩码。两者都是主机字节序（192.168.1.10 / 255.255.255.0
// 对应 0xC0A8010A / 0xFFFFFF00），可直接参与 ip & netmask 之类的网段运算，
// 与 Core/utils/NetWork 的 ip / netmask 参数约定一致。
struct IpAddressMask
{
	uint32_t ip;
	uint32_t netmask;
};

// 获取本机所有 IPv4 地址及其掩码（主机字节序）。
// 与 GetIpAddressList 互补：后者只给地址，且地址来源可能无法确定掩码；本函数
// 只返回能确定掩码的条目，可直接用于网段扫描 / 广播地址计算。
// Windows 下取 GetAdaptersAddresses 的 OnLinkPrefixLength（Vista+）；系统未给出
// 合法前缀（IPv4 大于 32，通常为 255）的条目用 GetIpAddrTable 的 dwMask 补齐，
// 两者都取不到的条目会被跳过，不会凭空生成掩码。
// 返回 false 表示枚举失败或没有任何可用条目（此时 address_list 为空）。
BASE_EXPORT bool GetIpAddressListWithMask(std::vector<IpAddressMask> &address_list);
    
// 获取本机MAC地址
BASE_EXPORT bool GetMacAddress(std::string &mac_address);
    
// 是否内网IP
BASE_EXPORT bool IsInternalIP(const uint32_t ip);
BASE_EXPORT bool IsInternalIP(const std::string &ip);
    
// 字符串IP地址转换成数值地址
BASE_EXPORT uint32_t InetStringToNumber(const char *ip);
BASE_EXPORT uint32_t InetStringToNumber(const std::string &ip);
    
// 数值地址转换成字符串IP地址
BASE_EXPORT std::string InetNumberToString(uint32_t ip);
    
// 把IP地址和端口拼成字符串
BASE_EXPORT std::string MakeNetAddress(const uint32_t ip, const uint16_t port);
BASE_EXPORT std::string MakeNetAddress(const std::string &ip, const uint16_t port);
    
// 从地址字符串中获取IP地址和端口（address 必须形如 "127.0.0.1:80"，主机部分必须是数值 IPv4）
BASE_EXPORT bool AnalyzeNetAddress(const std::string &address, uint32_t &out_ip, uint16_t &out_port);

// 解析 "域名或IP:端口"，把域名通过 DNS 解析成 IPv4 地址。
// 失败时若 out_error 非空，会写入具体原因（含错误码），便于定位问题。
BASE_EXPORT bool AnalyzeNetDomain(const std::string& address, uint32_t& out_ip, uint16_t& out_port,
                                  std::string* out_error = nullptr);
BASE_EXPORT std::string GetHostname(uint32_t ip_host);
// 由 host order 的 IP/端口构造 IPv4 地址。
BASE_EXPORT sockaddr_in MakeSockAddr(UINT32 ipHostOrder, UINT16 portHostOrder);

BASE_EXPORT bool IsIPv4Valid(const std::string& address);
}  // namespace nbase

#endif  // BASE_NETWORK_NETWORK_UTIL_H_

// Copyright (c) 2011, NetEase Inc. All rights reserved.
//
// Author: rl
// Date: 2011/11/6
//
// Network utility function

#include "network_util.h"
#include "base/util/string_util.h"
#include <sstream>
#include <stdlib.h>
#include <map>
#include <mutex>
#include <vector>

#if defined (OS_WIN)
#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <nb30.h>
#include <snmp.h>
#include <iphlpapi.h>
#include <netioapi.h>
#else
#include <net/if_dl.h>
#if defined (OS_IOS) && !defined (IFT_ETHER)
#define IFT_ETHER   0x06 /* Ethernet CSMACD */ 
#else
#include <net/if_types.h>
#endif
#include <ifaddrs.h>
#endif

namespace nbase 
{

namespace
{
#if defined (OS_WIN)
std::once_flag g_winsock_once;
bool           g_winsock_ok    = false;
int            g_winsock_error = 0;

void InitWinsockOnce()
{
	WSADATA wsa_data;
	std::memset(&wsa_data, 0, sizeof(wsa_data));
	// 必须先调用 WSAStartup，否则 getaddrinfo/socket 等都会返回 WSANOTINITIALISED(10093)。
	g_winsock_error = WSAStartup(MAKEWORD(2, 2), &wsa_data);
	g_winsock_ok    = (g_winsock_error == 0);
}
#endif

// 仅用于拼装失败原因：Winsock 初始化失败时的错误码（非 Windows 平台恒为 0）。
int NetworkInitErrorCode()
{
#if defined (OS_WIN)
	return g_winsock_error;
#else
	return 0;
#endif
}
}  // namespace

BASE_EXPORT bool EnsureNetworkInitialized()
{
#if defined (OS_WIN)
	// call_once 保证进程内只初始化一次，且多线程并发调用安全。
	std::call_once(g_winsock_once, InitWinsockOnce);
	return g_winsock_ok;
#else
	return true;
#endif
}

BASE_EXPORT bool GetIpAddressList(std::vector<uint32_t> &ip_addresses)
{
	ip_addresses.clear();

	if (!EnsureNetworkInitialized())
		return false;
	
	char host_name[128];
	if (::gethostname(host_name, sizeof(host_name)) == 0)
	{
		struct hostent *host;
		host = ::gethostbyname(host_name);
		for (int i = 0; host != NULL && host->h_addr_list[i] != NULL; ++i) 
		{
			char *ip = ::inet_ntoa(*(struct in_addr*)host->h_addr_list[i]);
			if (ip)
			{
				ip_addresses.push_back(InetStringToNumber(ip));
			}
		}
	}
	return ip_addresses.size() > 0; 
}

BASE_EXPORT bool GetIpAddressList(std::vector<std::string> &ip_addresses)
{
	ip_addresses.clear();

	if (!EnsureNetworkInitialized())
		return false;
	
	char host_name[128];
	std::string ip_address;
	if (::gethostname(host_name, 128) == 0)
	{
		struct hostent *host;
		host = ::gethostbyname(host_name);
		for (int i = 0; host != NULL && host->h_addr_list[i] != NULL; ++i) 
		{
			char *ip = ::inet_ntoa(*(struct in_addr*)host->h_addr_list[i]);
			if (ip)
			{
				ip_address.assign(ip, strlen(ip));
				ip_addresses.push_back(ip_address);
			}
		}
	}
	return ip_addresses.size() > 0;        
}

#if defined(OS_WIN)
namespace
{
// IPv4 前缀长度 -> 主机字节序掩码。ConvertLengthToIpv4Mask 返回网络字节序；
// 长度非法（IPv4 大于 32，系统常用 255 表示未知）时它返回 ERROR_INVALID_PARAMETER，
// 这里如实返回 false，由调用方决定怎么补。
bool PrefixLengthToHostMask(ULONG prefix_length, uint32_t &out_mask)
{
	ULONG mask_network_order = 0;
	if (::ConvertLengthToIpv4Mask(prefix_length, &mask_network_order) != NO_ERROR)
		return false;
	out_mask = ntohl(mask_network_order);
	return true;
}

// 从 GetIpAddrTable 读 IPv4 -> 掩码（均为主机字节序），用于补齐系统未给出
// 合法前缀长度的条目。取不到时返回空表。
std::map<uint32_t, uint32_t> QueryIpMaskTable()
{
	std::map<uint32_t, uint32_t> mask_table;

	ULONG out_buf_len = 0;
	if (::GetIpAddrTable(NULL, &out_buf_len, FALSE) != ERROR_INSUFFICIENT_BUFFER || out_buf_len == 0)
		return mask_table;

	std::vector<unsigned char> buffer(out_buf_len);
	PMIB_IPADDRTABLE table = reinterpret_cast<PMIB_IPADDRTABLE>(buffer.data());
	if (::GetIpAddrTable(table, &out_buf_len, FALSE) != NO_ERROR)
		return mask_table;

	for (DWORD i = 0; i < table->dwNumEntries; ++i)
	{
		const MIB_IPADDRROW &row = table->table[i];
		// dwAddr / dwMask 都是网络字节序。
		mask_table[ntohl(row.dwAddr)] = ntohl(row.dwMask);
	}
	return mask_table;
}
}  // namespace
#endif

BASE_EXPORT bool GetIpAddressListWithMask(std::vector<IpAddressMask> &address_list)
{
	address_list.clear();

#if defined(OS_WIN)
	// IP Helper API 不依赖 Winsock 初始化，故这里不调用 EnsureNetworkInitialized。

	const ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
	ULONG out_buf_len = 16 * 1024;
	std::vector<unsigned char> buffer(out_buf_len);
	ULONG ret = ::GetAdaptersAddresses(AF_INET, flags, NULL,
		reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data()), &out_buf_len);
	if (ret == ERROR_BUFFER_OVERFLOW)
	{
		buffer.resize(out_buf_len);
		ret = ::GetAdaptersAddresses(AF_INET, flags, NULL,
			reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data()), &out_buf_len);
	}
	if (ret != NO_ERROR)
		return false;

	std::map<uint32_t, uint32_t> mask_table;    // 惰性加载：只有前缀长度非法时才查表
	for (PIP_ADAPTER_ADDRESSES adapter = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data());
		adapter != NULL; adapter = adapter->Next)
	{
		for (PIP_ADAPTER_UNICAST_ADDRESS unicast = adapter->FirstUnicastAddress;
			unicast != NULL; unicast = unicast->Next)
		{
			if (unicast->Address.lpSockaddr == NULL ||
				unicast->Address.lpSockaddr->sa_family != AF_INET)
				continue;

			const struct sockaddr_in *addr =
				reinterpret_cast<const struct sockaddr_in *>(unicast->Address.lpSockaddr);
			IpAddressMask item;
			item.ip = ntohl(addr->sin_addr.s_addr);     // 网络序 -> 主机序
			if (!PrefixLengthToHostMask(unicast->OnLinkPrefixLength, item.netmask))
			{
				if (mask_table.empty())
					mask_table = QueryIpMaskTable();
				std::map<uint32_t, uint32_t>::const_iterator it = mask_table.find(item.ip);
				if (it == mask_table.end())
					continue;   // 查不到掩码就不返回，避免给出错误网段
				item.netmask = it->second;
			}
			address_list.push_back(item);
		}
	}
#else
	// 掩码目前只有 Windows 实现；其它平台请继续用 GetIpAddressList 取地址。
#endif

	return !address_list.empty();
}

#if defined(OS_WIN)
typedef struct _ASTAT  
{  
	ADAPTER_STATUS adapt;  
	NAME_BUFFER NameBuffer[30];  
}ASTAT, *PASTAT;
//通过NetBIOS获取MAC地址
bool GetMacAddressByNetBIOS(std::string &mac_address)
{
	ASTAT     Adapter;  
	NCB       Ncb;  
	UCHAR     uRetCode;  
	LANA_ENUM lenum;  
	int       i;  
	memset(&Ncb, 0, sizeof(Ncb));
	Ncb.ncb_command = NCBENUM;  
	Ncb.ncb_buffer  = (UCHAR *)&lenum;  
	Ncb.ncb_length  = sizeof(lenum);  
	uRetCode        = Netbios(&Ncb);  
	for (i=0; i < lenum.length; ++i)  
	{  
		memset(&Ncb, 0, sizeof(Ncb));  
		Ncb.ncb_command  = NCBRESET;  
		Ncb.ncb_lana_num = lenum.lana[i];  
		uRetCode         = Netbios(&Ncb);                                       
		memset(&Ncb, 0, sizeof(Ncb));  
		Ncb.ncb_command  = NCBASTAT;  
		Ncb.ncb_lana_num = lenum.lana[i];  
		strcpy((char *)Ncb.ncb_callname, "*                               ");  
		Ncb.ncb_buffer   = (unsigned char *)&Adapter;  
		Ncb.ncb_length   = sizeof(Adapter);  
		uRetCode         = Netbios(&Ncb);  
		if (uRetCode == 0)  
		{  
			if (Adapter.adapt.adapter_address[0]+  
				Adapter.adapt.adapter_address[1]+  
				Adapter.adapt.adapter_address[2]+  
				Adapter.adapt.adapter_address[3]+  
				Adapter.adapt.adapter_address[4]+  
				Adapter.adapt.adapter_address[5]!=0)  
			{
				StringPrintf(mac_address, "%02x-%02x-%02x-%02x-%02x-%02x",  
					Adapter.adapt.adapter_address[0],  
					Adapter.adapt.adapter_address[1],  
					Adapter.adapt.adapter_address[2],  
					Adapter.adapt.adapter_address[3],  
					Adapter.adapt.adapter_address[4],  
					Adapter.adapt.adapter_address[5]); 

				return true;  
			}  
		}
	}
	return false;
}
/*
bool ParseMac(const std::string &input, std::string &mac_address)
{
	//using boost
	const static boost::regex expression(
		"([0-9a-fA-F]{2})-([0-9a-fA-F]{2})-([0-9a-fA-F]{2})-([0-9a-fA-F]{2})-([0-9a-fA-F]{2})-([0-9a-fA-F]{2})",
		boost::regex::perl | boost::regex::icase);
	boost::cmatch what; 
	if(boost::regex_search(input.c_str(), what, expression)) 
	{
		mac_address = what[1] + "-" + what[2] + "-" + what[3] + "-" + what[4] + "-" + what[5] + "-" + what[6];
		return true;
	}
	return false;
}
//通过对控制台ipconfig /all命令重定向
bool GetMacAddressByCmd(std::string &mac_address)
{
	bool ret = false;
	//初始化返回MAC地址缓冲区
	SECURITY_ATTRIBUTES sa; 
	sa.nLength = sizeof(SECURITY_ATTRIBUTES); 
	sa.lpSecurityDescriptor = NULL; 
	sa.bInheritHandle = TRUE; 
	//创建管道
	HANDLE read_pipe = NULL;
	HANDLE write_pipe = NULL;
	if(CreatePipe(&read_pipe, &write_pipe, &sa, 0) == TRUE)
	{
		//控制命令行窗口信息
		STARTUPINFO si; 
		memset(&si, 0, sizeof(si));
		//返回进程信息
		PROCESS_INFORMATION pi;
		si.cb = sizeof(STARTUPINFO); 
		GetStartupInfo(&si); 
		si.hStdError = write_pipe; 
		si.hStdOutput = write_pipe; 
		si.wShowWindow = SW_HIDE; //隐藏命令行窗口
		si.dwFlags = STARTF_USESHOWWINDOW | STARTF_USESTDHANDLES;

		//创建获取命令行进程
		if (::CreateProcessW(NULL, L"ipconfig /all", NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi) == TRUE) 
		{ 
			WaitForSingleObject(pi.hProcess, 3000); // 设置超时时间，防止Vista、Win7等操作系统卡死
			unsigned long count;
			CloseHandle(write_pipe);
			std::string buffer(1024 * 10, '\0'); // 准备足够大的缓冲区
			if(ReadFile(read_pipe, const_cast<char*>(buffer.data()), buffer.size() - 1, &count, 0) == TRUE)
			{
				buffer.resize(buffer.find_first_of('\0')); // 截掉缓冲区后面多余的'\0'
				ret = ParseMac(buffer, mac_address);//提取MAC地址串
			}
			CloseHandle(pi.hThread); 
			CloseHandle(pi.hProcess); 
		}
		CloseHandle(write_pipe); // VS2010下调试，此处会有“An invalid handle was specified”的中断，直接运行正常，原因未知。VS2008上正常。
		CloseHandle(read_pipe);
	}
	return ret;
}*/

//通过SNMP(简单网络访问协议)
bool GetMacAddressBySNMP(std::string &mac_address)
{
	bool ret = false;
	if (!EnsureNetworkInitialized())
		return false;

	// Load the SNMP dll and get the addresses of the functions necessary
	const HINSTANCE m_dll = LoadLibrary(L"inetmib1.dll");
	if (m_dll < (HINSTANCE) HINSTANCE_ERROR)
		return false;

	const PFNSNMPEXTENSIONINIT f_SnmpExtensionInit = (PFNSNMPEXTENSIONINIT) GetProcAddress(m_dll, "SnmpExtensionInit");
//	const PFNSNMPEXTENSIONINITEX f_SnmpExtensionInitEx = (PFNSNMPEXTENSIONINITEX) GetProcAddress(m_dll, "SnmpExtensionInitEx");
	const PFNSNMPEXTENSIONQUERY f_SnmpExtensionQuery = (PFNSNMPEXTENSIONQUERY) GetProcAddress(m_dll, "SnmpExtensionQuery");
// 	const PFNSNMPEXTENSIONTRAP f_SnmpExtensionTrap = (PFNSNMPEXTENSIONTRAP) GetProcAddress(m_dll, "SnmpExtensionTrap");
	HANDLE poll_for_trap_event;
	AsnObjectIdentifier supported_view;
	f_SnmpExtensionInit(GetTickCount(), &poll_for_trap_event, &supported_view);

	// Initialize the variable list to be retrieved by f_SnmpExtensionQuery
	const AsnObjectIdentifier MIB_NULL = { 0, 0 };

	RFC1157VarBind var_bind[2];
	var_bind[0].name = MIB_NULL;
	var_bind[1].name = MIB_NULL;

	RFC1157VarBindList var_bind_list;
	var_bind_list.list = var_bind;

	UINT OID_ifEntryType[] = { 1, 3, 6, 1, 2, 1, 2, 2, 1, 3 };
	UINT OID_ifEntryNum[] = { 1, 3, 6, 1, 2, 1, 2, 1 };
	UINT OID_ipMACEntAddr[] = { 1, 3, 6, 1, 2, 1, 2, 2, 1, 6 };
	AsnObjectIdentifier MIB_ifMACEntAddr = { sizeof(OID_ipMACEntAddr) / sizeof(UINT), OID_ipMACEntAddr };
	AsnObjectIdentifier MIB_ifEntryType = { sizeof(OID_ifEntryType) / sizeof(UINT), OID_ifEntryType };
	AsnObjectIdentifier MIB_ifEntryNum = { sizeof(OID_ifEntryNum) / sizeof(UINT), OID_ifEntryNum };

	// Copy in the OID to find the number of entries in the Inteface table
	var_bind_list.len = 1;        // Only retrieving one item
	SnmpUtilOidCpy(&var_bind[0].name, &MIB_ifEntryNum);
	AsnInteger errorStatus;
	AsnInteger errorIndex;
	f_SnmpExtensionQuery(ASN_RFC1157_GETNEXTREQUEST, &var_bind_list, &errorStatus, &errorIndex);
	var_bind_list.len = 2;

	// Copy in the OID of ifType, the type of interface
	SnmpUtilOidCpy(&var_bind[0].name, &MIB_ifEntryType);

	// Copy in the OID of ifPhysAddress, the address
	SnmpUtilOidCpy(&var_bind[1].name, &MIB_ifMACEntAddr);

	for(int j = 0; j < var_bind[0].value.asnValue.number; j++)
	{
		// Submit the query.  Responses will be loaded into var_bind_list.
		// We can expect this call to succeed a # of times corresponding to the # of adapters reported to be in the system
		if(f_SnmpExtensionQuery(ASN_RFC1157_GETNEXTREQUEST, &var_bind_list, &errorStatus, &errorIndex) == FALSE)
			continue;
		// Confirm that the proper type has been returned
		if(SnmpUtilOidNCmp(&var_bind[0].name, &MIB_ifEntryType, MIB_ifEntryType.idLength) != 0)
			continue;
		// Type 6 describes ethernet interfaces
		if(var_bind[0].value.asnValue.number != 6) 
			continue;
		// Confirm that we have an address here
		if(SnmpUtilOidNCmp(&var_bind[1].name, &MIB_ifMACEntAddr, MIB_ifMACEntAddr.idLength) != 0)
			continue;
		if(var_bind[1].value.asnValue.address.stream == NULL)
			continue;
		// Ignore all dial-up networking adapters
		if ((var_bind[1].value.asnValue.address.stream[0] == 0x44)
			&& (var_bind[1].value.asnValue.address.stream[1] == 0x45)
			&& (var_bind[1].value.asnValue.address.stream[2] == 0x53)
			&& (var_bind[1].value.asnValue.address.stream[3] == 0x54)
			&& (var_bind[1].value.asnValue.address.stream[4] == 0x00)) 
			continue;
		// Ignore NULL addresses returned by other network interfaces
		if ((var_bind[1].value.asnValue.address.stream[0] == 0x00)
			&& (var_bind[1].value.asnValue.address.stream[1] == 0x00)
			&& (var_bind[1].value.asnValue.address.stream[2] == 0x00)
			&& (var_bind[1].value.asnValue.address.stream[3] == 0x00)
			&& (var_bind[1].value.asnValue.address.stream[4] == 0x00)
			&& (var_bind[1].value.asnValue.address.stream[5] == 0x00)) 
			continue;

		StringPrintf(mac_address, "%02x-%02x-%02x-%02x-%02x-%02x",
			var_bind[1].value.asnValue.address.stream[0],
			var_bind[1].value.asnValue.address.stream[1],
			var_bind[1].value.asnValue.address.stream[2],
			var_bind[1].value.asnValue.address.stream[3],
			var_bind[1].value.asnValue.address.stream[4],
			var_bind[1].value.asnValue.address.stream[5]);

		ret = true;
		break;
	}

	// Free the bindings
	SnmpUtilVarBindFree(&var_bind[0]);
	SnmpUtilVarBindFree(&var_bind[1]);
	return ret;
}
//通过GetAdaptersInfo函数（适用于Windows 2000及以上版本）
bool GetMacAddressByAdaptersInfo(std::string &mac_address)
{
	bool ret = false;

	ULONG out_buf_len = sizeof(IP_ADAPTER_INFO);
	PIP_ADAPTER_INFO adapter_info = (IP_ADAPTER_INFO*)malloc(sizeof(IP_ADAPTER_INFO));
	if(adapter_info == NULL)
		return false;
	// Make an initial call to GetAdaptersInfo to get the necessary size into the out_buf_len variable
	if(GetAdaptersInfo(adapter_info, &out_buf_len) == ERROR_BUFFER_OVERFLOW) 
	{
		free(adapter_info);
		adapter_info = (IP_ADAPTER_INFO *)malloc(out_buf_len);
		if (adapter_info == NULL) 
			return false;
	}

	if(GetAdaptersInfo(adapter_info, &out_buf_len) == NO_ERROR)
	{
		PIP_ADAPTER_INFO adapter = adapter_info; 
		for(; adapter != NULL; adapter = adapter->Next)
		{
			// 确保是以太网
			if(adapter->Type != MIB_IF_TYPE_ETHERNET)
				continue;
			// 确保MAC地址的长度为 00-00-00-00-00-00
			if(adapter->AddressLength != 6)
				continue;

			StringPrintf(mac_address, "%02x-%02x-%02x-%02x-%02x-%02x",
				int (adapter->Address[0]),
				int (adapter->Address[1]),
				int (adapter->Address[2]),
				int (adapter->Address[3]),
				int (adapter->Address[4]),
				int (adapter->Address[5]));

			ret = true;
			break;
		}
	}

	free(adapter_info);
	return ret;
}
//通过GetAdaptersAddresses函数（适用于Windows XP及以上版本）
bool GetMacAddressByAdaptersAddresses(std::string &mac_address)
{
	bool ret = false;

	ULONG out_buf_len = sizeof(IP_ADAPTER_ADDRESSES);
	PIP_ADAPTER_ADDRESSES addresses = (IP_ADAPTER_ADDRESSES*)malloc(out_buf_len);
	if (addresses == NULL) 
		return false;
	// Make an initial call to GetAdaptersAddresses to get the necessary size into the ulOutBufLen variable
	if(GetAdaptersAddresses(AF_UNSPEC, 0, NULL, addresses, &out_buf_len) == ERROR_BUFFER_OVERFLOW)
	{
		free(addresses);
		addresses = (IP_ADAPTER_ADDRESSES*)malloc(out_buf_len);
		if (addresses == NULL) 
			return false;
	}

	if(GetAdaptersAddresses(AF_UNSPEC, 0, NULL, addresses, &out_buf_len) == NO_ERROR)
	{
		// If successful, output some information from the data we received
		PIP_ADAPTER_ADDRESSES curr_addresses = addresses;
		for(; curr_addresses != NULL; curr_addresses = curr_addresses->Next)
		{
			// 确保MAC地址的长度为 00-00-00-00-00-00
			if(curr_addresses->PhysicalAddressLength != 6)
				continue;

			StringPrintf(mac_address, "%02x-%02x-%02x-%02x-%02x-%02x",
				int (curr_addresses->PhysicalAddress[0]),
				int (curr_addresses->PhysicalAddress[1]),
				int (curr_addresses->PhysicalAddress[2]),
				int (curr_addresses->PhysicalAddress[3]),
				int (curr_addresses->PhysicalAddress[4]),
				int (curr_addresses->PhysicalAddress[5]));

			ret = true;
			break;
		}
	} 

	free(addresses);
	return ret;
}
#endif

BASE_EXPORT bool GetMacAddress(std::string &mac_address)
{
#if defined (OS_WIN)
	if (!EnsureNetworkInitialized())
		return false;
	//目前为止，尚未发现有任何一个通用的100%的适用于所有Windows平台的方法可以稳定的取得MAC地址。
	//优化后的解决方案：通过多种方法依次使用来提高成功率。modified by HarrisonFeng, 2014.5.23
	bool  success;
	if(true == (success = GetMacAddressByNetBIOS(mac_address)))
	{
		//LOG_PRO("---------------- GetMacAddressByNetBIOS: %s ----------------", mac_address.c_str());
		return true;
	}
	else if(true == (success = GetMacAddressBySNMP(mac_address)))
	{
		//LOG_PRO("---------------- GetMacAddressBySNMP: %s ----------------", mac_address.c_str());
		return true;
	}
	else if(true == (success = GetMacAddressByAdaptersInfo(mac_address)))
	{
		//LOG_PRO("---------------- GetMacAddressByAdaptersInfo: %s ----------------", mac_address.c_str());
		return true;
	}
	else if(true == (success = GetMacAddressByAdaptersAddresses(mac_address)))
	{
		//LOG_PRO("---------------- GetMacAddressByAdaptersAddresses: %s ----------------", mac_address.c_str());
		return true;
	}
	else
	{
		mac_address = "unknowuser00";  
	}
	return success;
#else    
	bool  success;
	struct ifaddrs *addrs;
	struct ifaddrs *cursor;
	const struct sockaddr_dl *dl_addr;
	success = (getifaddrs(&addrs) == 0);
	
	if (success) 
	{
		cursor = addrs;
		while (cursor != 0) 
		{
			if ((cursor->ifa_addr->sa_family == AF_LINK)
				&& (((const struct sockaddr_dl *)cursor->ifa_addr)->sdl_type == IFT_ETHER))
			{
				dl_addr = (const struct sockaddr_dl *)cursor->ifa_addr;         
				const unsigned char* base = (const unsigned char *)&dl_addr->sdl_data[dl_addr->sdl_nlen];
				
				mac_address.clear();
				for (int i = 0; i < dl_addr->sdl_alen; i++)
				{
					if (i != 0) 
					{
						mac_address.append(":");
					}
					char partial_addr[3];    
					sprintf(partial_addr, "%02X", base[i]);
					mac_address.append(partial_addr, 2);   
				}
				break;
			}
			cursor = cursor->ifa_next;
		}
		freeifaddrs(addrs);  
	} 
	return success;
#endif
}

/*
 * 检查是否为以下三类内网ip
 * A类: 10.0.0.0 ~ 10.255.255.255
 * B类: 172.16.0.0 ~ 172.31.255.255
 * C类: 192.168.0.0 ~ 192.168.255.255
 */
BASE_EXPORT bool IsInternalIP(const uint32_t ip)
{
	if ((ip >= 0x0A000000 && ip <= 0x0AFFFFFF) ||
		(ip >= 0xAC100000 && ip <= 0xAC1FFFFF) ||
		(ip >= 0xC0A80000 && ip <= 0xC0A8FFFF))
		return true;
	else
		return false;    
}
	
BASE_EXPORT bool IsInternalIP(const std::string &ip)
{
	return IsInternalIP(InetStringToNumber(ip));        
}

BASE_EXPORT uint32_t InetStringToNumber(const char *ip)
{
	if (NULL == ip)
		return 0;
	return ntohl(::inet_addr(ip));
}
	
BASE_EXPORT uint32_t InetStringToNumber(const std::string &ip)
{
	return InetStringToNumber(ip.c_str());
}

BASE_EXPORT std::string InetNumberToString(uint32_t ip)
{
	struct in_addr in;
	in.s_addr = htonl(ip);
	return std::string(::inet_ntoa(in));
}
	
BASE_EXPORT std::string MakeNetAddress(const uint32_t ip, const uint16_t port)
{
	std::stringstream buf;
	buf << InetNumberToString(ip) << ":" << port ;
	return buf.str();
}
	
BASE_EXPORT std::string MakeNetAddress(const std::string &ip, const uint16_t port)
{
	std::stringstream buf;
	buf << ip << ":" << port ;
	return buf.str();      
}

namespace
{
// 把 "host:port" / "[ipv6]:port" 拆成主机名和端口。
// 返回 false 表示格式非法（缺端口、端口非数字、端口越界、主机为空等）。
bool SplitHostPort(const std::string& address, std::string& out_host, uint16_t& out_port)
{
	const std::string text = StringTrimCopy(address);
	if (text.empty())
		return false;

	std::string host;
	std::string port_text;
	if (text[0] == '[')
	{
		// [::1]:443 形式：方括号内是主机，右方括号后必须紧跟 :端口
		const size_t close = text.find(']');
		if (close == std::string::npos)
			return false;
		host = text.substr(1, close - 1);
		if (close + 1 >= text.size() || text[close + 1] != ':')
			return false;
		port_text = text.substr(close + 2);
	}
	else
	{
		// 以最后一个 ':' 为界，兼容 "host:port"；主机部分不允许再含 ':'。
		const size_t colon = text.rfind(':');
		if (colon == std::string::npos)
			return false;
		host = text.substr(0, colon);
		port_text = text.substr(colon + 1);
		if (host.find(':') != std::string::npos)
			return false;
	}

	host = StringTrimCopy(host);
	if (host.empty())
		return false;

	uint64_t port = 0;
	if (!StringToUInt64(StringTrimCopy(port_text), port) || port > 65535)
		return false;

	out_host = host;
	out_port = static_cast<uint16_t>(port);
	return true;
}

// 把 getaddrinfo 的错误码翻译成可读文本，便于定位“域名无法解析”的具体原因。
std::string DescribeResolveError(int code, const std::string& host)
{
	std::string reason;
#if defined (OS_WIN)
	switch (code)
	{
	case WSAHOST_NOT_FOUND:  reason = "host not found (no DNS record)";             break;
	case WSATRY_AGAIN:       reason = "temporary DNS failure, try again";           break;
	case WSANO_RECOVERY:     reason = "unrecoverable DNS failure";                  break;
	case WSANO_DATA:         reason = "host has no IPv4 address";                   break;
	case WSANOTINITIALISED:  reason = "Winsock not initialized";                    break;
	case WSAETIMEDOUT:       reason = "DNS query timed out";                        break;
	default:                 reason = "DNS query failed";                           break;
	}
#else
	switch (code)
	{
	case EAI_NONAME:  reason = "host not found (no DNS record)";   break;
	case EAI_AGAIN:   reason = "temporary DNS failure, try again"; break;
	case EAI_FAIL:    reason = "unrecoverable DNS failure";        break;
	case EAI_MEMORY:  reason = "out of memory during DNS query";   break;
	default:          reason = "DNS query failed";                 break;
	}
#endif
	return StringPrintf("cannot resolve host \"%s\": %s (error %d)", host.c_str(), reason.c_str(), code);
}
}  // namespace

BASE_EXPORT bool AnalyzeNetAddress(const std::string &address, uint32_t &out_ip, uint16_t &out_port)
{
	std::string host;
	uint16_t port = 0;
	if (!SplitHostPort(address, host, port))
		return false;

	// 这里只接受数值 IPv4；域名请用 AnalyzeNetDomain。
	// 旧实现用 inet_addr，非法输入会得到 INADDR_NONE(255.255.255.255) 却仍返回 true。
	struct in_addr addr;
	std::memset(&addr, 0, sizeof(addr));
	if (::inet_pton(AF_INET, host.c_str(), &addr) != 1)
		return false;

	out_ip   = ntohl(addr.s_addr);
	out_port = port;
	return true;
}

BASE_EXPORT bool AnalyzeNetDomain(const std::string& address, uint32_t& out_ip, uint16_t& out_port,
                                  std::string* out_error)
{
	if (out_error)
		out_error->clear();

	std::string host;
	uint16_t port = 0;
	if (!SplitHostPort(address, host, port))
	{
		if (out_error)
			*out_error = StringPrintf("invalid address \"%s\", expected host:port", address.c_str());
		return false;
	}
	out_port = port;

	// 关键一步：Windows 下没有 WSAStartup 时 getaddrinfo 会直接失败（10093）。
	if (!EnsureNetworkInitialized())
	{
		if (out_error)
			*out_error = StringPrintf("Winsock initialization failed (error %d)", NetworkInitErrorCode());
		return false;
	}

	struct addrinfo hints;
	std::memset(&hints, 0, sizeof(hints));
	hints.ai_family   = AF_INET;        // 只取 IPv4
	hints.ai_socktype = SOCK_STREAM;    // 不设则可能返回不可用于 TCP 的结果

	struct addrinfo* result = nullptr;
	const int rc = ::getaddrinfo(host.c_str(), nullptr, &hints, &result);
	if (rc != 0 || result == nullptr)
	{
		if (out_error)
			*out_error = DescribeResolveError(rc, host);
		if (result)
			::freeaddrinfo(result);     // 极少数实现失败时仍会返回链表，避免泄漏
		return false;
	}

	// 遍历结果链，跳过非 IPv4 地址（防御式处理）。
	bool resolved = false;
	for (struct addrinfo* item = result; item != nullptr; item = item->ai_next)
	{
		if (item->ai_family != AF_INET || item->ai_addr == nullptr ||
			item->ai_addrlen < sizeof(struct sockaddr_in))
			continue;
		const struct sockaddr_in* addr = reinterpret_cast<const struct sockaddr_in*>(item->ai_addr);
		out_ip   = ntohl(addr->sin_addr.s_addr);
		resolved = true;
		break;
	}
	::freeaddrinfo(result);

	if (!resolved)
	{
		if (out_error)
			*out_error = StringPrintf("cannot resolve host \"%s\": no IPv4 address", host.c_str());
		return false;
	}
	return true;
}

BASE_EXPORT std::string GetHostname(uint32_t ip_host) {
	if (!EnsureNetworkInitialized())
		return std::string();

	struct sockaddr_in sa;
	std::memset(&sa, 0, sizeof(sa));    // 旧实现未初始化 sin_zero/sin_port
	sa.sin_family      = AF_INET;
	sa.sin_addr.s_addr = htonl(ip_host);

	char host[NI_MAXHOST] = { 0 };
	if (::getnameinfo(reinterpret_cast<sockaddr*>(&sa), sizeof(sa), host, NI_MAXHOST,
		NULL, 0, NI_NAMEREQD) != 0)
		return std::string();
	// 旧实现返回长度为 NI_MAXHOST 的字符串（尾部全是 '\0'），比较/拼接时会出现脏数据。
	return std::string(host);
}
	
BASE_EXPORT sockaddr_in MakeSockAddr(UINT32 ipHostOrder, UINT16 portHostOrder) {
	sockaddr_in addr{};
	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = htonl(ipHostOrder);
	addr.sin_port = htons(portHostOrder);
	return addr;
}
BASE_EXPORT bool IsIPv4Valid(const std::string& address) {
	if (address.empty() || address.size() > 15)
		return false;
	int octetCount = 0; // 当前段已收集的字符数
	int octetValue = 0; // 当前段的数值
	int dotCount = 0;   // 点的个数
	for (size_t i = 0; i < address.size(); ++i) {
		char c = address[i];
		if (c == '.') {
			if (octetCount == 0) 
				return false; // 连续点或开头就是点
			if (octetCount > 1 && address[i - octetCount] == '0')
				return false; // 前导零（如 "01"）
			if (++dotCount > 3)
				return false;
			octetCount = 0;
			octetValue = 0;
		}
		else if (c >= '0' && c <= '9') {
			octetValue = octetValue * 10 + (c - '0');
			if (++octetCount > 3 || octetValue > 255)
				return false; // 超过 3 位或数值超过 255
		}
		else return false; // 非法字符
	}
	if (octetCount == 0 || dotCount != 3)
		return false;
	if (octetCount > 1 && address[address.size() - octetCount] == '0')
		return false;
	return true;
}
}  // namespace nbase

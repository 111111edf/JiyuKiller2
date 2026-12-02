#pragma once
#include "base/base_config.h"
#if defined(OS_WIN)
#include <winnt.h>
#ifndef NT_SUCCESS
typedef LONG NTSTATUS;
#define NT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#endif
#include <winternl.h>
#define STATUS_INFO_LENGTH_MISMATCH      ((NTSTATUS)0xC0000004L)
#ifndef SE_DEBUG_PRIVILEGE
#define SE_DEBUG_PRIVILEGE 20
#endif // !SE_DEBUG_PRIVILEGE
#ifdef __cplusplus
extern "C" {
#endif
	NTSYSAPI NTSTATUS NTAPI RtlGetVersion(PRTL_OSVERSIONINFOW lpVersionInformation);
	NTSYSAPI NTSTATUS NTAPI ZwResumeProcess(HANDLE hProcess);
	NTSYSAPI NTSTATUS NTAPI ZwSuspendProcess(HANDLE hProcess);
	NTSYSAPI NTSTATUS NTAPI NtTerminateProcess(
		HANDLE ProcessHandle,
		NTSTATUS ExitStatus
	);
	//NTSYSAPI NTSTATUS NTAPI NtQuerySystemInformation(
	//	SYSTEM_INFORMATION_CLASS SystemInformationClass,
	//	PVOID SystemInformation,
	//	ULONG SystemInformationLength,
	//	PULONG ReturnLength
	//);
	NTSYSAPI NTSTATUS NTAPI RtlAdjustPrivilege(
		ULONG Privilege,
		BOOLEAN Enable,
		BOOLEAN CurrentThread,
		PBOOLEAN Enabled
	);
	NTSYSAPI NTSTATUS NTAPI ZwQueryInformationProcess(
		HANDLE ProcessHandle,
		PROCESSINFOCLASS ProcessInformationClass,
		PVOID ProcessInformation,
		ULONG ProcessInformationLength,
		PULONG ReturnLength
	);
	NTSYSAPI NTSTATUS NTAPI ZwQueryInformationThread(
		HANDLE ThreadHandle,
		THREADINFOCLASS ThreadInformationClass,
		PVOID ThreadInformation,
		ULONG ThreadInformationLength,
		PULONG ReturnLength
	);
	NTSYSAPI NTSTATUS NTAPI NtSetInformationProcess(
		HANDLE ProcessHandle,
		PROCESSINFOCLASS ProcessInformationClass,
		PVOID ProcessInformation,
		ULONG ProcessInformationLength
	);

#ifdef __cplusplus
}
#endif
#endif
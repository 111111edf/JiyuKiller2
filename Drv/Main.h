#pragma once
#include <ntddk.h> 
#include <wdf.h> 
#define IOCTL_DATA_CHANGED CTL_CODE(DeviceType, Function, Method, Access)
typedef struct _DEVICE_EXTENSION {
    PDEVICE_OBJECT pDeviceObject;
    UNICODE_STRING usDeviceName;
    UNICODE_STRING usSymLinkName;

    // 2. 同步对象（必须存储在非分页内存中）
    KSPIN_LOCK SharedMemLock;        // 保护共享内存的自旋锁
    PKEVENT pDataReadyEvent;         // 用户态触发的事件

    // 3. 共享内存资源
    HANDLE hSection;                 // 节对象句柄
    PVOID pMappedBase;              // 内核态映射基址
    SIZE_T ViewSize;                // 映射大小

    // 4. 状态标志
    BOOLEAN bDeviceStarted;
    BOOLEAN bSharedMemoryReady;
    
} DEVICE_EXTENSION, * PDEVICE_EXTENSION;

extern "C" {
    VOID DriverUnload(PDRIVER_OBJECT DriverObject);
    NTSTATUS DriverEntry(
        _In_ PDRIVER_OBJECT  DriverObject,   // 指向驱动对象的指针[reference:7]
        _In_ PUNICODE_STRING RegistryPath    // 驱动在注册表中的路径[reference:8]
    );
}

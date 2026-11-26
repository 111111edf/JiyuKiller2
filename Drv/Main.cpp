#include "Main.h"

VOID DriverUnload(PDRIVER_OBJECT DriverObject) {
    PDEVICE_OBJECT deviceObject = DriverObject->DeviceObject;
    if (!deviceObject) return;
    PDEVICE_EXTENSION extension = (PDEVICE_EXTENSION)deviceObject->DeviceExtension;
    // if (extension->someResourceHandle) {
    //     // 关闭句柄、释放内存等清理操作
    //     ZwClose(extension->someResourceHandle);
    // }

    IoDeleteDevice(deviceObject);
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath) {
    NTSTATUS status;
    PDEVICE_OBJECT deviceObject = NULL;
    UNICODE_STRING deviceName = RTL_CONSTANT_STRING(L"\\Device\\StudentTool");

    status = IoCreateDevice(DriverObject, sizeof(DEVICE_EXTENSION), &deviceName, FILE_DEVICE_UNKNOWN, 0, FALSE, &deviceObject);

    if (!NT_SUCCESS(status)) return status;

    PDEVICE_EXTENSION extension = (PDEVICE_EXTENSION)deviceObject->DeviceExtension;
    RtlZeroMemory(extension, sizeof(DEVICE_EXTENSION));
    extension->pDeviceObject = deviceObject;
    KeInitializeSpinLock(&extension->SharedMemLock);
    DriverObject->DriverUnload = DriverUnload;

    return STATUS_SUCCESS;
}

#pragma once
#include "Core/third_party/miniz/unzip.h"
#include "Core/third_party/miniz/zip.h"
#include <windows.h> // 用于资源加载
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
/* 状态结构体，保存 ZIP 数据及加载状态 */
typedef struct {
    uint8_t* data;          /* 压缩包数据 */
    size_t   size;          /* 数据大小 */
    int      loaded;        /* 1 表示已加载，0 表示未加载 */
} ZipUtilsState;
/* 初始化状态（置零） */
void ziputils_init(ZipUtilsState* state);

/* 释放状态内部数据（state->data）并重置 */
void ziputils_free(ZipUtilsState* state);

/* 从内存加载 ZIP 数据（会复制一份） */
int ziputils_load_from_memory(ZipUtilsState* state, const uint8_t* data, size_t size);

/* 从 Windows 资源加载 ZIP 数据（rcType 通常为 RT_RCDATA） */
int ziputils_load_from_rc_resource(ZipUtilsState* state, int resourceId, HMODULE hMod, const wchar_t* rcType);

/* 解压指定文件，outData 由 malloc 分配，调用者需 free，outSize 返回长度 */
int ziputils_extract_file(ZipUtilsState* state,
    const char* filename,
    char** outData,
    size_t* outSize,
    const char* password);

/* 向 ZIP 中添加文件（若已有数据则追加），成功则更新 state->data */
int ziputils_add_file(ZipUtilsState* state,
    const char* filename,
    const uint8_t* data,
    size_t dataSize,
    const char* password);

/* 获取当前 ZIP 数据指针和大小，返回值非空表示已加载 */
const uint8_t* ziputils_get_data(ZipUtilsState* state, size_t* outSize);

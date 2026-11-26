#include "Core/utils/ZipUtils.h"

typedef struct {
    uint8_t* data;      /* 缓冲区指针（可 realloc） */
    size_t   size;      /* 当前有效数据大小 */
    size_t   capacity;  /* 已分配内存大小 */
    size_t   currentPos;/* 当前读写位置 */
} ourmemory_t;

static voidpf ZCALLBACK mem_open(voidpf opaque, const char* filename, int mode) {
    (void)filename; (void)mode;
    return opaque;  /* 将 opaque 当作流句柄 */
}

static uLong ZCALLBACK mem_read(voidpf opaque, voidpf stream, void* buf, uLong size) {
    ourmemory_t* mem = (ourmemory_t*)opaque;
    (void)stream;
    uLong canRead = (mem->currentPos < mem->size) ?
        (uLong)((mem->size - mem->currentPos) < size ? mem->size - mem->currentPos : size) : 0;
    if (canRead > 0) {
        memcpy(buf, mem->data + mem->currentPos, canRead);
        mem->currentPos += canRead;
    }
    return canRead;
}

static uLong ZCALLBACK mem_write(voidpf opaque, voidpf stream, const void* buf, uLong size) {
    ourmemory_t* mem = (ourmemory_t*)opaque;
    (void)stream;
    size_t newPos = mem->currentPos + size;
    if (newPos > mem->capacity) {
        /* 扩展缓冲区（每次多分配一点，避免频繁 realloc） */
        size_t newCap = newPos + 1024;
        uint8_t* newData = (uint8_t*)realloc(mem->data, newCap);
        if (!newData) return 0;  /* 写入失败 */
        mem->data = newData;
        mem->capacity = newCap;
    }
    memcpy(mem->data + mem->currentPos, buf, size);
    mem->currentPos = newPos;
    if (newPos > mem->size) mem->size = newPos;
    return size;
}

static long ZCALLBACK mem_tell(voidpf opaque, voidpf stream) {
    (void)stream;
    return ((ourmemory_t*)opaque)->currentPos;
}

static long ZCALLBACK mem_seek(voidpf opaque, voidpf stream, uLong offset, int origin) {
    ourmemory_t* mem = (ourmemory_t*)opaque;
    (void)stream;
    switch (origin) {
    case ZLIB_FILEFUNC_SEEK_SET: mem->currentPos = offset; break;
    case ZLIB_FILEFUNC_SEEK_CUR: mem->currentPos += offset; break;
    case ZLIB_FILEFUNC_SEEK_END: mem->currentPos = mem->size + offset; break;
    default: return -1;
    }
    return 0;
}

static int ZCALLBACK mem_close(voidpf opaque, voidpf stream) {
    (void)opaque; (void)stream;
    return 0;
}

static void fill_memory_filefunc(zlib_filefunc_def* pzlib_filefunc_def, ourmemory_t* mem) {
    pzlib_filefunc_def->zopen_file = mem_open;
    pzlib_filefunc_def->zread_file = mem_read;
    pzlib_filefunc_def->zwrite_file = mem_write;
    pzlib_filefunc_def->ztell_file = mem_tell;
    pzlib_filefunc_def->zseek_file = mem_seek;
    pzlib_filefunc_def->zclose_file = mem_close;
    pzlib_filefunc_def->zerror_file = NULL;      /* 不需要错误检测 */
    pzlib_filefunc_def->opaque = mem;
}

static uint8_t* load_resource_data(int resourceId, HMODULE hMod, const wchar_t* rcType, size_t* outSize) {
    HRSRC hRes = FindResourceW(hMod, MAKEINTRESOURCE(resourceId), rcType);
    if (!hRes) return NULL;
    HGLOBAL hData = LoadResource(hMod, hRes);
    if (!hData) return NULL;
    void* pData = LockResource(hData);
    DWORD size = SizeofResource(hMod, hRes);
    if (size == 0) return NULL;

    uint8_t* buf = (uint8_t*)malloc(size);
    if (!buf) return NULL;
    memcpy(buf, pData, size);
    *outSize = size;
    return buf;
}

void ziputils_init(ZipUtilsState* state) {
    state->data = NULL;
    state->size = 0;
    state->loaded = 0;
}

void ziputils_free(ZipUtilsState* state) {
    if (state->data) {
        free(state->data);
        state->data = NULL;
    }
    state->size = 0;
    state->loaded = 0;
}

int ziputils_load_from_memory(ZipUtilsState* state, const uint8_t* data, size_t size) {
    if (!data || size == 0) return 0;
    /* 释放旧数据 */
    if (state->data) free(state->data);
    state->data = (uint8_t*)malloc(size);
    if (!state->data) return 0;
    memcpy(state->data, data, size);
    state->size = size;
    state->loaded = 1;
    return 1;
}

int ziputils_load_from_rc_resource(ZipUtilsState* state, int resourceId, HMODULE hMod, const wchar_t* rcType) {
    size_t size = 0;
    uint8_t* data = load_resource_data(resourceId, hMod, rcType, &size);
    if (!data) return 0;
    int ok = ziputils_load_from_memory(state, data, size);
    free(data);  /* load_from_memory 已复制，释放临时缓冲 */
    return ok;
}

int ziputils_extract_file(ZipUtilsState* state,
                          const char* filename,
                          char** outData,
                          size_t* outSize,
                          const char* password) {
    if (!outData || !outSize) return 0;

    *outData = NULL;
    *outSize = 0;

    if (!state || !filename) return 0;
    if (!state->loaded || !state->data || state->size == 0) return 0;

    ourmemory_t mem;
    mem.data = state->data;
    mem.size = state->size;
    mem.capacity = state->size;  /* 只读，不扩容 */
    mem.currentPos = 0;

    zlib_filefunc_def filefunc;
    fill_memory_filefunc(&filefunc, &mem);

    unzFile uf = unzOpen2("__notused__", &filefunc);
    if (!uf) return 0;

    int found = 0;
    unz_file_info fileInfo;
    int ret = unzGoToFirstFile(uf);

    while (ret == UNZ_OK) {
        /* 先获取文件信息，尤其是文件名长度 */
        if (unzGetCurrentFileInfo(uf, &fileInfo, NULL, 0,
                                  NULL, 0, NULL, 0) != UNZ_OK) {
            ret = unzGoToNextFile(uf);
            continue;
        }

        /* 动态分配文件名，避免固定 256 字节截断 */
        char* szFilename = (char*)malloc((size_t)fileInfo.size_filename + 1);
        if (!szFilename) {
            unzClose(uf);
            return 0;
        }

        if (unzGetCurrentFileInfo(uf, &fileInfo, szFilename,
                                  fileInfo.size_filename + 1,
                                  NULL, 0, NULL, 0) != UNZ_OK) {
            free(szFilename);
            ret = unzGoToNextFile(uf);
            continue;
        }

        int match = (strcmp(filename, szFilename) == 0);
        free(szFilename);

        if (match) {
            found = 1;
            break;
        }

        ret = unzGoToNextFile(uf);
    }

    if (!found) {
        unzClose(uf);
        return 0;
    }

    /* 防止 size_t 截断 */
    if (fileInfo.uncompressed_size > (uLong)((size_t)-1)) {
        unzClose(uf);
        return 0;
    }

    if (unzOpenCurrentFilePassword(uf,
                                   (password && password[0]) ? password : NULL) != UNZ_OK) {
        unzClose(uf);
        return 0;
    }

    size_t uncompressedSize = (size_t)fileInfo.uncompressed_size;

    /* 空文件特殊处理，避免 malloc(0) 的平台差异 */
    if (uncompressedSize == 0) {
        int closeRet = unzCloseCurrentFile(uf);
        unzClose(uf);

        if (closeRet != UNZ_OK) {
            return 0;
        }

        *outData = NULL;
        *outSize = 0;
        return 1;
    }

    *outData = (char*)malloc(uncompressedSize);
    if (!*outData) {
        unzCloseCurrentFile(uf);
        unzClose(uf);
        return 0;
    }

    /* 分块读取，避免 unzReadCurrentFile 的 int/unsigned int 溢出 */
    size_t total = 0;
    while (total < uncompressedSize) {
        size_t remain = uncompressedSize - total;
        unsigned int chunk = (remain > (size_t)INT_MAX)
            ? (unsigned int)INT_MAX
            : (unsigned int)remain;

        int readBytes = unzReadCurrentFile(uf, *outData + total, chunk);
        if (readBytes < 0) {
            free(*outData);
            *outData = NULL;
            unzCloseCurrentFile(uf);
            unzClose(uf);
            return 0;
        }

        if (readBytes == 0) { /* 提前 EOF */
            free(*outData);
            *outData = NULL;
            unzCloseCurrentFile(uf);
            unzClose(uf);
            return 0;
        }

        total += (size_t)readBytes;
    }

    int closeRet = unzCloseCurrentFile(uf);
    unzClose(uf);

    /* 检查 CRC 等错误 */
    if (closeRet != UNZ_OK) {
        free(*outData);
        *outData = NULL;
        *outSize = 0;
        return 0;
    }

    *outSize = total;
    return 1;
}

int ziputils_add_file(ZipUtilsState* state,
    const char* filename,
    const uint8_t* data,
    size_t dataSize,
    const char* password) {
    if (!data || dataSize == 0) return 0;

    ourmemory_t mem;
    mem.data = NULL;
    mem.size = 0;
    mem.capacity = 0;
    mem.currentPos = 0;

    /* 如果已有 ZIP 数据，将其复制到 ourmemory_t 中（可读写） */
    if (state->loaded && state->data && state->size > 0) {
        mem.data = (uint8_t*)malloc(state->size);
        if (!mem.data) return 0;
        memcpy(mem.data, state->data, state->size);
        mem.size = state->size;
        mem.capacity = state->size;
        mem.currentPos = 0;
    }

    zlib_filefunc_def filefunc;
    fill_memory_filefunc(&filefunc, &mem);

    int append = (mem.data != NULL) ? APPEND_STATUS_ADDINZIP : APPEND_STATUS_CREATE;
    zipFile zf = zipOpen2("__notused__", append, NULL, &filefunc);
    if (!zf) {
        if (mem.data) free(mem.data);
        return 0;
    }

    uLong crc = crc32(0L, Z_NULL, 0);
    crc = crc32(crc, data, (uInt)dataSize);

    int ret = ZIP_OK;
    if (!password || password[0] == '\0') {
        ret = zipOpenNewFileInZip(zf, filename, NULL, NULL, 0, NULL, 0, NULL,
            Z_DEFLATED, Z_BEST_COMPRESSION);
    }
    else {
        ret = zipOpenNewFileInZip3(zf, filename, NULL, NULL, 0, NULL, 0, NULL,
            Z_DEFLATED, Z_BEST_COMPRESSION, 0, -MAX_WBITS,
            DEF_MEM_LEVEL, Z_DEFAULT_STRATEGY,
            password, crc);
    }

    if (ret != ZIP_OK) {
        zipClose(zf, NULL);
        if (mem.data) free(mem.data);
        return 0;
    }

    ret = zipWriteInFileInZip(zf, data, (unsigned int)dataSize);
    if (ret != ZIP_OK) {
        zipCloseFileInZip(zf);
        zipClose(zf, NULL);
        if (mem.data) free(mem.data);
        return 0;
    }

    zipCloseFileInZip(zf);
    zipClose(zf, NULL);

    /* 更新状态：将新生成的 ZIP 数据存入 state */
    if (mem.data && mem.size > 0) {
        if (state->data) free(state->data);
        state->data = mem.data;          /* 直接接管 */
        state->size = mem.size;
        state->loaded = 1;
        /* 注意：mem.data 已被接管，无需再 free */
        return 1;
    }
    else {
        if (mem.data) free(mem.data);
        return 0;
    }
}

const uint8_t* ziputils_get_data(ZipUtilsState* state, size_t* outSize) {
    if (!state->loaded || !state->data) {
        *outSize = 0;
        return NULL;
    }
    *outSize = state->size;
    return state->data;
}

std::vector<uint8_t> LoadResourceData(int resourceId, HMODULE hMod, const wchar_t* rcType) {
    HRSRC hRes = FindResourceW(hMod, MAKEINTRESOURCE(resourceId), rcType);
    if (!hRes) return {};
    HGLOBAL hData = LoadResource(hMod, hRes);
    if (!hData) return {};
    void* pData = LockResource(hData);
    DWORD size = SizeofResource(hMod, hRes);
    return std::vector<uint8_t>(static_cast<uint8_t*>(pData), static_cast<uint8_t*>(pData) + size);
}
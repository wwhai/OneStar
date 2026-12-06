#include "os_store.h"

const char *os_error_string(os_err_t error)
{
    switch (error) {
    case OS_OK: return "success";
    case OS_ERR_INVALID_ARG: return "invalid argument";
    case OS_ERR_NOT_INITIALIZED: return "not initialized";
    case OS_ERR_NO_MEMORY: return "out of memory";
    case OS_ERR_IO: return "filesystem error";
    case OS_ERR_NETWORK: return "network error";
    case OS_ERR_MANIFEST_INVALID: return "invalid manifest";
    case OS_ERR_MANIFEST_VERSION: return "SDK version not supported";
    case OS_ERR_NOT_FOUND: return "not found";
    case OS_ERR_BUSY: return "busy";
    case OS_ERR_CANCELLED: return "cancelled";
    case OS_ERR_ARCH: return "architecture not supported";
    case OS_ERR_PERMISSION: return "permission denied";
    case OS_ERR_DEPENDENCY: return "dependency error";
    case OS_ERR_STORAGE: return "storage error";
    case OS_ERR_BAD_FORMAT: return "invalid binary format";
    case OS_ERR_CHECKSUM: return "checksum mismatch";
    case OS_ERR_SIGNATURE: return "signature verification failed";
    case OS_ERR_UNRESOLVED_SYM: return "unresolved symbol";
    case OS_ERR_RELOCATION: return "invalid relocation";
    case OS_ERR_NATIVE: return "native library error";
    case OS_ERR_LUA: return "Lua error";
    case OS_ERR_UNSUPPORTED: return "not supported";
    case OS_ERR_LIMIT: return "resource limit exceeded";
    case OS_ERR_ALREADY_EXISTS: return "already exists";
    case OS_ERR_TIME: return "system clock not set";
    default: return "unknown error";
    }
}

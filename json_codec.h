#ifndef JSON_CODEC_H
#define JSON_CODEC_H

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stddef.h>

typedef void* DCPATH_HANDLE;
typedef void* CJSON_HANDLE;
typedef struct JsonCodec JsonCodec;

struct JsonCodec {
    HMODULE hDll;

    CJSON_HANDLE (__stdcall *CreateObject)(void);
    CJSON_HANDLE (__stdcall *CreateArray)(void);
    CJSON_HANDLE (__stdcall *Parse)(const char* jsonText);
    void         (__stdcall *DestroyDoc)(CJSON_HANDLE root);
    char*        (__stdcall *Print)(CJSON_HANDLE root, int formatted);
    void         (__stdcall *FreeString)(char* str);

    int          (__stdcall *HasPath)(CJSON_HANDLE root, const char* path);
    const char*  (__stdcall *GetString)(CJSON_HANDLE root, const char* path, const char* fallback);
    double       (__stdcall *GetNumber)(CJSON_HANDLE root, const char* path, double fallback);
    int          (__stdcall *GetInt)(CJSON_HANDLE root, const char* path, int fallback);
    int          (__stdcall *GetBool)(CJSON_HANDLE root, const char* path, int fallback);

    int          (__stdcall *SetString)(CJSON_HANDLE root, const char* path, const char* value);
    int          (__stdcall *SetNumber)(CJSON_HANDLE root, const char* path, double value);
    int          (__stdcall *SetBool)(CJSON_HANDLE root, const char* path, int boolVal);
    int          (__stdcall *DeletePath)(CJSON_HANDLE root, const char* path);

    int          (__stdcall *GetArraySize)(CJSON_HANDLE arrayHandle);
    CJSON_HANDLE (__stdcall *GetArrayItem)(CJSON_HANDLE arrayHandle, int index);
    int          (__stdcall *ArrayAddString)(CJSON_HANDLE arrayHandle, const char* value);
    int          (__stdcall *ArrayAddNumber)(CJSON_HANDLE arrayHandle, double value);

    int          (*HasDuplicateString)(const JsonCodec* self, CJSON_HANDLE arrayHandle, const char* candidate);
    int          (*WipeAndFormatLogoutReminder)(char* usernameBuf, size_t bufSize, char* outMsg, size_t outMsgSize);

    void         (*Destroy)(JsonCodec* self);
};

JsonCodec* JsonCodec_Create(const char* dll_path);

#endif /* JSON_CODEC_H */
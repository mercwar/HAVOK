#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "json_codec.h"

static int equals_ignore_case(const char* a, const char* b) {
    if (!a || !b) {
        return 0;
    }

    while (*a && *b) {
        unsigned char ca = (unsigned char)*a;
        unsigned char cb = (unsigned char)*b;
        if (tolower(ca) != tolower(cb)) {
            return 0;
        }
        ++a;
        ++b;
    }

    return (*a == '\0' && *b == '\0') ? 1 : 0;
}

static int json_has_duplicate_string_impl(const JsonCodec* self, CJSON_HANDLE arrayHandle, const char* candidate) {
    int count;
    int i;

    if (!self || !arrayHandle || !candidate || candidate[0] == '\0') {
        return 0;
    }
    if (!self->GetArraySize || !self->GetArrayItem) {
        return 0;
    }

    count = self->GetArraySize(arrayHandle);
    for (i = 0; i < count; ++i) {
        CJSON_HANDLE item = self->GetArrayItem(arrayHandle, i);
        const char* existing = (const char*)item;
        if (existing && equals_ignore_case(existing, candidate)) {
            return 1;
        }
    }

    return 0;
}

static int json_wipe_and_format_logout_reminder_impl(
    char* usernameBuf,
    size_t bufSize,
    char* outMsg,
    size_t outMsgSize
) {
    if (usernameBuf && bufSize > 0) {
        SecureZeroMemory(usernameBuf, bufSize);
    }

    if (outMsg && outMsgSize > 0) {
        snprintf(
            outMsg,
            outMsgSize,
            "Remember to export and wipe your username before you log out."
        );
        outMsg[outMsgSize - 1] = '\0';
    }

    return 1;
}

static void json_destroy_impl(JsonCodec* self) {
    if (!self) {
        return;
    }
    if (self->hDll) {
        FreeLibrary(self->hDll);
    }
    SecureZeroMemory(self, sizeof(*self));
    free(self);
}

JsonCodec* JsonCodec_Create(const char* dll_path) {
    JsonCodec* j = (JsonCodec*)calloc(1, sizeof(JsonCodec));
    if (!j) {
        return NULL;
    }

    j->hDll = LoadLibraryA(
        dll_path ? dll_path : "C:/Mercwar-AI/dc2win/dc2win_bk/cJSON/bin/dc2cjson.dll"
    );
    if (!j->hDll) {
        free(j);
        return NULL;
    }

    *(FARPROC*)&j->CreateObject   = GetProcAddress(j->hDll, "CJ_CreateObject");
    *(FARPROC*)&j->CreateArray    = GetProcAddress(j->hDll, "CJ_CreateArray");
    *(FARPROC*)&j->Parse          = GetProcAddress(j->hDll, "CJ_Parse");
    *(FARPROC*)&j->DestroyDoc     = GetProcAddress(j->hDll, "CJ_Destroy");
    *(FARPROC*)&j->Print          = GetProcAddress(j->hDll, "CJ_Print");
    *(FARPROC*)&j->FreeString     = GetProcAddress(j->hDll, "CJ_FreeString");
    *(FARPROC*)&j->HasPath        = GetProcAddress(j->hDll, "CJ_HasPath");
    *(FARPROC*)&j->GetString      = GetProcAddress(j->hDll, "CJ_GetString");
    *(FARPROC*)&j->GetNumber      = GetProcAddress(j->hDll, "CJ_GetNumber");
    *(FARPROC*)&j->GetInt         = GetProcAddress(j->hDll, "CJ_GetInt");
    *(FARPROC*)&j->GetBool        = GetProcAddress(j->hDll, "CJ_GetBool");
    *(FARPROC*)&j->SetString      = GetProcAddress(j->hDll, "CJ_SetString");
    *(FARPROC*)&j->SetNumber      = GetProcAddress(j->hDll, "CJ_SetNumber");
    *(FARPROC*)&j->SetBool        = GetProcAddress(j->hDll, "CJ_SetBool");
    *(FARPROC*)&j->DeletePath     = GetProcAddress(j->hDll, "CJ_DeletePath");
    *(FARPROC*)&j->GetArraySize   = GetProcAddress(j->hDll, "CJ_GetArraySize");
    *(FARPROC*)&j->GetArrayItem   = GetProcAddress(j->hDll, "CJ_GetArrayItem");
    *(FARPROC*)&j->ArrayAddString = GetProcAddress(j->hDll, "CJ_ArrayAddString");
    *(FARPROC*)&j->ArrayAddNumber = GetProcAddress(j->hDll, "CJ_ArrayAddNumber");

    if (!j->CreateObject || !j->Parse || !j->Print || !j->DestroyDoc || !j->FreeString) {
        FreeLibrary(j->hDll);
        free(j);
        return NULL;
    }

    j->HasDuplicateString            = json_has_duplicate_string_impl;
    j->WipeAndFormatLogoutReminder = json_wipe_and_format_logout_reminder_impl;
    j->Destroy                       = json_destroy_impl;
    return j;
}
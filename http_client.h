#ifndef HTTP_CLIENT_H
#define HTTP_CLIENT_H

#include <stddef.h>

typedef struct HttpClient HttpClient;

struct HttpClient {
    int  (*Request)(HttpClient* self, const char* url, const char* method,
                    const char* body, char* out, size_t out_sz);
    int  (*UploadFile)(HttpClient* self, const char* local_path, char* url_out, size_t url_sz);
    int  (*DownloadFile)(HttpClient* self, const char* file_url, const char* save_path);
    void (*Destroy)(HttpClient* self);
};

HttpClient* HttpClient_Create(void);

#endif /* HTTP_CLIENT_H */
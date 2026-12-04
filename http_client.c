#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <curl/curl.h>
#include "http_client.h"

typedef struct {
    char*  data;
    size_t size;
    size_t cap;
} MemBuf;

static size_t write_mem_cb(void* contents, size_t size, size_t nmemb, void* userp) {
    size_t realsize = size * nmemb;
    MemBuf* mem = (MemBuf*)userp;

    if (mem->size + realsize + 1 > mem->cap) {
        size_t new_cap = (mem->cap == 0) ? 16384 : mem->cap * 2;
        while (new_cap < mem->size + realsize + 1) {
            new_cap *= 2;
        }
        char* ptr = (char*)realloc(mem->data, new_cap);
        if (!ptr) {
            return 0;
        }
        mem->data = ptr;
        mem->cap = new_cap;
    }

    memcpy(mem->data + mem->size, contents, realsize);
    mem->size += realsize;
    mem->data[mem->size] = '\0';
    return realsize;
}

static size_t write_file_cb(void* ptr, size_t size, size_t nmemb, void* stream) {
    return fwrite(ptr, size, nmemb, (FILE*)stream);
}

static void apply_common_curl_opts(CURL* curl, const char* url, long timeout_sec) {
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 10L);
    curl_easy_setopt(curl, CURLOPT_POSTREDIR, CURL_REDIR_POST_301);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, timeout_sec);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "HAVOK-StarMap/1.0");
    /* Match --ssl-no-revoke on Windows Schannel */
    curl_easy_setopt(curl, CURLOPT_SSL_OPTIONS, (long)CURLSSLOPT_NO_REVOKE);
}

static int http_req_impl(HttpClient* self, const char* url, const char* method,
                         const char* body, char* out, size_t out_sz) {
    CURL* curl;
    CURLcode res;
    struct curl_slist* headers = NULL;
    MemBuf chunk = { 0 };
    long http_code = 0;
    int has_body = (body && body[0] != '\0');

    (void)self;

    if (!url || url[0] == '\0' || !out || out_sz == 0) {
        return 0;
    }

    out[0] = '\0';
    curl = curl_easy_init();
    if (!curl) {
        snprintf(out, out_sz, "curl_easy_init failed");
        return 0;
    }

    apply_common_curl_opts(curl, url, 25L);
    headers = curl_slist_append(headers, "Accept: application/json");

    if (has_body) {
        headers = curl_slist_append(headers, "Content-Type: application/json");
        curl_easy_setopt(curl, CURLOPT_POST, 1L);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)strlen(body));
    } else if (method && method[0] != '\0' && _stricmp(method, "GET") != 0) {
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method);
    }

    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_mem_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void*)&chunk);

    res = curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK) {
        snprintf(out, out_sz, "libcurl error: %s", curl_easy_strerror(res));
        free(chunk.data);
        return 0;
    }

    if (http_code >= 200 && http_code < 300) {
        if (chunk.data) {
            snprintf(out, out_sz, "%s", chunk.data);
        }
        free(chunk.data);
        return 1;
    }

    snprintf(out, out_sz, "HTTP %ld: %.200s", http_code, chunk.data ? chunk.data : "");
    free(chunk.data);
    return 0;
}

static int http_upload_impl(HttpClient* self, const char* local_path, char* url_out, size_t url_sz) {
    CURL* curl;
    CURLcode res;
    curl_mime* mime = NULL;
    curl_mimepart* part = NULL;
    MemBuf chunk = { 0 };
    long http_code = 0;
    size_t len;

    (void)self;

    if (!local_path || local_path[0] == '\0' || !url_out || url_sz == 0) {
        return 0;
    }

    url_out[0] = '\0';
    curl = curl_easy_init();
    if (!curl) {
        snprintf(url_out, url_sz, "curl_easy_init failed");
        return 0;
    }

    apply_common_curl_opts(curl, "https://catbox.moe", 45L);

    mime = curl_mime_init(curl);
    part = curl_mime_addpart(mime);
    curl_mime_name(part, "reqtype");
    curl_mime_data(part, "fileupload", CURL_ZERO_TERMINATED);

    part = curl_mime_addpart(mime);
    curl_mime_name(part, "fileToUpload");
    curl_mime_filedata(part, local_path);

    curl_easy_setopt(curl, CURLOPT_MIMEPOST, mime);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_mem_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void*)&chunk);

    res = curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);

    curl_mime_free(mime);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK || http_code < 200 || http_code >= 300 || !chunk.data) {
        snprintf(url_out, url_sz, "Upload failed (%s / HTTP %ld)",
                 curl_easy_strerror(res), http_code);
        free(chunk.data);
        return 0;
    }

    snprintf(url_out, url_sz, "%s", chunk.data);
    free(chunk.data);

    len = strlen(url_out);
    while (len > 0 &&
           (url_out[len - 1] == '\r' || url_out[len - 1] == '\n' || url_out[len - 1] == ' ')) {
        url_out[--len] = '\0';
    }
    return (strncmp(url_out, "http", 4) == 0);
}

static int http_download_impl(HttpClient* self, const char* file_url, const char* save_path) {
    CURL* curl;
    CURLcode res;
    FILE* fp = NULL;
    long http_code = 0;

    (void)self;

    if (!file_url || file_url[0] == '\0' || !save_path || save_path[0] == '\0') {
        return 0;
    }

    if (fopen_s(&fp, save_path, "wb") != 0 || !fp) {
        return 0;
    }

    curl = curl_easy_init();
    if (!curl) {
        fclose(fp);
        return 0;
    }

    apply_common_curl_opts(curl, file_url, 45L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_file_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void*)fp);

    res = curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);

    curl_easy_cleanup(curl);
    fclose(fp);

    if (res != CURLE_OK || http_code < 200 || http_code >= 300) {
        DeleteFileA(save_path);
        return 0;
    }
    return 1;
}

static void http_destroy_impl(HttpClient* self) {
    if (!self) {
        return;
    }
    curl_global_cleanup();
    SecureZeroMemory(self, sizeof(*self));
    free(self);
}

HttpClient* HttpClient_Create(void) {
    HttpClient* c;
    curl_global_init(CURL_GLOBAL_DEFAULT);
    c = (HttpClient*)calloc(1, sizeof(HttpClient));
    if (!c) {
        return NULL;
    }
    c->Request      = http_req_impl;
    c->UploadFile   = http_upload_impl;
    c->DownloadFile = http_download_impl;
    c->Destroy      = http_destroy_impl;
    return c;
}

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "starmap_node.h"

#define SM_LOGOUT_REMINDER_TEXT \
    "Remember to export and wipe your username before you log out."

static void trim_inplace(char* s) {
    size_t len;
    size_t start = 0;

    if (!s) {
        return;
    }

    while (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n') {
        start++;
    }
    if (start > 0) {
        memmove(s, s + start, strlen(s + start) + 1);
    }

    len = strlen(s);
    while (len > 0 &&
           (s[len - 1] == ' ' || s[len - 1] == '\t' || s[len - 1] == '\r' || s[len - 1] == '\n')) {
        s[--len] = '\0';
    }
}

static void build_gas_url(const StarMapNode* self, char* out, size_t out_sz) {
    snprintf(
        out, out_sz, "https://%s.%s/%s/%s/%s",
        "script", "google.com", "macros/s", self->deploy_id, "exec"
    );
}

static void build_httpbin_url(char* out, size_t out_sz) {
    snprintf(out, out_sz, "https://%s/%s?show_env=1", "httpbin.org", "anything");
}

static void sanitize_pipe(const char* in, char* out, size_t out_sz) {
    size_t j = 0;

    if (!out || out_sz == 0) {
        return;
    }
    for (size_t i = 0; in && in[i] && j + 1 < out_sz; ++i) {
        out[j++] = (in[i] == '|') ? '/' : ((in[i] == '\r' || in[i] == '\n') ? ' ' : in[i]);
    }
    out[j] = '\0';
}

static int equals_trimmed_ci(const char* a, const char* b) {
    char ca[SM_STR_LEN];
    char cb[SM_STR_LEN];

    if (!a || !b) {
        return 0;
    }

    snprintf(ca, sizeof(ca), "%s", a);
    snprintf(cb, sizeof(cb), "%s", b);
    trim_inplace(ca);
    trim_inplace(cb);
    if (ca[0] == '\0' || cb[0] == '\0') {
        return 0;
    }
    return (_stricmp(ca, cb) == 0);
}

static int user_list_contains_ci(const char arr[][64], int count, const char* candidate) {
    for (int i = 0; i < count; ++i) {
        if (equals_trimmed_ci(arr[i], candidate)) {
            return 1;
        }
    }
    return 0;
}

static int array_contains(const char arr[][SM_STR_LEN], int count, const char* item) {
    for (int i = 0; i < count; ++i) {
        if (strcmp(arr[i], item) == 0 || equals_trimmed_ci(arr[i], item)) {
            return 1;
        }
    }
    return 0;
}

static void append_ring(char arr[][SM_STR_LEN], int* count, const char* item) {
    if (!item || !item[0] || array_contains(arr, *count, item)) {
        return;
    }
    if (*count >= SM_MAX_ITEMS) {
        memmove(arr[0], arr[1], (SM_MAX_ITEMS - 1) * SM_STR_LEN);
        *count = SM_MAX_ITEMS - 1;
    }
    snprintf(arr[(*count)++], SM_STR_LEN, "%s", item);
}

static void append_user_unique(char arr[][64], int* count, const char* user) {
    char clean[64];

    if (!user || !user[0] || user_list_contains_ci(arr, *count, user)) {
        return;
    }
    snprintf(clean, sizeof(clean), "%s", user);
    trim_inplace(clean);
    if (clean[0] == '\0') {
        return;
    }
    if (*count >= SM_MAX_ITEMS) {
        memmove(arr[0], arr[1], (SM_MAX_ITEMS - 1) * 64);
        *count = SM_MAX_ITEMS - 1;
    }
    snprintf(arr[(*count)++], 64, "%s", clean);
}

static void read_cj_array(JsonCodec* cj, CJSON_HANDLE doc, const char* key,
                           char* flat, int stride, int* count) {
    char path[64];
    int total = 0;
    int start = 0;

    *count = 0;
    while (total < 2048) {
        snprintf(path, sizeof(path), "%s[%d]", key, total);
        if (!cj->HasPath(doc, path)) {
            break;
        }
        total++;
    }

    if (total > SM_MAX_ITEMS) {
        start = total - SM_MAX_ITEMS;
    }

    for (int i = start; i < total && *count < SM_MAX_ITEMS; ++i) {
        const char* val;
        snprintf(path, sizeof(path), "%s[%d]", key, i);
        val = cj->GetString(doc, path, "");
        if (val && val[0]) {
            if (stride == 64) {
                append_user_unique((char (*)[64])flat, count, val);
            } else {
                append_ring((char (*)[SM_STR_LEN])flat, count, val);
            }
        }
    }
}

static void filter_other_users(StarMapNode* self) {
    self->other_user_count = 0;
    for (int i = 0; i < self->remote_user_count; ++i) {
        if (self->is_logged_in && equals_trimmed_ci(self->remote_users[i], self->alias)) {
            continue;
        }
        append_user_unique(self->other_users, &self->other_user_count, self->remote_users[i]);
    }
}

static void write_cj_array(JsonCodec* cj, CJSON_HANDLE doc, const char* key,
                           const char* flat, int stride, int count) {
    char path[64];
    for (int i = 0; i < count; ++i) {
        snprintf(path, sizeof(path), "%s[%d]", key, i);
        cj->SetString(doc, path, flat + (i * stride));
    }
}

static void merge_into_ring(char dst[][SM_STR_LEN], int* dst_count,
                            char src[][SM_STR_LEN], int src_count) {
    for (int i = 0; i < src_count; ++i) {
        if (src[i][0] && !array_contains(dst, *dst_count, src[i])) {
            append_ring(dst, dst_count, src[i]);
        }
    }
}

static char* build_full_state_json(StarMapNode* self) {
    JsonCodec* cj = self->json;
    CJSON_HANDLE doc = cj->CreateObject();
    char* printed;

    cj->SetString(doc, "rev", self->rev);
    cj->SetString(doc, "active_user", self->is_logged_in ? self->alias : "");
    cj->SetString(doc, "session_origin", "havok_starmap_c");

    write_cj_array(cj, doc, "users",    &self->remote_users[0][0], 64,         self->remote_user_count);
    write_cj_array(cj, doc, "chats",    &self->chats[0][0],        SM_STR_LEN, self->chat_count);
    write_cj_array(cj, doc, "whispers", &self->whispers[0][0],     SM_STR_LEN, self->whisper_count);
    write_cj_array(cj, doc, "trades",   &self->trades[0][0],       SM_STR_LEN, self->trade_count);
    write_cj_array(cj, doc, "replies",  &self->replies[0][0],      SM_STR_LEN, self->reply_count);
    write_cj_array(cj, doc, "uploads",  &self->uploads[0][0],      SM_STR_LEN, self->upload_count);

    printed = cj->Print(doc, 0);
    cj->DestroyDoc(doc);
    return printed;
}

static int pull_remote_state(StarMapNode* self, char* err_out, size_t err_sz) {
    JsonCodec* cj = self->json;
    char url[512];
    char raw[32768];
    CJSON_HANDLE doc;
    const char* rev_str;

    char prev_chats[SM_MAX_ITEMS][SM_STR_LEN];
    char prev_whispers[SM_MAX_ITEMS][SM_STR_LEN];
    char prev_trades[SM_MAX_ITEMS][SM_STR_LEN];
    char prev_replies[SM_MAX_ITEMS][SM_STR_LEN];
    char prev_uploads[SM_MAX_ITEMS][SM_STR_LEN];
    int prev_chat_n = self->chat_count;
    int prev_whisp_n = self->whisper_count;
    int prev_trade_n = self->trade_count;
    int prev_reply_n = self->reply_count;
    int prev_upload_n = self->upload_count;

    if (!cj) {
        snprintf(err_out, err_sz, "dc2cjson.dll missing");
        return 0;
    }

    memcpy(prev_chats, self->chats, sizeof(prev_chats));
    memcpy(prev_whispers, self->whispers, sizeof(prev_whispers));
    memcpy(prev_trades, self->trades, sizeof(prev_trades));
    memcpy(prev_replies, self->replies, sizeof(prev_replies));
    memcpy(prev_uploads, self->uploads, sizeof(prev_uploads));

    build_gas_url(self, url, sizeof(url));

    if (!self->http->Request(self->http, url, "GET", NULL, raw, sizeof(raw))) {
        snprintf(err_out, err_sz, "Remote server GET failed");
        return 0;
    }

    doc = cj->Parse(raw);
    if (!doc) {
        snprintf(err_out, err_sz, "JSON parse error");
        return 0;
    }

    rev_str = cj->GetString(doc, "rev", "init_0");
    if (rev_str && rev_str[0]) {
        snprintf(self->rev, sizeof(self->rev), "%s", rev_str);
    }

    read_cj_array(cj, doc, "users",    &self->remote_users[0][0], 64,         &self->remote_user_count);
    read_cj_array(cj, doc, "chats",    &self->chats[0][0],        SM_STR_LEN, &self->chat_count);
    read_cj_array(cj, doc, "whispers", &self->whispers[0][0],     SM_STR_LEN, &self->whisper_count);
    read_cj_array(cj, doc, "trades",   &self->trades[0][0],       SM_STR_LEN, &self->trade_count);
    read_cj_array(cj, doc, "replies",  &self->replies[0][0],      SM_STR_LEN, &self->reply_count);
    read_cj_array(cj, doc, "uploads",  &self->uploads[0][0],      SM_STR_LEN, &self->upload_count);

    cj->DestroyDoc(doc);

    merge_into_ring(self->chats,    &self->chat_count,    prev_chats,    prev_chat_n);
    merge_into_ring(self->whispers, &self->whisper_count, prev_whispers, prev_whisp_n);
    merge_into_ring(self->trades,   &self->trade_count,   prev_trades,   prev_trade_n);
    merge_into_ring(self->replies,  &self->reply_count,   prev_replies,  prev_reply_n);
    merge_into_ring(self->uploads,  &self->upload_count,  prev_uploads,  prev_upload_n);

    filter_other_users(self);
    return 1;
}
static int push_remote_state(StarMapNode* self, char* err_out, size_t err_sz) {
    char url[512];
    char raw[32768];
    char* body;
    int ok = 0;
    int attempt;

    snprintf(self->rev, sizeof(self->rev), "rev_%llu", (unsigned long long)GetTickCount64());
    build_gas_url(self, url, sizeof(url));
    body = build_full_state_json(self);
    if (!body) {
        if (err_out && err_sz > 0) {
            snprintf(err_out, err_sz, "Remote server POST failed (JSON build OOM)");
        }
        return 0;
    }

    for (attempt = 0; attempt < 3; attempt++) {
        raw[0] = '\0';
        ok = self->http->Request(self->http, url, "POST", body, raw, sizeof(raw));
        if (ok) {
            break;
        }
        if (attempt < 2) {
            Sleep(400 * (attempt + 1));
        }
    }

    self->json->FreeString(body);

    if (!ok && err_out && err_sz > 0) {
        snprintf(err_out, err_sz, "Remote server POST failed (%s)", raw[0] ? raw : "unknown");
    }
    return ok;
}




static void ensure_self_in_users(StarMapNode* self) {
    if (!self->is_logged_in || !self->alias[0]) {
        return;
    }
    append_user_unique(self->remote_users, &self->remote_user_count, self->alias);
}

static int node_is_duplicate_entry(const StarMapNode* self, const char* candidate) {
    if (!self || !candidate || candidate[0] == '\0') {
        return 0;
    }
    if (equals_trimmed_ci(self->alias, candidate)) {
        return 1;
    }
    if (user_list_contains_ci(self->remote_users, self->remote_user_count, candidate)) {
        return 1;
    }
    if (user_list_contains_ci(self->other_users, self->other_user_count, candidate)) {
        return 1;
    }
    if (array_contains(self->chats, self->chat_count, candidate)) {
        return 1;
    }
    if (array_contains(self->whispers, self->whisper_count, candidate)) {
        return 1;
    }
    if (array_contains(self->trades, self->trade_count, candidate)) {
        return 1;
    }
    if (array_contains(self->replies, self->reply_count, candidate)) {
        return 1;
    }
    if (array_contains(self->uploads, self->upload_count, candidate)) {
        return 1;
    }
    return 0;
}

static int node_wipe_username_reminder(StarMapNode* self, char* reminder_out, size_t reminder_sz) {
    if (self) {
        SecureZeroMemory(self->alias, sizeof(self->alias));
        self->is_logged_in = 0;
    }
    if (reminder_out && reminder_sz > 0) {
        snprintf(reminder_out, reminder_sz, "%s", SM_LOGOUT_REMINDER_TEXT);
        reminder_out[reminder_sz - 1] = '\0';
    }
    return 1;
}

static int node_sync(StarMapNode* self, char* log_out, size_t log_sz) {
    if (!pull_remote_state(self, log_out, log_sz)) {
        return 0;
    }
    snprintf(
        log_out, log_sz,
        "[HAVOK] Synced | Pilots Online: %d | Chats: %d | IMs: %d | Trades: %d",
        self->other_user_count, self->chat_count, self->whisper_count, self->trade_count
    );
    return 1;
}

static int node_login(StarMapNode* self, const char* alias, char* log_out, size_t log_sz) {
    char clean_alias[64];

    if (!alias || !alias[0]) {
        snprintf(log_out, log_sz, "Enter a pilot name first.");
        return 0;
    }
    snprintf(clean_alias, sizeof(clean_alias), "%s", alias);
    trim_inplace(clean_alias);
    if (clean_alias[0] == '\0') {
        snprintf(log_out, log_sz, "Enter a pilot name first.");
        return 0;
    }

    if (self->is_logged_in && !equals_trimmed_ci(self->alias, clean_alias)) {
        self->Logout(self);
    } else if (!self->is_logged_in &&
               user_list_contains_ci(self->remote_users, self->remote_user_count, clean_alias)) {
        snprintf(log_out, log_sz, "[HAVOK] Duplicate username rejected: %s", clean_alias);
        return 0;
    }

    snprintf(self->alias, sizeof(self->alias), "%s", clean_alias);
    self->is_logged_in = 1;

    if (!pull_remote_state(self, log_out, log_sz)) {
        return 0;
    }
    ensure_self_in_users(self);
    if (!push_remote_state(self, log_out, log_sz)) {
        return 0;
    }

    filter_other_users(self);
    snprintf(log_out, log_sz, "[HAVOK] Welcome, %s! Joined %s.", self->alias, self->current_room);
    return 1;
}

static int node_logout(StarMapNode* self) {
    char err[128];
    int w = 0;

    if (!self || !self->is_logged_in) {
        node_wipe_username_reminder(self, NULL, 0);
        return 0;
    }

    if (pull_remote_state(self, err, sizeof(err))) {
        for (int i = 0; i < self->remote_user_count; ++i) {
            if (!equals_trimmed_ci(self->remote_users[i], self->alias)) {
                if (w != i) {
                    snprintf(self->remote_users[w], 64, "%s", self->remote_users[i]);
                }
                w++;
            }
        }
        self->remote_user_count = w;
        self->is_logged_in = 0;
        push_remote_state(self, err, sizeof(err));
    }

    node_wipe_username_reminder(self, NULL, 0);
    return 1;
}

static int node_send_chat(StarMapNode* self, const char* text, char* log_out, size_t log_sz) {
    char clean[256];
    char line[SM_STR_LEN];

    if (!self->is_logged_in) {
        snprintf(log_out, log_sz, "Log in first to chat.");
        return 0;
    }
    if (!text || !text[0]) {
        return 0;
    }

    if (!pull_remote_state(self, log_out, log_sz)) {
        return 0;
    }
    ensure_self_in_users(self);
    sanitize_pipe(text, clean, sizeof(clean));
    snprintf(line, sizeof(line), "%s|%s|%s", self->current_room, self->alias, clean);
    append_ring(self->chats, &self->chat_count, line);

    if (!push_remote_state(self, log_out, log_sz)) {
        return 0;
    }
    filter_other_users(self);
    return 1;
}

static int node_send_whisper(StarMapNode* self, const char* target, const char* text,
                             char* log_out, size_t log_sz) {
    char clean[256];
    char line[SM_STR_LEN];

    if (!self->is_logged_in) {
        snprintf(log_out, log_sz, "Log in first to send IMs.");
        return 0;
    }
    if (!target || !target[0]) {
        snprintf(log_out, log_sz, "Click a pilot star on the 3D StarMap first.");
        return 0;
    }
    if (!text || !text[0]) {
        return 0;
    }

    if (!pull_remote_state(self, log_out, log_sz)) {
        return 0;
    }
    ensure_self_in_users(self);
    sanitize_pipe(text, clean, sizeof(clean));
    snprintf(line, sizeof(line), "%s|%s|%s", self->alias, target, clean);
    append_ring(self->whispers, &self->whisper_count, line);
    if (!push_remote_state(self, log_out, log_sz)) {
        return 0;
    }
    filter_other_users(self);
    snprintf(log_out, log_sz, "[HAVOK] IM transmitted to %s.", target);
    return 1;
}

static int node_upload_file(StarMapNode* self, const char* local_path,
                            char* url_out, size_t url_sz, char* log_out, size_t log_sz) {
    JsonCodec* cj = self->json;
    CJSON_HANDLE hb_doc;
    char* hb_str;
    char hb_url[128];
    char hb_resp[8192];
    char rec[SM_STR_LEN];
    const char* fname;

    fname = strrchr(local_path, 0x5C);
    fname = fname ? fname + 1 : local_path;
    if (!self->is_logged_in) {
        snprintf(log_out, log_sz, "Log in first to upload files.");
        return 0;
    }
    if (!self->http->UploadFile(self->http, local_path, url_out, url_sz)) {
        snprintf(log_out, log_sz, "File upload failed: %s", url_out);
        return 0;
    }

    hb_doc = cj->CreateObject();
    cj->SetString(hb_doc, "user", self->alias);
    cj->SetString(hb_doc, "filename", fname);
    cj->SetString(hb_doc, "file_url", url_out);
    hb_str = cj->Print(hb_doc, 0);
    cj->DestroyDoc(hb_doc);

    build_httpbin_url(hb_url, sizeof(hb_url));
    self->http->Request(self->http, hb_url, "POST", hb_str, hb_resp, sizeof(hb_resp));
    cj->FreeString(hb_str);

    if (pull_remote_state(self, log_out, log_sz)) {
        ensure_self_in_users(self);
        snprintf(rec, sizeof(rec), "%s|%s|%s", self->alias, fname, url_out);
        append_ring(self->uploads, &self->upload_count, rec);
        push_remote_state(self, log_out, log_sz);
        filter_other_users(self);
    }
    snprintf(log_out, log_sz, "[HAVOK] Uploaded %s -> %s", fname, url_out);
    return 1;
}

static int node_publish_trade(StarMapNode* self, const char* title, const char* raw_body,
                              const char* attach_url, char* log_out, size_t log_sz) {
    char c_title[96];
    char c_raw[180];
    char c_url[128];
    char item[SM_STR_LEN];
    unsigned long id = (unsigned long)(GetTickCount64() % 100000);

    if (!self->is_logged_in) {
        snprintf(log_out, log_sz, "Log in first to post a trade.");
        return 0;
    }
    if (!title || !title[0]) {
        snprintf(log_out, log_sz, "Enter a Trade Title.");
        return 0;
    }

    if (!pull_remote_state(self, log_out, log_sz)) {
        return 0;
    }
    ensure_self_in_users(self);
    sanitize_pipe(title, c_title, sizeof(c_title));
    sanitize_pipe(raw_body ? raw_body : "", c_raw, sizeof(c_raw));
    sanitize_pipe(attach_url ? attach_url : "", c_url, sizeof(c_url));
    snprintf(item, sizeof(item), "%lu|%s|%s|%s|%s", id, self->alias, c_title, c_raw, c_url);
    append_ring(self->trades, &self->trade_count, item);

    if (!push_remote_state(self, log_out, log_sz)) {
        return 0;
    }
    filter_other_users(self);
    snprintf(log_out, log_sz, "[HAVOK] Published RSS Trade #%lu (%s)", id, c_title);
    return 1;
}

static int node_reply_trade(StarMapNode* self, int trade_index, const char* reply_text,
                            char* log_out, size_t log_sz) {
    char trade_copy[SM_STR_LEN];
    char clean_reply[200];
    char item[SM_STR_LEN];
    char* pipe;

    if (!self->is_logged_in) {
        snprintf(log_out, log_sz, "Log in first to reply.");
        return 0;
    }
    if (trade_index < 0 || trade_index >= self->trade_count) {
        snprintf(log_out, log_sz, "Select a Trade post in the list first.");
        return 0;
    }
    if (!reply_text || !reply_text[0]) {
        return 0;
    }

    snprintf(trade_copy, sizeof(trade_copy), "%s", self->trades[trade_index]);
    pipe = strchr(trade_copy, '|');
    if (!pipe) {
        return 0;
    }
    *pipe = '\0';

    if (!pull_remote_state(self, log_out, log_sz)) {
        return 0;
    }
    ensure_self_in_users(self);
    sanitize_pipe(reply_text, clean_reply, sizeof(clean_reply));
    snprintf(item, sizeof(item), "%s|%s|%s", trade_copy, self->alias, clean_reply);
    append_ring(self->replies, &self->reply_count, item);

    if (!push_remote_state(self, log_out, log_sz)) {
        return 0;
    }
    filter_other_users(self);
    snprintf(log_out, log_sz, "[HAVOK] Replied to Trade #%s.", trade_copy);
    return 1;
}

static int node_download_trade(StarMapNode* self, int trade_index, const char* save_dir,
                               char* log_out, size_t log_sz) {
    char copy[SM_STR_LEN];
    char txt_path[MAX_PATH];
    char zip_path[MAX_PATH];
    char* id;
    char* author;
    char* title;
    char* raw;
    char* url;
    FILE* f = NULL;

    if (trade_index < 0 || trade_index >= self->trade_count) {
        snprintf(log_out, log_sz, "Select a Trade post in the list first.");
        return 0;
    }

    snprintf(copy, sizeof(copy), "%s", self->trades[trade_index]);
    id     = copy;
    author = strchr(id, '|');     if (!author) return 0; *author++ = '\0';
    title  = strchr(author, '|'); if (!title)  return 0; *title++  = '\0';
    raw    = strchr(title, '|');  if (!raw)    return 0; *raw++    = '\0';
    url    = strchr(raw, '|');    if (!url)    return 0; *url++    = '\0';

    snprintf(txt_path, sizeof(txt_path), "%s%ctrade_%s_%s.txt", save_dir, 0x5C, id, author);
    if (fopen_s(&f, txt_path, "wb") == 0 && f != NULL) {
        fprintf(
            f,
            "Trade #%s by %s\r\nTitle: %s\r\nAttachment: %s\r\n\r\nRaw Content:\r\n%s\r\n\r\nReplies:\r\n",
            id, author, title, url[0] ? url : "None", raw
        );
        for (int r = 0; r < self->reply_count; ++r) {
            char rcopy[SM_STR_LEN];
            char* rid;
            char* rauthor;
            char* rtext;
            snprintf(rcopy, sizeof(rcopy), "%s", self->replies[r]);
            rid     = rcopy;
            rauthor = strchr(rid, '|');     if (!rauthor) continue; *rauthor++ = '\0';
            rtext   = strchr(rauthor, '|'); if (!rtext)   continue; *rtext++   = '\0';
            if (strcmp(rid, id) == 0) {
                fprintf(f, "  - [%s]: %s\r\n", rauthor, rtext);
            }
        }
        fclose(f);
    }

    if (url[0]) {
        const char* remote_name = strrchr(url, '/');
        remote_name = remote_name ? remote_name + 1 : "attachment.zip";
        snprintf(zip_path, sizeof(zip_path), "%s%ctrade_%s_%s", save_dir, 0x5C, id, remote_name);
        if (self->http->DownloadFile(self->http, url, zip_path)) {
            snprintf(log_out, log_sz, "[HAVOK] Downloaded Trade #%s + file -> %s", id, zip_path);
            return 1;
        }
        snprintf(log_out, log_sz, "Saved raw text, but attachment download failed (%s).", url);
        return 0;
    }

    snprintf(log_out, log_sz, "[HAVOK] Saved Trade #%s raw content -> %s", id, txt_path);
    return 1;
}

static void node_destroy(StarMapNode* self) {
    if (!self) {
        return;
    }
    if (self->is_logged_in) {
        self->Logout(self);
    }
    if (self->http) {
        self->http->Destroy(self->http);
    }
    if (self->json) {
        self->json->Destroy(self->json);
    }
    SecureZeroMemory(self, sizeof(*self));
    free(self);
}

StarMapNode* StarMapNode_Create(const char* deploy_id) {
    StarMapNode* n = (StarMapNode*)calloc(1, sizeof(StarMapNode));
    if (!n) {
        return NULL;
    }
    snprintf(
        n->deploy_id, sizeof(n->deploy_id), "%s",
        (deploy_id && deploy_id[0])
            ? deploy_id
            : "AKfycbybTUTzinZn14LN2ZuzOctmX7vIr0hh4Fem3QSsmIPQlAFeTVHY-okTCvfWMEHHpjv75Q"
    );
    snprintf(n->current_room, sizeof(n->current_room), "Lobby: General");
    snprintf(n->rev, sizeof(n->rev), "init_0");
    n->http = HttpClient_Create();
    n->json = JsonCodec_Create("dc2cjson.dll");

    n->Login                = node_login;
    n->Logout               = node_logout;
    n->Sync                 = node_sync;
    n->SendChat             = node_send_chat;
    n->SendWhisper          = node_send_whisper;
    n->UploadAndRecordFile  = node_upload_file;
    n->PublishTrade         = node_publish_trade;
    n->ReplyTrade           = node_reply_trade;
    n->DownloadTrade        = node_download_trade;
    n->IsDuplicateEntry     = node_is_duplicate_entry;
    n->WipeUsernameReminder = node_wipe_username_reminder;
    n->Destroy              = node_destroy;
    return n;
}
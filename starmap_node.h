#ifndef STARMAP_NODE_H
#define STARMAP_NODE_H

#include <stddef.h>
#include "http_client.h"
#include "json_codec.h"

#define SM_MAX_ITEMS 48
#define SM_STR_LEN   384

typedef struct StarMapNode StarMapNode;

struct StarMapNode {
    char alias[64];
    int  is_logged_in;
    char current_room[64];
    char deploy_id[128];
    char rev[64];

    char remote_users[SM_MAX_ITEMS][64];
    int  remote_user_count;

    char other_users[SM_MAX_ITEMS][64];
    int  other_user_count;

    char chats[SM_MAX_ITEMS][SM_STR_LEN];
    int  chat_count;

    char whispers[SM_MAX_ITEMS][SM_STR_LEN];
    int  whisper_count;

    char trades[SM_MAX_ITEMS][SM_STR_LEN];
    int  trade_count;

    char replies[SM_MAX_ITEMS][SM_STR_LEN];
    int  reply_count;

    char uploads[SM_MAX_ITEMS][SM_STR_LEN];
    int  upload_count;

    HttpClient* http;
    JsonCodec*  json;

    int  (*Login)(StarMapNode* self, const char* alias, char* log_out, size_t log_sz);
    int  (*Logout)(StarMapNode* self);
    int  (*Sync)(StarMapNode* self, char* log_out, size_t log_sz);
    int  (*SendChat)(StarMapNode* self, const char* text, char* log_out, size_t log_sz);
    int  (*SendWhisper)(StarMapNode* self, const char* target_user, const char* text, char* log_out, size_t log_sz);
    int  (*UploadAndRecordFile)(StarMapNode* self, const char* local_path, char* url_out, size_t url_sz, char* log_out, size_t log_sz);
    int  (*PublishTrade)(StarMapNode* self, const char* title, const char* raw_body, const char* attach_url, char* log_out, size_t log_sz);
    int  (*ReplyTrade)(StarMapNode* self, int trade_index, const char* reply_text, char* log_out, size_t log_sz);
    int  (*DownloadTrade)(StarMapNode* self, int trade_index, const char* save_dir, char* log_out, size_t log_sz);
    int  (*IsDuplicateEntry)(const StarMapNode* self, const char* candidate);
    int  (*WipeUsernameReminder)(StarMapNode* self, char* reminder_out, size_t reminder_sz);
    void (*Destroy)(StarMapNode* self);
};

StarMapNode* StarMapNode_Create(const char* deploy_id);

#endif /* STARMAP_NODE_H */
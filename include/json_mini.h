#ifndef JSON_MINI_H
#define JSON_MINI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Minimal, bounds-checked, zero-heap JSON builder & extractor for MCP stdio */

typedef struct {
    char  *buf;
    size_t cap;
    size_t len;
    bool   overflow;
} JsonBuf;

void json_buf_init(JsonBuf *jb, char *buf, size_t cap);
void json_buf_raw(JsonBuf *jb, const char *raw);
void json_buf_char(JsonBuf *jb, char ch);
void json_buf_str(JsonBuf *jb, const char *s);
void json_buf_i64(JsonBuf *jb, int64_t v);
void json_buf_u64(JsonBuf *jb, uint64_t v);
void json_buf_bool(JsonBuf *jb, bool v);
void json_buf_fmt(JsonBuf *jb, const char *fmt, ...);

/* Find top-level key inside a JSON object string (returns pointer to value start) */
const char *json_find_key(const char *obj, const char *key);

/* Extract string value (handles JSON escapes) into out. Returns true if found string */
bool json_get_string(const char *obj, const char *key, char *out, size_t out_cap);

/* Extract raw JSON substring (object, array, primitive) for a key into out */
bool json_get_raw(const char *obj, const char *key, char *out, size_t out_cap);

/* Extract signed 64-bit integer for a key */
bool json_get_i64(const char *obj, const char *key, int64_t *out);

/* Extract boolean for a key */
bool json_get_bool(const char *obj, const char *key, bool *out);

/* Extract JSON-RPC id token verbatim (number, quoted string, or null) */
bool json_get_id_raw(const char *obj, char *out, size_t out_cap);

#endif /* JSON_MINI_H */

#include "json_mini.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void json_buf_init(JsonBuf *jb, char *buf, size_t cap) {
    jb->buf = buf;
    jb->cap = cap;
    jb->len = 0;
    jb->overflow = (buf == NULL || cap == 0);
    if (!jb->overflow) {
        jb->buf[0] = '\0';
    }
}

void json_buf_char(JsonBuf *jb, char ch) {
    if (jb->overflow || jb->len + 2U > jb->cap) {
        jb->overflow = true;
        return;
    }
    jb->buf[jb->len++] = ch;
    jb->buf[jb->len] = '\0';
}

void json_buf_raw(JsonBuf *jb, const char *raw) {
    if (jb->overflow || raw == NULL) {
        return;
    }
    size_t n = strlen(raw);
    if (jb->len + n + 1U > jb->cap) {
        jb->overflow = true;
        return;
    }
    memcpy(jb->buf + jb->len, raw, n);
    jb->len += n;
    jb->buf[jb->len] = '\0';
}

void json_buf_str(JsonBuf *jb, const char *s) {
    json_buf_char(jb, '"');
    if (s != NULL) {
        for (const unsigned char *p = (const unsigned char *)s; *p != 0; p++) {
            switch (*p) {
                case '"':  json_buf_raw(jb, "\\\""); break;
                case '\\': json_buf_raw(jb, "\\\\"); break;
                case '\b': json_buf_raw(jb, "\\b");  break;
                case '\f': json_buf_raw(jb, "\\f");  break;
                case '\n': json_buf_raw(jb, "\\n");  break;
                case '\r': json_buf_raw(jb, "\\r");  break;
                case '\t': json_buf_raw(jb, "\\t");  break;
                default:
                    if (*p < 0x20U) {
                        json_buf_fmt(jb, "\\u%04x", (unsigned)*p);
                    } else {
                        json_buf_char(jb, (char)*p);
                    }
                    break;
            }
        }
    }
    json_buf_char(jb, '"');
}

void json_buf_i64(JsonBuf *jb, int64_t v) {
    json_buf_fmt(jb, "%lld", (long long)v);
}

void json_buf_u64(JsonBuf *jb, uint64_t v) {
    json_buf_fmt(jb, "%llu", (unsigned long long)v);
}

void json_buf_bool(JsonBuf *jb, bool v) {
    json_buf_raw(jb, v ? "true" : "false");
}

void json_buf_fmt(JsonBuf *jb, const char *fmt, ...) {
    if (jb->overflow) {
        return;
    }
    size_t avail = jb->cap - jb->len;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(jb->buf + jb->len, avail, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= avail) {
        jb->overflow = true;
        return;
    }
    jb->len += (size_t)n;
}

/* ---------- Minimal JSON reader ---------- */

static const char *skip_ws(const char *p) {
    while (p != NULL && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) {
        p++;
    }
    return p;
}

static const char *skip_string(const char *p) {
    if (*p != '"') {
        return NULL;
    }
    p++;
    while (*p != '\0') {
        if (*p == '\\') {
            p++;
            if (*p == '\0') {
                return NULL;
            }
            p++;
            continue;
        }
        if (*p == '"') {
            return p + 1;
        }
        p++;
    }
    return NULL;
}

static const char *skip_value(const char *p) {
    p = skip_ws(p);
    if (p == NULL || *p == '\0') {
        return NULL;
    }
    if (*p == '"') {
        return skip_string(p);
    }
    if (*p == '{' || *p == '[') {
        char open = *p;
        char close = (open == '{') ? '}' : ']';
        int depth = 1;
        p++;
        while (*p != '\0' && depth > 0) {
            if (*p == '"') {
                p = skip_string(p);
                if (p == NULL) return NULL;
                continue;
            }
            if (*p == open) depth++;
            else if (*p == close) depth--;
            p++;
        }
        return (depth == 0) ? p : NULL;
    }
    while (*p != '\0' && *p != ',' && *p != '}' && *p != ']' &&
           !isspace((unsigned char)*p)) {
        p++;
    }
    return p;
}

static bool decode_json_string(const char *start, char *out, size_t out_cap) {
    if (start == NULL || *start != '"') {
        return false;
    }
    const char *p = start + 1;
    size_t i = 0;
    while (*p != '\0' && *p != '"') {
        char ch;
        if (*p == '\\') {
            p++;
            switch (*p) {
                case '"':  ch = '"';  break;
                case '\\': ch = '\\'; break;
                case '/':  ch = '/';  break;
                case 'b':  ch = '\b'; break;
                case 'f':  ch = '\f'; break;
                case 'n':  ch = '\n'; break;
                case 'r':  ch = '\r'; break;
                case 't':  ch = '\t'; break;
                case 'u': {
                    if (isxdigit((unsigned char)p[1]) && isxdigit((unsigned char)p[2]) &&
                        isxdigit((unsigned char)p[3]) && isxdigit((unsigned char)p[4])) {
                        char hex[5] = { p[1], p[2], p[3], p[4], '\0' };
                        unsigned long cp = strtoul(hex, NULL, 16);
                        p += 4;
                        ch = (cp < 0x80UL) ? (char)cp : '?';
                    } else {
                        return false;
                    }
                    break;
                }
                default:
                    return false;
            }
        } else {
            ch = *p;
        }
        if (out != NULL && out_cap > 1U && i < out_cap - 1U) {
            out[i++] = ch;
        }
        p++;
    }
    if (*p != '"') {
        return false;
    }
    if (out != NULL && out_cap > 0) {
        out[i] = '\0';
    }
    return true;
}

const char *json_find_key(const char *obj, const char *key) {
    if (obj == NULL || key == NULL) {
        return NULL;
    }
    const char *p = skip_ws(obj);
    if (*p != '{') {
        return NULL;
    }
    p++;
    char kbuf[128];
    for (;;) {
        p = skip_ws(p);
        if (*p == '}' || *p == '\0') {
            return NULL;
        }
        if (*p == ',') {
            p++;
            continue;
        }
        if (*p != '"') {
            return NULL;
        }
        const char *after_key = skip_string(p);
        if (after_key == NULL) {
            return NULL;
        }
        if (!decode_json_string(p, kbuf, sizeof(kbuf))) {
            return NULL;
        }
        p = skip_ws(after_key);
        if (*p != ':') {
            return NULL;
        }
        p = skip_ws(p + 1);
        if (strcmp(kbuf, key) == 0) {
            return p;
        }
        p = skip_value(p);
        if (p == NULL) {
            return NULL;
        }
    }
}

bool json_get_string(const char *obj, const char *key, char *out, size_t out_cap) {
    const char *v = json_find_key(obj, key);
    if (v == NULL || *v != '"') {
        return false;
    }
    return decode_json_string(v, out, out_cap);
}

bool json_get_raw(const char *obj, const char *key, char *out, size_t out_cap) {
    const char *v = json_find_key(obj, key);
    if (v == NULL) {
        return false;
    }
    const char *end = skip_value(v);
    if (end == NULL || end <= v) {
        return false;
    }
    size_t n = (size_t)(end - v);
    if (out == NULL || n + 1U > out_cap) {
        return false;
    }
    memcpy(out, v, n);
    out[n] = '\0';
    return true;
}

bool json_get_i64(const char *obj, const char *key, int64_t *out) {
    const char *v = json_find_key(obj, key);
    if (v == NULL || out == NULL) {
        return false;
    }
    if (*v != '-' && !isdigit((unsigned char)*v)) {
        return false;
    }
    char *end = NULL;
    long long val = strtoll(v, &end, 10);
    if (end == v) {
        return false;
    }
    *out = (int64_t)val;
    return true;
}

bool json_get_bool(const char *obj, const char *key, bool *out) {
    const char *v = json_find_key(obj, key);
    if (v == NULL || out == NULL) {
        return false;
    }
    if (strncmp(v, "true", 4) == 0) {
        *out = true;
        return true;
    }
    if (strncmp(v, "false", 5) == 0) {
        *out = false;
        return true;
    }
    return false;
}

bool json_get_id_raw(const char *obj, char *out, size_t out_cap) {
    return json_get_raw(obj, "id", out, out_cap);
}

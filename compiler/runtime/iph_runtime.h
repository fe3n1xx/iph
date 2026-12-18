#ifndef IPH_RUNTIME_H
#define IPH_RUNTIME_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <time.h>

#ifdef _WIN32
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #include <windows.h>
    #pragma comment(lib, "ws2_32.lib")
    typedef SOCKET iph_sock_t;
    #define IPH_INVALID_SOCK INVALID_SOCKET
    #define iph_close_sock closesocket
#else
    #include <unistd.h>
    #include <arpa/inet.h>
    #include <netdb.h>
    #include <sys/socket.h>
    typedef int iph_sock_t;
    #define IPH_INVALID_SOCK (-1)
    #define iph_close_sock close
#endif

typedef enum {
    IPH_RT_NULL = 0,
    IPH_RT_INT,
    IPH_RT_FLOAT,
    IPH_RT_STRING,
    IPH_RT_BOOL,
    IPH_RT_FILEPATH,
    IPH_RT_CUSTOM,
    IPH_RT_ARRAY
} iph_rt_type_t;

typedef struct iph_var_t {
    char* name;
    iph_rt_type_t type;
    union {
        int64_t i;
        double f;
        char* s;
        int b;
        void* custom;
    } val;
    void* ptr;
    uintptr_t address;

    // Used for both 1-indexed Arrays and .addVariableArray()
    struct iph_var_t* children;
    int child_count;
} iph_var_t;

static inline char* iph_strdup(const char* s) {
    if (!s) return NULL;
    size_t len = strlen(s) + 1;
    char* copy = (char*)malloc(len);
    if (copy) memcpy(copy, s, len);
    return copy;
}

// ==========================================
// 1. VARIABLE CONSTRUCTORS & METADATA METHODS
// ==========================================

static inline iph_var_t iph_make_null(const char* name) {
    iph_var_t v;
    memset(&v, 0, sizeof(iph_var_t));
    v.name = iph_strdup(name);
    v.type = IPH_RT_NULL;
    return v;
}

static inline iph_var_t iph_make_int(const char* name, int64_t val) {
    iph_var_t v = iph_make_null(name);
    v.type = IPH_RT_INT;
    v.val.i = val;
    return v;
}

static inline iph_var_t iph_make_float(const char* name, double val) {
    iph_var_t v = iph_make_null(name);
    v.type = IPH_RT_FLOAT;
    v.val.f = val;
    return v;
}

static inline iph_var_t iph_make_string(const char* name, const char* val) {
    iph_var_t v = iph_make_null(name);
    v.type = IPH_RT_STRING;
    v.val.s = val ? iph_strdup(val) : iph_strdup("");
    return v;
}

static inline iph_var_t iph_make_bool(const char* name, int val) {
    iph_var_t v = iph_make_null(name);
    v.type = IPH_RT_BOOL;
    v.val.b = val ? 1 : 0;
    return v;
}

static inline iph_var_t iph_make_filepath(const char* name, const char* path) {
    iph_var_t v = iph_make_null(name);
    v.type = IPH_RT_FILEPATH;
    v.val.s = path ? iph_strdup(path) : iph_strdup("");
    return v;
}

static inline iph_var_t iph_make_custom(const char* name, void* data) {
    iph_var_t v = iph_make_null(name);
    v.type = IPH_RT_CUSTOM;
    v.val.custom = data;
    return v;
}

static inline iph_var_t iph_make_array(const char* name) {
    iph_var_t v = iph_make_null(name);
    v.type = IPH_RT_ARRAY;
    return v;
}

static inline void iph_bind_addr(iph_var_t* v) {
    if (!v) return;
    v->ptr = (void*)v;
    v->address = (uintptr_t)v;
}

static inline void iph_delete_var(iph_var_t* v) {
    if (!v) return;
    if (v->name) {
        free(v->name);
        v->name = NULL;
    }
    if ((v->type == IPH_RT_STRING || v->type == IPH_RT_FILEPATH) && v->val.s) {
        free(v->val.s);
        v->val.s = NULL;
    }
    if (v->type == IPH_RT_CUSTOM && v->val.custom) {
        free(v->val.custom);
        v->val.custom = NULL;
    }
    for (int i = 0; i < v->child_count; i++) {
        iph_delete_var(&v->children[i]);
    }
    if (v->children) {
        free(v->children);
        v->children = NULL;
    }
    v->child_count = 0;
    v->type = IPH_RT_NULL;
    v->val.i = 0;
}

// Lookup a custom ABV sub-variable by name (returns writable pointer)
static inline iph_var_t* iph_get_child(iph_var_t* v, const char* sub_name) {
    if (!v || !sub_name) return NULL;
    for (int i = 0; i < v->child_count; i++) {
        if (v->children[i].name && strcmp(v->children[i].name, sub_name) == 0) {
            return &v->children[i];
        }
    }
    fprintf(stderr, "Runtime Error: ABV property '%s' does not exist on variable '%s'.\n",
            sub_name, v->name ? v->name : "<unnamed>");
    exit(1);
}

static inline void iph_add_var_array(iph_var_t* v, const char* sub_name, iph_rt_type_t sub_type) {
    if (!v) return;
    v->children = (iph_var_t*)realloc(v->children, sizeof(iph_var_t) * (size_t)(v->child_count + 1));
    iph_var_t child = iph_make_null(sub_name);
    child.type = sub_type;
    if (sub_type == IPH_RT_STRING || sub_type == IPH_RT_FILEPATH) {
        child.val.s = iph_strdup("");
    }
    v->children[v->child_count] = child;
    iph_bind_addr(&v->children[v->child_count]);
    v->child_count++;
}

// ==========================================
// 2. 1-INDEXED MULTI-DIMENSIONAL ARRAYS
// ==========================================

// Returns a pointer to element at 1-based `index`, auto-expanding if needed
static inline iph_var_t* iph_array_slot(iph_var_t* arr, int64_t index) {
    if (!arr) return NULL;
    if (index < 1) {
        fprintf(stderr, "Runtime Error: Array index %lld out of bounds (IPH arrays start at 1).\n", (long long)index);
        exit(1);
    }
    if (arr->type != IPH_RT_ARRAY) {
        arr->type = IPH_RT_ARRAY;
    }
    int idx0 = (int)(index - 1);
    if (idx0 >= arr->child_count) {
        int old_count = arr->child_count;
        int new_count = idx0 + 1;
        arr->children = (iph_var_t*)realloc(arr->children, sizeof(iph_var_t) * (size_t)new_count);
        for (int i = old_count; i < new_count; i++) {
            arr->children[i] = iph_make_null(NULL);
            iph_bind_addr(&arr->children[i]);
        }
        arr->child_count = new_count;
    }
    return &arr->children[idx0];
}

static inline iph_var_t iph_array_get(iph_var_t* arr, int64_t index) {
    iph_var_t* slot = iph_array_slot(arr, index);
    return slot ? *slot : iph_make_null(NULL);
}

// ==========================================
// 3. TYPE CONVERSIONS, CONCATENATION & EQUALITY
// ==========================================

static inline iph_var_t iph_to_str(iph_var_t v) {
    char buf[128];
    switch (v.type) {
        case IPH_RT_STRING:
        case IPH_RT_FILEPATH:
            return iph_make_string(NULL, v.val.s ? v.val.s : "");
        case IPH_RT_INT:
            snprintf(buf, sizeof(buf), "%lld", (long long)v.val.i);
            return iph_make_string(NULL, buf);
        case IPH_RT_FLOAT:
            snprintf(buf, sizeof(buf), "%g", v.val.f);
            return iph_make_string(NULL, buf);
        case IPH_RT_BOOL:
            return iph_make_string(NULL, v.val.b ? "True" : "False");
        default:
            return iph_make_string(NULL, "NULL");
    }
}

static inline iph_var_t iph_to_int(iph_var_t v) {
    switch (v.type) {
        case IPH_RT_INT:    return iph_make_int(NULL, v.val.i);
        case IPH_RT_FLOAT:  return iph_make_int(NULL, (int64_t)v.val.f);
        case IPH_RT_BOOL:   return iph_make_int(NULL, v.val.b ? 1 : 0);
        case IPH_RT_STRING: return iph_make_int(NULL, v.val.s ? strtoll(v.val.s, NULL, 10) : 0);
        default:            return iph_make_int(NULL, 0);
    }
}

static inline iph_var_t iph_to_flt(iph_var_t v) {
    switch (v.type) {
        case IPH_RT_FLOAT:  return iph_make_float(NULL, v.val.f);
        case IPH_RT_INT:    return iph_make_float(NULL, (double)v.val.i);
        case IPH_RT_BOOL:   return iph_make_float(NULL, v.val.b ? 1.0 : 0.0);
        case IPH_RT_STRING: return iph_make_float(NULL, v.val.s ? strtod(v.val.s, NULL) : 0.0);
        default:            return iph_make_float(NULL, 0.0);
    }
}

static inline iph_var_t iph_to_fp(iph_var_t v) {
    if ((v.type == IPH_RT_STRING || v.type == IPH_RT_FILEPATH) && v.val.s) {
        return iph_make_filepath(NULL, v.val.s);
    }
    return iph_make_filepath(NULL, "");
}

static inline iph_var_t iph_to_bool(iph_var_t v) {
    switch (v.type) {
        case IPH_RT_BOOL:   return iph_make_bool(NULL, v.val.b);
        case IPH_RT_INT:    return iph_make_bool(NULL, v.val.i != 0);
        case IPH_RT_FLOAT:  return iph_make_bool(NULL, v.val.f != 0.0);
        case IPH_RT_STRING:
            return iph_make_bool(NULL, v.val.s && strcmp(v.val.s, "True") == 0);
        default:
            return iph_make_bool(NULL, 0);
    }
}

// Supports both String + Concatenation and Numeric Addition
static inline iph_var_t iph_add(iph_var_t a, iph_var_t b) {
    if (a.type == IPH_RT_STRING || b.type == IPH_RT_STRING) {
        iph_var_t sa = iph_to_str(a);
        iph_var_t sb = iph_to_str(b);
        const char* s1 = sa.val.s ? sa.val.s : "";
        const char* s2 = sb.val.s ? sb.val.s : "";
        size_t len = strlen(s1) + strlen(s2) + 1;
        char* combined = (char*)malloc(len);
        if (combined) {
            strcpy(combined, s1);
            strcat(combined, s2);
        }
        iph_var_t res = iph_make_string(NULL, combined ? combined : "");
        free(combined);
        iph_delete_var(&sa);
        iph_delete_var(&sb);
        return res;
    }
    if (a.type == IPH_RT_FLOAT || b.type == IPH_RT_FLOAT) {
        return iph_make_float(NULL, iph_to_flt(a).val.f + iph_to_flt(b).val.f);
    }
    return iph_make_int(NULL, iph_to_int(a).val.i + iph_to_int(b).val.i);
}

// Supports both String Equality and Numeric/Null Equality
static inline int iph_eq(iph_var_t a, iph_var_t b) {
    if (a.type == IPH_RT_NULL || b.type == IPH_RT_NULL) {
        return a.type == b.type;
    }
    if (a.type == IPH_RT_STRING || b.type == IPH_RT_STRING ||
        a.type == IPH_RT_FILEPATH || b.type == IPH_RT_FILEPATH) {
        const char* s1 = a.val.s ? a.val.s : "";
        const char* s2 = b.val.s ? b.val.s : "";
        return strcmp(s1, s2) == 0;
    }
    return iph_to_flt(a).val.f == iph_to_flt(b).val.f;
}

// ==========================================
// 4. FILE I/O METHODS (.openf, .writef, .appendf, .deletef)
// ==========================================

static inline iph_var_t iph_openf(iph_var_t fp) {
    if ((fp.type != IPH_RT_FILEPATH && fp.type != IPH_RT_STRING) || !fp.val.s) {
        return iph_make_null(NULL);
    }
    FILE* f = fopen(fp.val.s, "rb");
    if (!f) return iph_make_null(NULL);

    fseek(f, 0L, SEEK_END);
    long sz = ftell(f);
    rewind(f);

    if (sz < 0) {
        fclose(f);
        return iph_make_null(NULL);
    }
    char* buf = (char*)malloc((size_t)sz + 1);
    if (!buf) {
        fclose(f);
        return iph_make_null(NULL);
    }
    size_t read_bytes = fread(buf, 1, (size_t)sz, f);
    buf[read_bytes] = '\0';
    fclose(f);

    iph_var_t res = iph_make_string(NULL, buf);
    free(buf);
    return res;
}
static inline void iph_writef(iph_var_t fp, iph_var_t content) {
    if ((fp.type != IPH_RT_FILEPATH && fp.type != IPH_RT_STRING) || !fp.val.s) return;
    iph_var_t str_val = iph_to_str(content);
    FILE* f = fopen(fp.val.s, "wb");
    if (f) {
        if (str_val.val.s) fputs(str_val.val.s, f);
        fclose(f);
    }
    iph_delete_var(&str_val);
}

static inline void iph_appendf(iph_var_t fp, iph_var_t content) {
    if ((fp.type != IPH_RT_FILEPATH && fp.type != IPH_RT_STRING) || !fp.val.s) return;
    iph_var_t str_val = iph_to_str(content);
    FILE* f = fopen(fp.val.s, "ab");
    if (f) {
        if (str_val.val.s) fputs(str_val.val.s, f);
        fclose(f);
    }
    iph_delete_var(&str_val);
}

static inline void iph_deletef(iph_var_t fp) {
    if ((fp.type != IPH_RT_FILEPATH && fp.type != IPH_RT_STRING) || !fp.val.s) return;
    remove(fp.val.s);
}

// ==========================================
// 5. BUILT-IN I/O & EXTENSION SUBPROCESSES
// ==========================================

static inline void iph_out(iph_var_t v) {
    switch (v.type) {
        case IPH_RT_INT:
            printf("%lld", (long long)v.val.i);
            break;
        case IPH_RT_FLOAT:
            printf("%g", v.val.f);
            break;
        case IPH_RT_STRING:
        case IPH_RT_FILEPATH:
            if (v.val.s) printf("%s", v.val.s);
            break;
        case IPH_RT_BOOL:
            printf("%s", v.val.b ? "<<True>>" : "<<False>>");
            break;
        case IPH_RT_NULL:
            printf("NULL");
            break;
        case IPH_RT_CUSTOM:
            printf("<custom@%p>", v.val.custom);
            break;
        case IPH_RT_ARRAY:
            printf("[");
            for (int i = 0; i < v.child_count; i++) {
                if (i > 0) printf(", ");
                iph_out(v.children[i]);
            }
            printf("]");
            break;
    }
    fflush(stdout);
}

static inline iph_var_t iph_in(iph_var_t prompt) {
    if (prompt.type != IPH_RT_NULL) {
        iph_out(prompt);
    }

    char buf[1024];
    if (fgets(buf, sizeof(buf), stdin) != NULL) {
        size_t len = strlen(buf);
        if (len > 0 && buf[len - 1] == '\n') {
            buf[len - 1] = '\0';
        }
        return iph_make_string(NULL, buf);
    }

    return iph_make_string(NULL, "");
}

static inline int iph_rs(const char* ext_executable) {
    if (!ext_executable) return -1;
#ifdef _WIN32
    if (strncmp(ext_executable, "./", 2) == 0) {
        ext_executable += 2;
    }
#endif
    return system(ext_executable);
}

// ==========================================
// 6. CRYPTOKIT & JSON HELPERS
// ==========================================

static inline iph_var_t iph_sha256(iph_var_t input) {
    iph_var_t s = iph_to_str(input);
    const uint8_t* data = (const uint8_t*)(s.val.s ? s.val.s : "");
    size_t len = strlen((const char*)data);

    static const uint32_t k[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
        0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
        0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
        0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
        0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
    };

    uint32_t state[8] = {
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
    };

    size_t padded_len = ((len + 8) / 64 + 1) * 64;
    uint8_t* msg = (uint8_t*)calloc(padded_len, 1);
    memcpy(msg, data, len);
    msg[len] = 0x80;
    uint64_t bit_len = (uint64_t)len * 8;
    for (int i = 0; i < 8; i++) {
        msg[padded_len - 1 - i] = (uint8_t)(bit_len >> (i * 8));
    }

    #define ROR32(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
    for (size_t chunk = 0; chunk < padded_len; chunk += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; i++) {
            w[i] = ((uint32_t)msg[chunk + i * 4] << 24) |
                   ((uint32_t)msg[chunk + i * 4 + 1] << 16) |
                   ((uint32_t)msg[chunk + i * 4 + 2] << 8) |
                   ((uint32_t)msg[chunk + i * 4 + 3]);
        }
        for (int i = 16; i < 64; i++) {
            uint32_t s0 = ROR32(w[i - 15], 7) ^ ROR32(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = ROR32(w[i - 2], 17) ^ ROR32(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
        uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
        for (int i = 0; i < 64; i++) {
            uint32_t S1 = ROR32(e, 6) ^ ROR32(e, 11) ^ ROR32(e, 25);
            uint32_t ch = (e & f) ^ ((~e) & g);
            uint32_t temp1 = h + S1 + ch + k[i] + w[i];
            uint32_t S0 = ROR32(a, 2) ^ ROR32(a, 13) ^ ROR32(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t temp2 = S0 + maj;
            h = g; g = f; f = e; e = d + temp1;
            d = c; c = b; b = a; a = temp1 + temp2;
        }
        state[0] += a; state[1] += b; state[2] += c; state[3] += d;
        state[4] += e; state[5] += f; state[6] += g; state[7] += h;
    }
    #undef ROR32

    free(msg);
    iph_delete_var(&s);

    char hex[65];
    for (int i = 0; i < 8; i++) {
        snprintf(hex + i * 8, 9, "%08x", state[i]);
    }
    hex[64] = '\0';
    return iph_make_string(NULL, hex);
}

static inline iph_var_t iph_encrypt(iph_var_t text, iph_var_t key) {
    iph_var_t pt = iph_to_str(text);
    iph_var_t kh = iph_sha256(key);
    const char* p = pt.val.s ? pt.val.s : "";
    const char* kstr = kh.val.s;
    size_t len = strlen(p);

    char* out = (char*)malloc(len * 2 + 1);
    for (size_t i = 0; i < len; i++) {
        uint8_t kb = (uint8_t)((kstr[(i * 2) % 64] << 4) ^ kstr[(i * 2 + 1) % 64]);
        snprintf(out + i * 2, 3, "%02x", (uint8_t)(p[i] ^ kb));
    }
    out[len * 2] = '\0';

    iph_var_t res = iph_make_string(NULL, out);
    free(out);
    iph_delete_var(&pt);
    iph_delete_var(&kh);
    return res;
}

static inline iph_var_t iph_decrypt(iph_var_t cipher_hex, iph_var_t key) {
    iph_var_t ct = iph_to_str(cipher_hex);
    iph_var_t kh = iph_sha256(key);
    const char* h = ct.val.s ? ct.val.s : "";
    const char* kstr = kh.val.s;
    size_t len = strlen(h) / 2;

    char* out = (char*)malloc(len + 1);
    for (size_t i = 0; i < len; i++) {
        char byte_hex[3] = { h[i * 2], h[i * 2 + 1], '\0' };
        uint8_t cb = (uint8_t)strtol(byte_hex, NULL, 16);
        uint8_t kb = (uint8_t)((kstr[(i * 2) % 64] << 4) ^ kstr[(i * 2 + 1) % 64]);
        out[i] = (char)(cb ^ kb);
    }
    out[len] = '\0';

    iph_var_t res = iph_make_string(NULL, out);
    free(out);
    iph_delete_var(&ct);
    iph_delete_var(&kh);
    return res;
}
static inline iph_var_t iph_json_get(iph_var_t json_var, iph_var_t key_var) {
    iph_var_t js = iph_to_str(json_var);
    iph_var_t ks = iph_to_str(key_var);
    const char* j = js.val.s ? js.val.s : "";
    const char* k = ks.val.s ? ks.val.s : "";

    char pattern[256];
    snprintf(pattern, sizeof(pattern), "\"%s\"", k);
    const char* pos = strstr(j, pattern);
    if (!pos) {
        iph_delete_var(&js);
        iph_delete_var(&ks);
        return iph_make_null(NULL);
    }

    pos += strlen(pattern);
    while (*pos == ' ' || *pos == '\t' || *pos == '\n' || *pos == '\r' || *pos == ':') pos++;

    iph_var_t res = iph_make_null(NULL);
    if (*pos == '"') {
        pos++;
        const char* end = strchr(pos, '"');
        if (end) {
            size_t vlen = (size_t)(end - pos);
            char* val = (char*)malloc(vlen + 1);
            memcpy(val, pos, vlen);
            val[vlen] = '\0';
            res = iph_make_string(NULL, val);
            free(val);
        }
    } else {
        const char* end = pos;
        while (*end && *end != ',' && *end != '}' && *end != ' ' && *end != '\n' && *end != '\r') end++;
        size_t vlen = (size_t)(end - pos);
        char* val = (char*)malloc(vlen + 1);
        memcpy(val, pos, vlen);
        val[vlen] = '\0';
        if (strcmp(val, "true") == 0) res = iph_make_bool(NULL, 1);
        else if (strcmp(val, "false") == 0) res = iph_make_bool(NULL, 0);
        else if (strcmp(val, "null") == 0) res = iph_make_null(NULL);
        else if (strchr(val, '.')) res = iph_make_float(NULL, strtod(val, NULL));
        else res = iph_make_int(NULL, strtoll(val, NULL, 10));
        free(val);
    }

    iph_delete_var(&js);
    iph_delete_var(&ks);
    return res;
}

static inline iph_var_t iph_json_remove(iph_var_t json_var, iph_var_t key_var) {
    iph_var_t js = iph_to_str(json_var);
    iph_var_t ks = iph_to_str(key_var);
    const char* j = js.val.s ? js.val.s : "{}";
    const char* k = ks.val.s ? ks.val.s : "";

    char pattern[256];
    snprintf(pattern, sizeof(pattern), "\"%s\"", k);
    const char* key_pos = strstr(j, pattern);
    if (!key_pos) {
        iph_delete_var(&ks);
        return js;
    }

    const char* start = key_pos;
    while (start > j && (*(start - 1) == ' ' || *(start - 1) == '\n' || *(start - 1) == '\r' || *(start - 1) == '\t')) start--;
    int had_leading_comma = 0;
    if (start > j && *(start - 1) == ',') {
        start--;
        had_leading_comma = 1;
    }

    const char* val_end = key_pos + strlen(pattern);
    while (*val_end && *val_end != ':') val_end++;
    if (*val_end == ':') val_end++;
    while (*val_end == ' ' || *val_end == '\t' || *val_end == '\n' || *val_end == '\r') val_end++;

    if (*val_end == '"') {
        val_end++;
        while (*val_end && *val_end != '"') {
            if (*val_end == '\\' && *(val_end + 1)) val_end++;
            val_end++;
        }
        if (*val_end == '"') val_end++;
    } else {
        while (*val_end && *val_end != ',' && *val_end != '}') val_end++;
    }

    if (!had_leading_comma) {
        while (*val_end == ' ' || *val_end == '\t' || *val_end == '\n' || *val_end == '\r') val_end++;
        if (*val_end == ',') val_end++;
    }

    size_t prefix_len = (size_t)(start - j);
    size_t suffix_len = strlen(val_end);
    char* out = (char*)malloc(prefix_len + suffix_len + 1);
    memcpy(out, j, prefix_len);
    memcpy(out + prefix_len, val_end, suffix_len);
    out[prefix_len + suffix_len] = '\0';

    iph_var_t res = iph_make_string(NULL, out);
    free(out);
    iph_delete_var(&js);
    iph_delete_var(&ks);
    return res;
}

static inline iph_var_t iph_json_add(iph_var_t json_var, iph_var_t key_var, iph_var_t val_var) {
    iph_var_t cleaned = iph_json_remove(json_var, key_var);
    iph_var_t ks = iph_to_str(key_var);
    const char* j = cleaned.val.s ? cleaned.val.s : "{}";
    const char* k = ks.val.s ? ks.val.s : "";

    const char* close_brace = strrchr(j, '}');
    if (!close_brace) {
        iph_delete_var(&cleaned);
        iph_delete_var(&ks);
        return iph_make_string(NULL, "{}");
    }

    int has_items = 0;
    for (const char* p = j + 1; p < close_brace; p++) {
        if (*p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') {
            has_items = 1;
            break;
        }
    }

    char formatted_val[1024];
    if (val_var.type == IPH_RT_STRING || val_var.type == IPH_RT_FILEPATH) {
        snprintf(formatted_val, sizeof(formatted_val), "\"%s\"", val_var.val.s ? val_var.val.s : "");
    } else if (val_var.type == IPH_RT_BOOL) {
        snprintf(formatted_val, sizeof(formatted_val), "%s", val_var.val.b ? "true" : "false");
    } else if (val_var.type == IPH_RT_NULL) {
        snprintf(formatted_val, sizeof(formatted_val), "null");
    } else {
        iph_var_t sv = iph_to_str(val_var);
        snprintf(formatted_val, sizeof(formatted_val), "%s", sv.val.s ? sv.val.s : "0");
        iph_delete_var(&sv);
    }

    size_t prefix_len = (size_t)(close_brace - j);
    size_t extra_len = strlen(k) + strlen(formatted_val) + 16;
    char* out = (char*)malloc(prefix_len + extra_len);
    memcpy(out, j, prefix_len);
    snprintf(out + prefix_len, extra_len, "%s\"%s\": %s}", has_items ? ", " : "", k, formatted_val);

    iph_var_t res = iph_make_string(NULL, out);
    free(out);
    iph_delete_var(&cleaned);
    iph_delete_var(&ks);
    return res;
}
// ==========================================
// 7. TIME, RANDOM & CROSS-PLATFORM NETWORKING
// ==========================================

static inline iph_var_t iph_time_now(void) {
    return iph_make_int(NULL, (int64_t)time(NULL));
}

static inline iph_var_t iph_time_format(void) {
    time_t now = time(NULL);
    struct tm* t = localtime(&now);
    char buf[64];
    if (t) {
        strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", t);
        return iph_make_string(NULL, buf);
    }
    return iph_make_string(NULL, "");
}

static inline void iph_sleep_ms(iph_var_t ms_var) {
    int64_t ms = iph_to_int(ms_var).val.i;
    if (ms <= 0) return;
#ifdef _WIN32
    Sleep((DWORD)ms);
#else
    usleep((useconds_t)(ms * 1000));
#endif
}

static inline void iph_rand_seed(void) {
    static int seeded = 0;
    if (!seeded) {
        srand((unsigned int)time(NULL) ^ (unsigned int)(uintptr_t)&seeded);
        seeded = 1;
    }
}

static inline iph_var_t iph_rand_int(iph_var_t min_v, iph_var_t max_v) {
    iph_rand_seed();
    int64_t lo = iph_to_int(min_v).val.i;
    int64_t hi = iph_to_int(max_v).val.i;
    if (hi < lo) {
        int64_t tmp = lo; lo = hi; hi = tmp;
    }
    int64_t span = hi - lo + 1;
    return iph_make_int(NULL, lo + (rand() % span));
}

static inline iph_var_t iph_rand_float(void) {
    iph_rand_seed();
    return iph_make_float(NULL, (double)rand() / (double)RAND_MAX);
}

static inline void iph_net_init(void) {
#ifdef _WIN32
    static int wsa_started = 0;
    if (!wsa_started) {
        WSADATA wsa;
        WSAStartup(MAKEWORD(2, 2), &wsa);
        wsa_started = 1;
    }
#endif
}

// Start a TCP listening server on `port` -> returns server socket ID
static inline iph_var_t iph_net_listen(iph_var_t port_v) {
    iph_net_init();
    int port = (int)iph_to_int(port_v).val.i;
    iph_sock_t srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv == IPH_INVALID_SOCK) return iph_make_int(NULL, -1);

    int opt = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, (const char*)&opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons((uint16_t)port);

    if (bind(srv, (struct sockaddr*)&addr, sizeof(addr)) < 0 || listen(srv, 16) < 0) {
        iph_close_sock(srv);
        return iph_make_int(NULL, -1);
    }
    return iph_make_int(NULL, (int64_t)srv);
}

// Accept an incoming client connection -> returns client socket ID
static inline iph_var_t iph_net_accept(iph_var_t srv_v) {
    iph_sock_t srv = (iph_sock_t)iph_to_int(srv_v).val.i;
    iph_sock_t cli = accept(srv, NULL, NULL);
    if (cli == IPH_INVALID_SOCK) return iph_make_int(NULL, -1);
    return iph_make_int(NULL, (int64_t)cli);
}

// Connect as a TCP client to host & port -> returns socket ID
static inline iph_var_t iph_net_connect(iph_var_t host_v, iph_var_t port_v) {
    iph_net_init();
    iph_var_t hs = iph_to_str(host_v);
    const char* host = hs.val.s ? hs.val.s : "127.0.0.1";
    int port = (int)iph_to_int(port_v).val.i;

    struct hostent* he = gethostbyname(host);
    if (!he) {
        iph_delete_var(&hs);
        return iph_make_int(NULL, -1);
    }

    iph_sock_t sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock == IPH_INVALID_SOCK) {
        iph_delete_var(&hs);
        return iph_make_int(NULL, -1);
    }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    memcpy(&addr.sin_addr, he->h_addr_list[0], (size_t)he->h_length);
    addr.sin_port = htons((uint16_t)port);

    iph_delete_var(&hs);
    if (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        iph_close_sock(sock);
        return iph_make_int(NULL, -1);
    }
    return iph_make_int(NULL, (int64_t)sock);
}

static inline void iph_net_send(iph_var_t sock_v, iph_var_t msg_v) {
    iph_sock_t sock = (iph_sock_t)iph_to_int(sock_v).val.i;
    iph_var_t ms = iph_to_str(msg_v);
    if (ms.val.s) {
        send(sock, ms.val.s, (int)strlen(ms.val.s), 0);
    }
    iph_delete_var(&ms);
}

static inline iph_var_t iph_net_recv(iph_var_t sock_v) {
    iph_sock_t sock = (iph_sock_t)iph_to_int(sock_v).val.i;
    char buf[4096];
    int n = (int)recv(sock, buf, sizeof(buf) - 1, 0);
    if (n <= 0) return iph_make_string(NULL, "");
    buf[n] = '\0';
    return iph_make_string(NULL, buf);
}

static inline void iph_net_close(iph_var_t sock_v) {
    iph_sock_t sock = (iph_sock_t)iph_to_int(sock_v).val.i;
    if (sock != IPH_INVALID_SOCK) iph_close_sock(sock);
}

// ==========================================
// 8. MANUAL MEMORY MANAGEMENT (MALLOC / REALLOC / FREE)
// ==========================================

static inline iph_var_t iph_mem_alloc(iph_var_t size_v) {
    int64_t bytes = iph_to_int(size_v).val.i;
    if (bytes <= 0) return iph_make_int(NULL, 0);
    void* p = calloc(1, (size_t)bytes);
    return iph_make_int(NULL, (int64_t)(uintptr_t)p);
}

static inline iph_var_t iph_mem_realloc(iph_var_t addr_v, iph_var_t size_v) {
    void* old_p = (void*)(uintptr_t)iph_to_int(addr_v).val.i;
    int64_t bytes = iph_to_int(size_v).val.i;
    if (bytes <= 0) {
        free(old_p);
        return iph_make_int(NULL, 0);
    }
    void* new_p = realloc(old_p, (size_t)bytes);
    return iph_make_int(NULL, (int64_t)(uintptr_t)new_p);
}

static inline void iph_mem_free(iph_var_t addr_v) {
    void* p = (void*)(uintptr_t)iph_to_int(addr_v).val.i;
    if (p) free(p);
}

static inline void iph_mem_write_byte(iph_var_t addr_v, iph_var_t offset_v, iph_var_t val_v) {
    uint8_t* p = (uint8_t*)(uintptr_t)iph_to_int(addr_v).val.i;
    int64_t offset = iph_to_int(offset_v).val.i;
    uint8_t byte_val = (uint8_t)iph_to_int(val_v).val.i;
    if (!p || offset < 1) {
        fprintf(stderr, "Runtime Error: Invalid memory write (null pointer or offset < 1).\n");
        exit(1);
    }
    p[offset - 1] = byte_val;
}

static inline iph_var_t iph_mem_read_byte(iph_var_t addr_v, iph_var_t offset_v) {
    uint8_t* p = (uint8_t*)(uintptr_t)iph_to_int(addr_v).val.i;
    int64_t offset = iph_to_int(offset_v).val.i;
    if (!p || offset < 1) {
        fprintf(stderr, "Runtime Error: Invalid memory read (null pointer or offset < 1).\n");
        exit(1);
    }
    return iph_make_int(NULL, (int64_t)p[offset - 1]);
}

static inline void iph_mem_write_str(iph_var_t addr_v, iph_var_t str_v) {
    char* p = (char*)(uintptr_t)iph_to_int(addr_v).val.i;
    iph_var_t s = iph_to_str(str_v);
    if (p && s.val.s) {
        strcpy(p, s.val.s);
    }
    iph_delete_var(&s);
}

static inline iph_var_t iph_mem_read_str(iph_var_t addr_v) {
    const char* p = (const char*)(uintptr_t)iph_to_int(addr_v).val.i;
    if (!p) return iph_make_null(NULL);
    return iph_make_string(NULL, p);
}

static inline void iph_mem_copy(iph_var_t dst_v, iph_var_t src_v, iph_var_t bytes_v) {
    void* dst = (void*)(uintptr_t)iph_to_int(dst_v).val.i;
    const void* src = (const void*)(uintptr_t)iph_to_int(src_v).val.i;
    int64_t bytes = iph_to_int(bytes_v).val.i;
    if (dst && src && bytes > 0) {
        memcpy(dst, src, (size_t)bytes);
    }
}

#endif

#define _WIN32_WINNT 0x0601
#include <winsock2.h>
#include <ws2tcpip.h>

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "service_core.h"

#define DEFAULT_PORT 8080
#define MAX_HEADER_SIZE 16384
#define MAX_BODY_SIZE 65536

static ServiceStore g_store;

/* ============================================================================
 * Dynamic String Builder for Safe JSON / CSV Serialization
 * ============================================================================ */

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} StrBuf;

static void sb_init(StrBuf *sb, size_t initial_cap) {
    sb->cap = initial_cap > 0 ? initial_cap : 1024;
    sb->data = (char *)malloc(sb->cap);
    sb->len = 0;
    if (sb->data != NULL) {
        sb->data[0] = '\0';
    }
}

static void sb_free(StrBuf *sb) {
    free(sb->data);
    sb->data = NULL;
    sb->len = 0;
    sb->cap = 0;
}

static bool sb_ensure(StrBuf *sb, size_t extra) {
    if (sb->data == NULL) {
        return false;
    }
    if (sb->len + extra + 1 <= sb->cap) {
        return true;
    }
    size_t new_cap = sb->cap;
    while (new_cap < sb->len + extra + 1) {
        new_cap *= 2;
    }
    char *grown = (char *)realloc(sb->data, new_cap);
    if (grown == NULL) {
        return false;
    }
    sb->data = grown;
    sb->cap = new_cap;
    return true;
}

static void sb_append(StrBuf *sb, const char *str) {
    if (str == NULL) {
        return;
    }
    size_t n = strlen(str);
    if (!sb_ensure(sb, n)) {
        return;
    }
    memcpy(sb->data + sb->len, str, n);
    sb->len += n;
    sb->data[sb->len] = '\0';
}

static void sb_append_fmt(StrBuf *sb, const char *fmt, ...) {
    char tmp[1024];
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(tmp, sizeof(tmp), fmt, args);
    va_end(args);
    if (n > 0) {
        if ((size_t)n < sizeof(tmp)) {
            sb_append(sb, tmp);
        } else {
            char *dyn = (char *)malloc((size_t)n + 1);
            if (dyn != NULL) {
                va_start(args, fmt);
                vsnprintf(dyn, (size_t)n + 1, fmt, args);
                va_end(args);
                sb_append(sb, dyn);
                free(dyn);
            }
        }
    }
}

static void sb_append_json_str(StrBuf *sb, const char *s) {
    sb_append(sb, "\"");
    if (s != NULL) {
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            switch (*p) {
                case '\"': sb_append(sb, "\\\""); break;
                case '\\': sb_append(sb, "\\\\"); break;
                case '\b': sb_append(sb, "\\b"); break;
                case '\f': sb_append(sb, "\\f"); break;
                case '\n': sb_append(sb, "\\n"); break;
                case '\r': sb_append(sb, "\\r"); break;
                case '\t': sb_append(sb, "\\t"); break;
                default:
                    if (*p < 0x20) {
                        sb_append_fmt(sb, "\\u%04x", *p);
                    } else {
                        char ch[2] = {(char)*p, '\0'};
                        sb_append(sb, ch);
                    }
                    break;
            }
        }
    }
    sb_append(sb, "\"");
}

static void sb_append_record(StrBuf *sb, const VehicleService *rec) {
    char date_str[16];
    snprintf(date_str, sizeof(date_str), "%02d-%02d-%04d",
             rec->service_date.day, rec->service_date.month, rec->service_date.year);

    int visits = count_vehicle_visits(g_store.items, g_store.count, rec->vehicle_number);
    const char *status_val = (strlen(rec->status) > 0) ? rec->status : "Completed";

    sb_append_fmt(sb, "{\"serviceId\":%d,", rec->service_id);
    sb_append(sb, "\"vehicleNumber\":"); sb_append_json_str(sb, rec->vehicle_number);
    sb_append(sb, ",\"customerName\":"); sb_append_json_str(sb, rec->customer_name);
    sb_append(sb, ",\"customerPhone\":"); sb_append_json_str(sb, rec->customer_phone);
    sb_append(sb, ",\"vehicleModel\":"); sb_append_json_str(sb, rec->vehicle_model);
    sb_append(sb, ",\"serviceType\":"); sb_append_json_str(sb, rec->service_type);
    sb_append(sb, ",\"status\":"); sb_append_json_str(sb, status_val);
    sb_append(sb, ",\"serviceDate\":"); sb_append_json_str(sb, date_str);
    sb_append_fmt(sb, ",\"visitCount\":%d", visits);
    sb_append_fmt(sb, ",\"partsCost\":%.2f", rec->parts_cost);
    sb_append_fmt(sb, ",\"labourCost\":%.2f", rec->labour_cost);
    sb_append_fmt(sb, ",\"totalServiceCost\":%.2f", rec->total_service_cost);
    sb_append(sb, "}");
}

/* ============================================================================
 * HTTP & Parsing Utilities
 * ============================================================================ */

static int strncasecmp_local(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        int ca = tolower((unsigned char)a[i]);
        int cb = tolower((unsigned char)b[i]);
        if (ca != cb) {
            return ca - cb;
        }
        if (ca == '\0') {
            return 0;
        }
    }
    return 0;
}

static const char *find_header_value(const char *headers, const char *name) {
    size_t name_len = strlen(name);
    const char *line = headers;
    while (line != NULL && *line != '\0') {
        const char *next = strstr(line, "\r\n");
        if (strncasecmp_local(line, name, name_len) == 0 && line[name_len] == ':') {
            const char *val = line + name_len + 1;
            while (*val == ' ' || *val == '\t') {
                val++;
            }
            return val;
        }
        if (next == NULL) {
            break;
        }
        line = next + 2;
    }
    return NULL;
}

static void url_decode(const char *src, char *dst, size_t dst_size) {
    size_t i = 0;
    while (*src && i + 1 < dst_size) {
        if (*src == '+') {
            dst[i++] = ' ';
            src++;
        } else if (*src == '%' && isxdigit((unsigned char)src[1]) && isxdigit((unsigned char)src[2])) {
            char hex[3] = {src[1], src[2], '\0'};
            dst[i++] = (char)strtol(hex, NULL, 16);
            src += 3;
        } else {
            dst[i++] = *src++;
        }
    }
    dst[i] = '\0';
}

static bool query_get_param(const char *query, const char *key, char *out, size_t out_size) {
    if (query == NULL || *query == '\0' || out_size == 0) {
        return false;
    }
    size_t key_len = strlen(key);
    const char *p = query;
    while (*p) {
        const char *amp = strchr(p, '&');
        size_t pair_len = amp ? (size_t)(amp - p) : strlen(p);
        const char *eq = (const char *)memchr(p, '=', pair_len);
        if (eq != NULL) {
            size_t klen = (size_t)(eq - p);
            if (klen == key_len && strncmp(p, key, key_len) == 0) {
                size_t vlen = pair_len - klen - 1;
                char *encoded = (char *)malloc(vlen + 1);
                if (encoded == NULL) {
                    return false;
                }
                memcpy(encoded, eq + 1, vlen);
                encoded[vlen] = '\0';
                url_decode(encoded, out, out_size);
                free(encoded);
                return true;
            }
        }
        if (amp == NULL) {
            break;
        }
        p = amp + 1;
    }
    return false;
}

static const char *json_find_value_start(const char *json, const char *key) {
    if (json == NULL || key == NULL) {
        return NULL;
    }
    size_t key_len = strlen(key);
    const char *p = json;
    bool in_string = false;

    while (*p) {
        if (*p == '\"') {
            if (!in_string) {
                const char *start = p + 1;
                if (strncmp(start, key, key_len) == 0 && start[key_len] == '\"') {
                    const char *after = start + key_len + 1;
                    while (*after && isspace((unsigned char)*after)) {
                        after++;
                    }
                    if (*after == ':') {
                        after++;
                        while (*after && isspace((unsigned char)*after)) {
                            after++;
                        }
                        return after;
                    }
                }
                in_string = true;
            } else {
                in_string = false;
            }
        } else if (*p == '\\' && in_string && p[1] != '\0') {
            p++;
        }
        p++;
    }
    return NULL;
}

static bool json_get_string(const char *json, const char *key, char *out, size_t out_size) {
    if (out_size == 0) {
        return false;
    }
    out[0] = '\0';
    const char *val = json_find_value_start(json, key);
    if (val == NULL || *val != '\"') {
        return false;
    }
    val++;
    size_t i = 0;
    while (*val && *val != '\"') {
        char c = *val++;
        if (c == '\\' && *val != '\0') {
            char esc = *val++;
            switch (esc) {
                case '\"': c = '\"'; break;
                case '\\': c = '\\'; break;
                case '/':  c = '/'; break;
                case 'b':  c = '\b'; break;
                case 'f':  c = '\f'; break;
                case 'n':  c = '\n'; break;
                case 'r':  c = '\r'; break;
                case 't':  c = '\t'; break;
                default:   c = esc; break;
            }
        }
        if (i + 1 < out_size) {
            out[i++] = c;
        }
    }
    out[i] = '\0';
    return (*val == '\"');
}

static bool json_get_double(const char *json, const char *key, double *out) {
    const char *val = json_find_value_start(json, key);
    if (val == NULL) {
        return false;
    }
    if (*val == '\"') {
        val++;
    }
    if (*val == '\0' || *val == '\"') {
        return false;
    }
    char *endptr = NULL;
    double parsed = strtod(val, &endptr);
    if (endptr == val || isnan(parsed) || isinf(parsed)) {
        return false;
    }
    while (*endptr && isspace((unsigned char)*endptr)) {
        endptr++;
    }
    if (*endptr != ',' && *endptr != '}' && *endptr != '\"' && *endptr != '\0') {
        return false;
    }
    *out = parsed;
    return true;
}

static bool json_get_int(const char *json, const char *key, int *out) {
    double tmp = 0.0;
    if (!json_get_double(json, key, &tmp)) {
        return false;
    }
    *out = (int)tmp;
    return true;
}

static bool parse_date_string(const char *s, Date *out) {
    if (s == NULL || out == NULL) {
        return false;
    }
    int a = 0, b = 0, c = 0;
    char extra = '\0';
    if (sscanf(s, " %d-%d-%d %c", &a, &b, &c, &extra) == 3 ||
        sscanf(s, " %d/%d/%d %c", &a, &b, &c, &extra) == 3) {
        if (a >= 1000) {
            out->year = a;
            out->month = b;
            out->day = c;
        } else {
            out->day = a;
            out->month = b;
            out->year = c;
        }
        return is_valid_date(*out);
    }
    return false;
}

static int compare_dates_desc(Date a, Date b) {
    int va = a.year * 10000 + a.month * 100 + a.day;
    int vb = b.year * 10000 + b.month * 100 + b.day;
    if (va > vb) return -1;
    if (va < vb) return 1;
    return 0;
}

/* ============================================================================
 * HTTP Response Senders
 * ============================================================================ */

static void send_all(SOCKET sock, const char *buf, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        int chunk = send(sock, buf + sent, (int)(len - sent), 0);
        if (chunk <= 0) {
            break;
        }
        sent += (size_t)chunk;
    }
}

static void send_http_response(SOCKET sock, int status_code, const char *status_text,
                               const char *content_type, const char *body, size_t body_len) {
    char header[512];
    int hlen = snprintf(
        header, sizeof(header),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Cache-Control: no-store\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Access-Control-Allow-Methods: GET, POST, PUT, DELETE, OPTIONS\r\n"
        "Access-Control-Allow-Headers: Content-Type\r\n"
        "Connection: close\r\n"
        "\r\n",
        status_code, status_text, content_type, body_len);
    if (hlen > 0) {
        send_all(sock, header, (size_t)hlen);
    }
    if (body != NULL && body_len > 0) {
        send_all(sock, body, body_len);
    }
}

static void send_json_error(SOCKET sock, int status_code, const char *status_text, const char *message) {
    StrBuf sb;
    sb_init(&sb, 256);
    sb_append(&sb, "{\"ok\":false,\"error\":");
    sb_append_json_str(&sb, message);
    sb_append(&sb, "}");
    send_http_response(sock, status_code, status_text, "application/json; charset=utf-8", sb.data, sb.len);
    sb_free(&sb);
}

static void send_records_payload(SOCKET sock, int status_code, const char *status_text,
                                 const char *message, const VehicleService *records, int count) {
    StrBuf sb;
    sb_init(&sb, 2048);
    sb_append(&sb, "{\"ok\":true");
    if (message != NULL) {
        sb_append(&sb, ",\"message\":");
        sb_append_json_str(&sb, message);
    }
    sb_append_fmt(&sb, ",\"count\":%d,\"capacity\":%d,\"fileName\":", count, g_store.capacity);
    sb_append_json_str(&sb, FILE_NAME);
    sb_append(&sb, ",\"records\":[");
    for (int i = 0; i < count; i++) {
        if (i > 0) sb_append(&sb, ",");
        sb_append_record(&sb, &records[i]);
    }
    sb_append(&sb, "]}");
    send_http_response(sock, status_code, status_text, "application/json; charset=utf-8", sb.data, sb.len);
    sb_free(&sb);
}

static const char *get_mime_type(const char *path) {
    const char *ext = strrchr(path, '.');
    if (ext == NULL) return "application/octet-stream";
    if (strcmp(ext, ".html") == 0) return "text/html; charset=utf-8";
    if (strcmp(ext, ".css") == 0) return "text/css; charset=utf-8";
    if (strcmp(ext, ".js") == 0) return "application/javascript; charset=utf-8";
    if (strcmp(ext, ".svg") == 0) return "image/svg+xml";
    if (strcmp(ext, ".png") == 0) return "image/png";
    if (strcmp(ext, ".json") == 0) return "application/json; charset=utf-8";
    return "application/octet-stream";
}

static void serve_static_file(SOCKET sock, const char *req_path) {
    if (strstr(req_path, "..") != NULL) {
        send_json_error(sock, 403, "Forbidden", "Invalid path.");
        return;
    }

    if (strcmp(req_path, "/favicon.ico") == 0) {
        send_http_response(sock, 204, "No Content", "image/x-icon", "", 0);
        return;
    }

    char fs_path[260];
    if (strcmp(req_path, "/") == 0) {
        snprintf(fs_path, sizeof(fs_path), "web/index.html");
    } else {
        snprintf(fs_path, sizeof(fs_path), "web%s", req_path);
    }

    FILE *fp = fopen(fs_path, "rb");
    if (fp == NULL) {
        const char *not_found = "404 Not Found";
        send_http_response(sock, 404, "Not Found", "text/plain; charset=utf-8", not_found, strlen(not_found));
        return;
    }

    fseek(fp, 0, SEEK_END);
    long fsize = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (fsize < 0) {
        fclose(fp);
        send_json_error(sock, 500, "Internal Server Error", "Failed to read file size.");
        return;
    }

    char *buf = (char *)malloc((size_t)fsize + 1);
    if (buf == NULL) {
        fclose(fp);
        send_json_error(sock, 500, "Internal Server Error", "Memory allocation failed.");
        return;
    }

    size_t read_bytes = fread(buf, 1, (size_t)fsize, fp);
    fclose(fp);

    send_http_response(sock, 200, "OK", get_mime_type(fs_path), buf, read_bytes);
    free(buf);
}

/* ============================================================================
 * REST API Handlers
 * ============================================================================ */

static void handle_register(SOCKET sock, const char *body) {
    if (!store_ensure_capacity(&g_store, g_store.count + 1)) {
        send_json_error(sock, 500, "Internal Server Error", "Failed to expand dynamic record storage.");
        return;
    }

    char vnum[20], cust[STR_LEN], phone[PHONE_LEN] = "", model[STR_LEN], stype[STR_LEN], status[STATUS_LEN] = "In Progress", date_str[32];
    double parts = -1.0, labour = -1.0;

    if (!json_get_string(body, "vehicleNumber", vnum, sizeof(vnum))) {
        send_json_error(sock, 400, "Bad Request", "Vehicle number is required.");
        return;
    }
    trim_str(vnum);
    to_upper_str(vnum);
    if (strlen(vnum) < 3) {
        send_json_error(sock, 400, "Bad Request", "Vehicle number must be at least 3 characters.");
        return;
    }

    if (!json_get_string(body, "customerName", cust, sizeof(cust)) || (trim_str(cust), strlen(cust) == 0)) {
        send_json_error(sock, 400, "Bad Request", "Customer name is required.");
        return;
    }
    if (json_get_string(body, "customerPhone", phone, sizeof(phone))) {
        trim_str(phone);
    }
    if (!json_get_string(body, "vehicleModel", model, sizeof(model)) || (trim_str(model), strlen(model) == 0)) {
        send_json_error(sock, 400, "Bad Request", "Vehicle model is required.");
        return;
    }
    if (!json_get_string(body, "serviceType", stype, sizeof(stype)) || (trim_str(stype), strlen(stype) == 0)) {
        send_json_error(sock, 400, "Bad Request", "Service type is required.");
        return;
    }
    if (json_get_string(body, "status", status, sizeof(status))) {
        trim_str(status);
    }
    if (!is_valid_status(status)) {
        snprintf(status, sizeof(status), "%s", "In Progress");
    }

    if (!json_get_string(body, "serviceDate", date_str, sizeof(date_str))) {
        send_json_error(sock, 400, "Bad Request", "Service date is required (DD-MM-YYYY).");
        return;
    }

    Date sdate;
    if (!parse_date_string(date_str, &sdate)) {
        send_json_error(sock, 400, "Bad Request", "Invalid service date. Use a valid calendar date (Year 2000-2100).");
        return;
    }

    if (!json_get_double(body, "partsCost", &parts) || !is_valid_cost(parts)) {
        send_json_error(sock, 400, "Bad Request", "Invalid parts cost. Must be a non-negative number.");
        return;
    }
    if (!json_get_double(body, "labourCost", &labour) || !is_valid_cost(labour)) {
        send_json_error(sock, 400, "Bad Request", "Invalid labour cost. Must be a non-negative number.");
        return;
    }

    /* Allow repeat visits for regular customers, but block identical same-day same-service duplicates */
    if (has_duplicate_visit(g_store.items, g_store.count, vnum, sdate, stype, 0)) {
        char msg[160];
        snprintf(msg, sizeof(msg),
                 "Duplicate visit: '%s' already has '%s' logged on %02d-%02d-%04d.",
                 vnum, stype, sdate.day, sdate.month, sdate.year);
        send_json_error(sock, 409, "Conflict", msg);
        return;
    }

    int prior_visits = count_vehicle_visits(g_store.items, g_store.count, vnum);

    VehicleService rec;
    memset(&rec, 0, sizeof(rec));
    rec.service_id = g_store.next_id++;
    snprintf(rec.vehicle_number, sizeof(rec.vehicle_number), "%s", vnum);
    snprintf(rec.customer_name, sizeof(rec.customer_name), "%s", cust);
    snprintf(rec.customer_phone, sizeof(rec.customer_phone), "%s", phone);
    snprintf(rec.vehicle_model, sizeof(rec.vehicle_model), "%s", model);
    snprintf(rec.service_type, sizeof(rec.service_type), "%s", stype);
    snprintf(rec.status, sizeof(rec.status), "%s", status);
    rec.service_date = sdate;
    rec.parts_cost = parts;
    rec.labour_cost = labour;
    calculate_total_cost(&rec);

    g_store.items[g_store.count++] = rec;
    if (!save_store_to_file(&g_store, FILE_NAME)) {
        send_json_error(sock, 500, "Internal Server Error", "Failed to save record atomically to disk.");
        return;
    }

    char msg[180];
    if (prior_visits > 0) {
        snprintf(msg, sizeof(msg),
                 "Logged repeat visit #%d for regular vehicle '%s' (Total: INR %.2f).",
                 prior_visits + 1, rec.vehicle_number, rec.total_service_cost);
    } else {
        snprintf(msg, sizeof(msg),
                 "Vehicle '%s' registered (Total: INR %.2f) and saved.",
                 rec.vehicle_number, rec.total_service_cost);
    }

    StrBuf sb;
    sb_init(&sb, 512);
    sb_append(&sb, "{\"ok\":true,\"message\":");
    sb_append_json_str(&sb, msg);
    sb_append(&sb, ",\"record\":");
    sb_append_record(&sb, &rec);
    sb_append_fmt(&sb, ",\"count\":%d}", g_store.count);
    send_http_response(sock, 201, "Created", "application/json; charset=utf-8", sb.data, sb.len);
    sb_free(&sb);
}

static void handle_update(SOCKET sock, const char *body) {
    int service_id = 0;
    char vnum[20] = "", cust[STR_LEN], phone[PHONE_LEN] = "", model[STR_LEN], stype[STR_LEN], status[STATUS_LEN] = "", date_str[32];
    double parts = -1.0, labour = -1.0;

    int idx = -1;
    if (json_get_int(body, "serviceId", &service_id) && service_id > 0) {
        idx = search_by_service_id(g_store.items, g_store.count, service_id);
    } else if (json_get_string(body, "vehicleNumber", vnum, sizeof(vnum))) {
        trim_str(vnum);
        to_upper_str(vnum);
        idx = search_vehicle_index(g_store.items, g_store.count, vnum);
    }

    if (idx == -1) {
        send_json_error(sock, 404, "Not Found", "Service record not found.");
        return;
    }

    if (!json_get_string(body, "vehicleModel", model, sizeof(model)) || (trim_str(model), strlen(model) == 0)) {
        send_json_error(sock, 400, "Bad Request", "Vehicle model is required.");
        return;
    }
    if (!json_get_string(body, "serviceType", stype, sizeof(stype)) || (trim_str(stype), strlen(stype) == 0)) {
        send_json_error(sock, 400, "Bad Request", "Service type is required.");
        return;
    }
    if (!json_get_string(body, "serviceDate", date_str, sizeof(date_str))) {
        send_json_error(sock, 400, "Bad Request", "Service date is required.");
        return;
    }

    Date sdate;
    if (!parse_date_string(date_str, &sdate)) {
        send_json_error(sock, 400, "Bad Request", "Invalid service date. Use a valid calendar date (Year 2000-2100).");
        return;
    }

    if (!json_get_double(body, "partsCost", &parts) || !is_valid_cost(parts)) {
        send_json_error(sock, 400, "Bad Request", "Invalid parts cost. Must be a non-negative number.");
        return;
    }
    if (!json_get_double(body, "labourCost", &labour) || !is_valid_cost(labour)) {
        send_json_error(sock, 400, "Bad Request", "Invalid labour cost. Must be a non-negative number.");
        return;
    }

    if (has_duplicate_visit(g_store.items, g_store.count, g_store.items[idx].vehicle_number, sdate, stype, g_store.items[idx].service_id)) {
        send_json_error(sock, 409, "Conflict", "Another visit with the same vehicle, date, and service type already exists.");
        return;
    }

    if (json_get_string(body, "customerName", cust, sizeof(cust))) {
        trim_str(cust);
        if (strlen(cust) > 0) {
            snprintf(g_store.items[idx].customer_name, sizeof(g_store.items[idx].customer_name), "%s", cust);
        }
    }
    if (json_get_string(body, "customerPhone", phone, sizeof(phone))) {
        trim_str(phone);
        snprintf(g_store.items[idx].customer_phone, sizeof(g_store.items[idx].customer_phone), "%s", phone);
    }
    if (json_get_string(body, "status", status, sizeof(status))) {
        trim_str(status);
        if (is_valid_status(status)) {
            snprintf(g_store.items[idx].status, sizeof(g_store.items[idx].status), "%s", status);
        }
    }

    update_service_record(&g_store.items[idx], model, stype, sdate, parts, labour);
    if (!save_store_to_file(&g_store, FILE_NAME)) {
        send_json_error(sock, 500, "Internal Server Error", "Failed to save updated record to disk.");
        return;
    }

    char msg[160];
    snprintf(msg, sizeof(msg), "Updated #%d (%s) — Total: INR %.2f.",
             g_store.items[idx].service_id, g_store.items[idx].vehicle_number, g_store.items[idx].total_service_cost);

    StrBuf sb;
    sb_init(&sb, 512);
    sb_append(&sb, "{\"ok\":true,\"message\":");
    sb_append_json_str(&sb, msg);
    sb_append(&sb, ",\"record\":");
    sb_append_record(&sb, &g_store.items[idx]);
    sb_append(&sb, "}");
    send_http_response(sock, 200, "OK", "application/json; charset=utf-8", sb.data, sb.len);
    sb_free(&sb);
}

static void handle_delete(SOCKET sock, const char *query) {
    char id_str[32] = "";
    char vnum[20] = "";
    int idx = -1;

    if (query_get_param(query, "serviceId", id_str, sizeof(id_str))) {
        int sid = atoi(id_str);
        if (sid > 0) {
            idx = search_by_service_id(g_store.items, g_store.count, sid);
        }
    } else if (query_get_param(query, "vehicleNumber", vnum, sizeof(vnum))) {
        idx = search_vehicle_index(g_store.items, g_store.count, vnum);
    } else {
        send_json_error(sock, 400, "Bad Request", "serviceId or vehicleNumber query parameter is required.");
        return;
    }

    if (idx == -1) {
        send_json_error(sock, 404, "Not Found", "Service record not found.");
        return;
    }

    int deleted_id = g_store.items[idx].service_id;
    char deleted_num[20];
    snprintf(deleted_num, sizeof(deleted_num), "%s", g_store.items[idx].vehicle_number);

    for (int i = idx; i < g_store.count - 1; i++) {
        g_store.items[i] = g_store.items[i + 1];
    }
    g_store.count--;
    save_store_to_file(&g_store, FILE_NAME);

    char msg[128];
    snprintf(msg, sizeof(msg), "Removed visit #%d (%s) and updated '%s'.", deleted_id, deleted_num, FILE_NAME);
    send_records_payload(sock, 200, "OK", msg, g_store.items, g_store.count);
}

static void handle_search(SOCKET sock, const char *query) {
    char q[50] = "";
    query_get_param(query, "q", q, sizeof(q));
    trim_str(q);
    to_upper_str(q);

    if (strlen(q) == 0) {
        send_records_payload(sock, 200, "OK", NULL, g_store.items, g_store.count);
        return;
    }

    int exact_idx = search_vehicle_index(g_store.items, g_store.count, q);

    StrBuf sb;
    sb_init(&sb, 2048);
    sb_append(&sb, "{\"ok\":true,\"records\":[");
    int match_count = 0;

    for (int i = 0; i < g_store.count; i++) {
        char v_up[20], c_up[STR_LEN], p_up[PHONE_LEN];
        snprintf(v_up, sizeof(v_up), "%s", g_store.items[i].vehicle_number);
        to_upper_str(v_up);

        snprintf(c_up, sizeof(c_up), "%s", g_store.items[i].customer_name);
        to_upper_str(c_up);

        snprintf(p_up, sizeof(p_up), "%s", g_store.items[i].customer_phone);
        to_upper_str(p_up);

        if (strstr(v_up, q) != NULL || strstr(c_up, q) != NULL || strstr(p_up, q) != NULL) {
            if (match_count > 0) sb_append(&sb, ",");
            sb_append_record(&sb, &g_store.items[i]);
            match_count++;
        }
    }

    sb_append_fmt(&sb, "],\"count\":%d,\"exactMatch\":%s}",
                  match_count, (exact_idx != -1) ? "true" : "false");
    send_http_response(sock, 200, "OK", "application/json; charset=utf-8", sb.data, sb.len);
    sb_free(&sb);
}

static void handle_sort(SOCKET sock, const char *query) {
    char order[16] = "desc";
    query_get_param(query, "order", order, sizeof(order));
    bool ascending = (strcmp(order, "asc") == 0);

    if (g_store.count > 1) {
        quick_sort_records(g_store.items, 0, g_store.count - 1, ascending);
        save_store_to_file(&g_store, FILE_NAME);
    }

    char msg[128];
    snprintf(msg, sizeof(msg), "QuickSort applied (%s order by Total Service Cost).",
             ascending ? "Ascending" : "Descending");
    send_records_payload(sock, 200, "OK", msg, g_store.items, g_store.count);
}

static void handle_high_cost(SOCKET sock, const char *query) {
    char thresh_str[32] = "";
    if (!query_get_param(query, "threshold", thresh_str, sizeof(thresh_str))) {
        send_json_error(sock, 400, "Bad Request", "Threshold query parameter is required.");
        return;
    }
    char *endptr = NULL;
    double threshold = strtod(thresh_str, &endptr);
    if (endptr == thresh_str || !is_valid_cost(threshold)) {
        send_json_error(sock, 400, "Bad Request", "Invalid threshold. Must be a non-negative number.");
        return;
    }

    StrBuf sb;
    sb_init(&sb, 2048);
    sb_append_fmt(&sb, "{\"ok\":true,\"threshold\":%.2f,\"records\":[", threshold);
    int match_count = 0;

    for (int i = 0; i < g_store.count; i++) {
        if (g_store.items[i].total_service_cost > threshold) {
            if (match_count > 0) sb_append(&sb, ",");
            sb_append_record(&sb, &g_store.items[i]);
            match_count++;
        }
    }

    sb_append_fmt(&sb, "],\"count\":%d}", match_count);
    send_http_response(sock, 200, "OK", "application/json; charset=utf-8", sb.data, sb.len);
    sb_free(&sb);
}

static void handle_daily_summary(SOCKET sock, const char *query) {
    char date_str[32] = "";
    Date target;
    bool has_date = query_get_param(query, "date", date_str, sizeof(date_str)) && strlen(date_str) > 0;

    if (has_date && !parse_date_string(date_str, &target)) {
        send_json_error(sock, 400, "Bad Request", "Invalid summary date. Use DD-MM-YYYY format.");
        return;
    }

    int daily_count = 0;
    double total_parts = 0.0;
    double total_labour = 0.0;
    double total_revenue = 0.0;
    double max_cost = -1.0;
    char highest_vnum[20] = "N/A";

    StrBuf rec_buf;
    sb_init(&rec_buf, 1024);
    sb_append(&rec_buf, "[");

    for (int i = 0; i < g_store.count; i++) {
        bool match = !has_date || (
            g_store.items[i].service_date.day == target.day &&
            g_store.items[i].service_date.month == target.month &&
            g_store.items[i].service_date.year == target.year
        );
        if (match) {
            if (daily_count > 0) sb_append(&rec_buf, ",");
            sb_append_record(&rec_buf, &g_store.items[i]);
            daily_count++;
            total_parts += g_store.items[i].parts_cost;
            total_labour += g_store.items[i].labour_cost;
            total_revenue += g_store.items[i].total_service_cost;
            if (g_store.items[i].total_service_cost > max_cost) {
                max_cost = g_store.items[i].total_service_cost;
                snprintf(highest_vnum, sizeof(highest_vnum), "%s", g_store.items[i].vehicle_number);
            }
        }
    }
    sb_append(&rec_buf, "]");

    double avg_cost = (daily_count > 0) ? (total_revenue / daily_count) : 0.0;
    if (max_cost < 0.0) {
        max_cost = 0.0;
    }

    char formatted_date[16] = "ALL";
    if (has_date) {
        snprintf(formatted_date, sizeof(formatted_date), "%02d-%02d-%04d", target.day, target.month, target.year);
    }

    StrBuf sb;
    sb_init(&sb, 2048);
    sb_append(&sb, "{\"ok\":true,\"date\":");
    sb_append_json_str(&sb, formatted_date);
    sb_append_fmt(&sb,
                  ",\"totalVehicles\":%d"
                  ",\"totalPartsRevenue\":%.2f"
                  ",\"totalLabourRevenue\":%.2f"
                  ",\"totalRevenue\":%.2f"
                  ",\"averageCost\":%.2f"
                  ",\"highestBill\":%.2f"
                  ",\"highestVehicle\":",
                  daily_count, total_parts, total_labour, total_revenue, avg_cost, max_cost);
    sb_append_json_str(&sb, highest_vnum);
    sb_append(&sb, ",\"records\":");
    sb_append(&sb, rec_buf.data ? rec_buf.data : "[]");
    sb_append(&sb, "}");

    sb_free(&rec_buf);
    send_http_response(sock, 200, "OK", "application/json; charset=utf-8", sb.data, sb.len);
    sb_free(&sb);
}

typedef struct {
    char vehicle_number[20];
    char customer_name[STR_LEN];
    char customer_phone[PHONE_LEN];
    char vehicle_model[STR_LEN];
    int visit_count;
    double total_spend;
    Date last_date;
    char last_service_type[STR_LEN];
} CustomerSummary;

static int cmp_customer_summary(const void *a, const void *b) {
    const CustomerSummary *ca = (const CustomerSummary *)a;
    const CustomerSummary *cb = (const CustomerSummary *)b;
    if (cb->visit_count != ca->visit_count) {
        return cb->visit_count - ca->visit_count;
    }
    if (cb->total_spend > ca->total_spend) return 1;
    if (cb->total_spend < ca->total_spend) return -1;
    return 0;
}

static void handle_regular_customers(SOCKET sock) {
    CustomerSummary *groups = NULL;
    int group_count = 0;

    if (g_store.count > 0) {
        groups = (CustomerSummary *)calloc((size_t)g_store.count, sizeof(CustomerSummary));
        if (groups == NULL) {
            send_json_error(sock, 500, "Internal Server Error", "Out of memory.");
            return;
        }
    }

    for (int i = 0; i < g_store.count; i++) {
        const VehicleService *r = &g_store.items[i];
        int found = -1;
        for (int g = 0; g < group_count; g++) {
            if (strcmp(groups[g].vehicle_number, r->vehicle_number) == 0) {
                found = g;
                break;
            }
        }
        if (found == -1) {
            CustomerSummary *cs = &groups[group_count++];
            snprintf(cs->vehicle_number, sizeof(cs->vehicle_number), "%s", r->vehicle_number);
            snprintf(cs->customer_name, sizeof(cs->customer_name), "%s", r->customer_name);
            snprintf(cs->customer_phone, sizeof(cs->customer_phone), "%s", r->customer_phone);
            snprintf(cs->vehicle_model, sizeof(cs->vehicle_model), "%s", r->vehicle_model);
            cs->visit_count = 1;
            cs->total_spend = r->total_service_cost;
            cs->last_date = r->service_date;
            snprintf(cs->last_service_type, sizeof(cs->last_service_type), "%s", r->service_type);
        } else {
            CustomerSummary *cs = &groups[found];
            cs->visit_count++;
            cs->total_spend += r->total_service_cost;
            if (compare_dates_desc(r->service_date, cs->last_date) <= 0) {
                cs->last_date = r->service_date;
                snprintf(cs->last_service_type, sizeof(cs->last_service_type), "%s", r->service_type);
                if (strlen(r->customer_phone) > 0) {
                    snprintf(cs->customer_phone, sizeof(cs->customer_phone), "%s", r->customer_phone);
                }
            }
        }
    }

    if (group_count > 1) {
        qsort(groups, (size_t)group_count, sizeof(CustomerSummary), cmp_customer_summary);
    }

    int regular_count = 0;
    StrBuf sb;
    sb_init(&sb, 2048);
    sb_append(&sb, "{\"ok\":true,\"customers\":[");
    for (int g = 0; g < group_count; g++) {
        const CustomerSummary *cs = &groups[g];
        if (cs->visit_count >= 2) {
            regular_count++;
        }
        char dstr[16];
        snprintf(dstr, sizeof(dstr), "%02d-%02d-%04d", cs->last_date.day, cs->last_date.month, cs->last_date.year);
        if (g > 0) sb_append(&sb, ",");
        sb_append(&sb, "{");
        sb_append(&sb, "\"vehicleNumber\":"); sb_append_json_str(&sb, cs->vehicle_number);
        sb_append(&sb, ",\"customerName\":"); sb_append_json_str(&sb, cs->customer_name);
        sb_append(&sb, ",\"customerPhone\":"); sb_append_json_str(&sb, cs->customer_phone);
        sb_append(&sb, ",\"vehicleModel\":"); sb_append_json_str(&sb, cs->vehicle_model);
        sb_append_fmt(&sb, ",\"visitCount\":%d,\"totalSpend\":%.2f,\"isRegular\":%s",
                      cs->visit_count, cs->total_spend, (cs->visit_count >= 2) ? "true" : "false");
        sb_append(&sb, ",\"lastServiceDate\":"); sb_append_json_str(&sb, dstr);
        sb_append(&sb, ",\"lastServiceType\":"); sb_append_json_str(&sb, cs->last_service_type);
        sb_append(&sb, "}");
    }
    sb_append_fmt(&sb, "],\"totalUniqueVehicles\":%d,\"regularCount\":%d}", group_count, regular_count);

    free(groups);
    send_http_response(sock, 200, "OK", "application/json; charset=utf-8", sb.data, sb.len);
    sb_free(&sb);
}

static int cmp_history_desc(const void *a, const void *b) {
    const VehicleService *ra = *(const VehicleService *const *)a;
    const VehicleService *rb = *(const VehicleService *const *)b;
    int dc = compare_dates_desc(ra->service_date, rb->service_date);
    if (dc != 0) return dc;
    return rb->service_id - ra->service_id;
}

static void handle_vehicle_history(SOCKET sock, const char *query) {
    char vnum[20] = "";
    if (!query_get_param(query, "vehicleNumber", vnum, sizeof(vnum))) {
        send_json_error(sock, 400, "Bad Request", "vehicleNumber parameter is required.");
        return;
    }
    trim_str(vnum);
    to_upper_str(vnum);

    const VehicleService **list = NULL;
    if (g_store.count > 0) {
        list = (const VehicleService **)malloc((size_t)g_store.count * sizeof(VehicleService *));
    }
    int n = 0;
    double total_spend = 0.0;

    for (int i = 0; i < g_store.count; i++) {
        if (strcmp(g_store.items[i].vehicle_number, vnum) == 0) {
            if (list != NULL) {
                list[n] = &g_store.items[i];
            }
            n++;
            total_spend += g_store.items[i].total_service_cost;
        }
    }

    if (n > 1 && list != NULL) {
        qsort(list, (size_t)n, sizeof(VehicleService *), cmp_history_desc);
    }

    StrBuf sb;
    sb_init(&sb, 2048);
    sb_append(&sb, "{\"ok\":true,\"vehicleNumber\":");
    sb_append_json_str(&sb, vnum);
    if (n > 0 && list != NULL) {
        sb_append(&sb, ",\"customerName\":"); sb_append_json_str(&sb, list[0]->customer_name);
        sb_append(&sb, ",\"customerPhone\":"); sb_append_json_str(&sb, list[0]->customer_phone);
        sb_append(&sb, ",\"vehicleModel\":"); sb_append_json_str(&sb, list[0]->vehicle_model);
    } else {
        sb_append(&sb, ",\"customerName\":\"\",\"customerPhone\":\"\",\"vehicleModel\":\"\"");
    }
    sb_append_fmt(&sb, ",\"visitCount\":%d,\"totalSpend\":%.2f,\"records\":[", n, total_spend);
    for (int i = 0; i < n && list != NULL; i++) {
        if (i > 0) sb_append(&sb, ",");
        sb_append_record(&sb, list[i]);
    }
    sb_append(&sb, "]}");

    free(list);
    send_http_response(sock, 200, "OK", "application/json; charset=utf-8", sb.data, sb.len);
    sb_free(&sb);
}

static void sb_append_csv_field(StrBuf *sb, const char *s) {
    sb_append(sb, "\"");
    if (s != NULL) {
        for (const char *p = s; *p; p++) {
            if (*p == '\"') {
                sb_append(sb, "\"\"");
            } else {
                char ch[2] = {*p, '\0'};
                sb_append(sb, ch);
            }
        }
    }
    sb_append(sb, "\"");
}

static void handle_export_csv(SOCKET sock) {
    StrBuf sb;
    sb_init(&sb, 2048);
    sb_append(&sb, "ServiceID,VehicleNumber,CustomerName,CustomerPhone,VehicleModel,ServiceType,Status,ServiceDate,PartsCost,LabourCost,TotalCost\r\n");
    for (int i = 0; i < g_store.count; i++) {
        const VehicleService *r = &g_store.items[i];
        char dstr[16];
        snprintf(dstr, sizeof(dstr), "%02d-%02d-%04d", r->service_date.day, r->service_date.month, r->service_date.year);
        sb_append_fmt(&sb, "%d,", r->service_id);
        sb_append_csv_field(&sb, r->vehicle_number); sb_append(&sb, ",");
        sb_append_csv_field(&sb, r->customer_name); sb_append(&sb, ",");
        sb_append_csv_field(&sb, r->customer_phone); sb_append(&sb, ",");
        sb_append_csv_field(&sb, r->vehicle_model); sb_append(&sb, ",");
        sb_append_csv_field(&sb, r->service_type); sb_append(&sb, ",");
        sb_append_csv_field(&sb, strlen(r->status) > 0 ? r->status : "Completed"); sb_append(&sb, ",");
        sb_append_csv_field(&sb, dstr);
        sb_append_fmt(&sb, ",%.2f,%.2f,%.2f\r\n", r->parts_cost, r->labour_cost, r->total_service_cost);
    }

    char header[512];
    int hlen = snprintf(
        header, sizeof(header),
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/csv; charset=utf-8\r\n"
        "Content-Disposition: attachment; filename=\"service_records.csv\"\r\n"
        "Content-Length: %zu\r\n"
        "Connection: close\r\n\r\n",
        sb.len);
    if (hlen > 0) send_all(sock, header, (size_t)hlen);
    if (sb.data && sb.len > 0) send_all(sock, sb.data, sb.len);
    sb_free(&sb);
}

static void handle_client(SOCKET client_sock) {
    DWORD timeout_ms = 5000;
    setsockopt(client_sock, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout_ms, sizeof(timeout_ms));
    setsockopt(client_sock, SOL_SOCKET, SO_SNDTIMEO, (const char *)&timeout_ms, sizeof(timeout_ms));

    char *req_buf = (char *)malloc(MAX_HEADER_SIZE + MAX_BODY_SIZE + 1);
    if (req_buf == NULL) {
        closesocket(client_sock);
        return;
    }

    size_t total_read = 0;
    char *header_end = NULL;

    while (total_read < MAX_HEADER_SIZE) {
        int n = recv(client_sock, req_buf + total_read, (int)(MAX_HEADER_SIZE - total_read), 0);
        if (n <= 0) {
            free(req_buf);
            closesocket(client_sock);
            return;
        }
        total_read += (size_t)n;
        req_buf[total_read] = '\0';
        header_end = strstr(req_buf, "\r\n\r\n");
        if (header_end != NULL) {
            break;
        }
    }

    if (header_end == NULL) {
        send_json_error(client_sock, 400, "Bad Request", "Malformed HTTP request headers.");
        free(req_buf);
        closesocket(client_sock);
        return;
    }

    *header_end = '\0';
    char *body = header_end + 4;
    size_t body_received = total_read - (size_t)(body - req_buf);

    size_t content_length = 0;
    const char *cl_hdr = find_header_value(req_buf, "Content-Length");
    if (cl_hdr != NULL) {
        long cl = strtol(cl_hdr, NULL, 10);
        if (cl > 0) {
            content_length = (size_t)cl;
        }
    }

    if (content_length > MAX_BODY_SIZE) {
        send_json_error(client_sock, 413, "Payload Too Large", "Request body exceeds limit.");
        free(req_buf);
        closesocket(client_sock);
        return;
    }

    while (body_received < content_length) {
        int n = recv(client_sock, body + body_received, (int)(content_length - body_received), 0);
        if (n <= 0) {
            break;
        }
        body_received += (size_t)n;
    }
    body[body_received] = '\0';

    char method[16] = "";
    char target[512] = "";
    if (sscanf(req_buf, "%15s %511s", method, target) != 2) {
        send_json_error(client_sock, 400, "Bad Request", "Invalid HTTP request line.");
        free(req_buf);
        closesocket(client_sock);
        return;
    }

    if (strcmp(method, "OPTIONS") == 0) {
        send_http_response(client_sock, 204, "No Content", "text/plain", "", 0);
        free(req_buf);
        closesocket(client_sock);
        return;
    }

    char path[256] = "";
    char query[256] = "";
    char *qmark = strchr(target, '?');
    if (qmark != NULL) {
        size_t plen = (size_t)(qmark - target);
        if (plen >= sizeof(path)) plen = sizeof(path) - 1;
        memcpy(path, target, plen);
        path[plen] = '\0';
        snprintf(query, sizeof(query), "%s", qmark + 1);
    } else {
        snprintf(path, sizeof(path), "%s", target);
    }

    if (strcmp(method, "GET") == 0 && strcmp(path, "/api/records") == 0) {
        send_records_payload(client_sock, 200, "OK", NULL, g_store.items, g_store.count);
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/records") == 0) {
        handle_register(client_sock, body);
    } else if (strcmp(method, "PUT") == 0 && strcmp(path, "/api/records") == 0) {
        handle_update(client_sock, body);
    } else if (strcmp(method, "DELETE") == 0 && strcmp(path, "/api/records") == 0) {
        handle_delete(client_sock, query);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/records/search") == 0) {
        handle_search(client_sock, query);
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/records/sort") == 0) {
        handle_sort(client_sock, query);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/records/high-cost") == 0) {
        handle_high_cost(client_sock, query);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/summary") == 0) {
        handle_daily_summary(client_sock, query);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/customers/regular") == 0) {
        handle_regular_customers(client_sock);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/vehicles/history") == 0) {
        handle_vehicle_history(client_sock, query);
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/export/csv") == 0) {
        handle_export_csv(client_sock);
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/storage/save") == 0) {
        if (save_store_to_file(&g_store, FILE_NAME)) {
            char msg[128];
            snprintf(msg, sizeof(msg), "Atomically saved %d record(s) to '%s'.", g_store.count, FILE_NAME);
            send_records_payload(client_sock, 200, "OK", msg, g_store.items, g_store.count);
        } else {
            send_json_error(client_sock, 500, "Internal Server Error", "Failed to save records to binary file.");
        }
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/storage/load") == 0) {
        int res = load_store_from_file(&g_store, FILE_NAME);
        if (res == 1) {
            char msg[128];
            snprintf(msg, sizeof(msg), "Reloaded %d record(s) from '%s'.", g_store.count, FILE_NAME);
            send_records_payload(client_sock, 200, "OK", msg, g_store.items, g_store.count);
        } else if (res == 0) {
            send_records_payload(client_sock, 200, "OK", "No existing file found. Starting with 0 records.", g_store.items, g_store.count);
        } else {
            send_json_error(client_sock, 500, "Internal Server Error", "File header corrupted; initialized empty state.");
        }
    } else if (strcmp(method, "GET") == 0) {
        serve_static_file(client_sock, path);
    } else {
        send_json_error(client_sock, 404, "Not Found", "Endpoint not found.");
    }

    free(req_buf);
    closesocket(client_sock);
}

int main(int argc, char *argv[]) {
    int port = DEFAULT_PORT;
    if (argc > 1) {
        int parsed = atoi(argv[1]);
        if (parsed > 0 && parsed <= 65535) {
            port = parsed;
        }
    }

    store_init(&g_store);

    int load_res = load_store_from_file(&g_store, FILE_NAME);
    if (load_res == 1) {
        printf("Loaded %d record(s) from '%s'.\n", g_store.count, FILE_NAME);
    } else if (load_res == 0) {
        printf("No existing '%s' found. Starting with 0 records.\n", FILE_NAME);
    } else {
        printf("Warning: Corrupted header in '%s'. Starting with 0 records.\n", FILE_NAME);
    }

    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        fprintf(stderr, "WSAStartup failed.\n");
        store_free(&g_store);
        return 1;
    }

    SOCKET server_sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (server_sock == INVALID_SOCKET) {
        fprintf(stderr, "Failed to create socket.\n");
        WSACleanup();
        store_free(&g_store);
        return 1;
    }

    int opt = 1;
    setsockopt(server_sock, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons((u_short)port);

    if (bind(server_sock, (struct sockaddr *)&addr, sizeof(addr)) == SOCKET_ERROR) {
        fprintf(stderr, "Failed to bind to 127.0.0.1:%d (error %d).\n", port, WSAGetLastError());
        closesocket(server_sock);
        WSACleanup();
        store_free(&g_store);
        return 1;
    }

    if (listen(server_sock, 16) == SOCKET_ERROR) {
        fprintf(stderr, "Listen failed.\n");
        closesocket(server_sock);
        WSACleanup();
        store_free(&g_store);
        return 1;
    }

    printf("=================================================================\n");
    printf(" Automobile Service Centre Web Server (Production) running!\n");
    printf(" Open in browser: http://localhost:%d\n", port);
    printf("=================================================================\n");
    fflush(stdout);

    while (1) {
        SOCKET client_sock = accept(server_sock, NULL, NULL);
        if (client_sock == INVALID_SOCKET) {
            continue;
        }
        handle_client(client_sock);
    }

    closesocket(server_sock);
    WSACleanup();
    store_free(&g_store);
    return 0;
}

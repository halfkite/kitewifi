#pragma once
/* ---------------- tiny JSON scanning ---------------- */

static const char *j_skip_ws(const char *p)
{
    while (p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
    return p;
}

/* returns pointer just past the value that starts at p */
static const char *j_skip_value(const char *p)
{
    p = j_skip_ws(p);
    if (!p) return NULL;
    if (*p == '"') {
        p++;
        while (*p) {
            if (*p == '\\' && p[1]) p += 2;
            else if (*p == '"') return p + 1;
            else p++;
        }
        return p;
    }
    if (*p == '{' || *p == '[') {
        char open = *p, close = (open == '{') ? '}' : ']';
        int depth = 0;
        int instr = 0;
        while (*p) {
            if (instr) {
                if (*p == '\\' && p[1]) p += 2;
                else { if (*p == '"') instr = 0; p++; }
                continue;
            }
            if (*p == '"') instr = 1;
            else if (*p == open) depth++;
            else if (*p == close) { depth--; if (depth == 0) return p + 1; }
            p++;
        }
        return p;
    }
    while (*p && *p != ',' && *p != '}' && *p != ']') p++;
    return p;
}

/* find "key" at the top level of the object text; returns value start */
static const char *j_find(const char *obj, const char *key, const char **end)
{
    if (!obj) return NULL;
    const char *p = j_skip_ws(obj);
    if (*p != '{') return NULL;
    p++;
    size_t klen = strlen(key);
    while (*p) {
        p = j_skip_ws(p);
        if (*p == '}') return NULL;
        if (*p != '"') return NULL;
        const char *ks = p + 1;
        const char *ke = j_skip_value(p);        /* just past the closing quote */
        size_t got = (size_t)((ke - 1) - ks);
        p = j_skip_ws(ke);
        if (*p == ':') p++;
        const char *vs = j_skip_ws(p);
        const char *ve = j_skip_value(vs);
        if (got == klen && _strnicmp(ks, key, klen) == 0) {
            if (end) *end = ve;
            return vs;
        }
        p = j_skip_ws(ve);
        if (*p == ',') p++;
    }
    return NULL;
}

static void j_get_str(const char *obj, const char *key, char *out, size_t cch)
{
    out[0] = 0;
    const char *end = NULL;
    const char *v = j_find(obj, key, &end);
    if (!v || *v != '"') return;
    v++;
    size_t i = 0;
    while (*v && *v != '"' && i + 1 < cch) {
        if (*v == '\\' && v[1]) {
            v++;
            if (*v == 'n') out[i++] = '\n';
            else if (*v == 't') out[i++] = '\t';
            else if (*v == 'r') out[i++] = '\r';
            else out[i++] = *v;
            v++;
        } else {
            out[i++] = *v++;
        }
    }
    out[i] = 0;
}

static int j_get_int(const char *obj, const char *key, int dflt)
{
    const char *v = j_find(obj, key, NULL);
    if (!v) return dflt;
    return atoi(v);
}

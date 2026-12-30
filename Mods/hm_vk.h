/*
 * hm_vk.h — отправка снимков и голосовых во ВКонтакте (тест «VK вместо Telegram»). Подключают hassle_screen.c и hassle_voice.c.
 * Это не мод (расширение .h — build_konstt.py отдельно его не собирает). Зависит только от ядра.
 *
 * VK включается сам: если токен от скрипта начинается с «vk1.», мод шлёт не в Telegram, а в VK. Формат: токен@peer_id.
 * Ключу сообщества нужны права: сообщения, фотографии, документы.
 *
 *   Фото:     photos.getMessagesUploadServer → POST файла → photos.saveMessagesPhoto → messages.send / messages.edit
 *   Голосовое: docs.getMessagesUploadServer(audio_message) → POST файла → docs.save → messages.send
 *
 * Токен в журнал не пишется. Все вызовы блокирующие — звать только из своих фоновых потоков.
 */
#pragma once
#include "hassle_core.c"

extern void* malloc(unsigned long);
extern void free(void*);

#define HMVK_TOK_MAX 512
#define HMVK_RESP    49152          /* ответ saveMessagesPhoto длинный (все размеры фото со ссылками) */

static int hmvk_is_token(const char* t) { return t && sprefix(t, "vk1."); }

/* ───────────── JNI: HTTPS POST через java.net.HttpURLConnection (как в /screen) ───────────── */
typedef int (*vkj_getvms_t)(void**, int, int*);
typedef int (*vkj_getenv_t)(void*, void**, int);
typedef int (*vkj_attach_t)(void*, void**, void*);
typedef int (*vkj_detach_t)(void*);
typedef void* (*vkj_find_t)(void*, const char*);
typedef void (*vkj_clr_t)(void*);
typedef void* (*vkj_mid_t)(void*, void*, const char*, const char*);
typedef void* (*vkj_newobj_t)(void*, void*, void*, ...);
typedef void* (*vkj_callo_t)(void*, void*, void*, ...);
typedef int (*vkj_calli_t)(void*, void*, void*, ...);
typedef void (*vkj_callv_t)(void*, void*, void*, ...);
typedef void* (*vkj_str_t)(void*, const char*);
typedef void* (*vkj_newarr_t)(void*, int);
typedef void (*vkj_getreg_t)(void*, void*, int, int, signed char*);
typedef void (*vkj_setreg_t)(void*, void*, int, int, const signed char*);
typedef unsigned char (*vkj_exc_t)(void*);
#define VKJ(env, T, idx) ((T)((*(void***)(env))[idx]))
#define VKJV(vm, T, idx) ((T)((*(void***)(vm))[idx]))

static int vkj_clean(void* env) { if (VKJ(env, vkj_exc_t, 228)(env)) { VKJ(env, vkj_clr_t, 17)(env); return 0; } return 1; }
static void* vkj_get_vm(void) {
    vkj_getvms_t f = NULL; void *vm = NULL, *h; int n = 0;
    h = dlopen(NULL, RTLD_NOW_); if (h) *(void**)&f = dlsym(h, "JNI_GetCreatedJavaVMs");
    if (!f) { h = dlopen("libnativehelper.so", RTLD_NOW_ | 4); if (h) *(void**)&f = dlsym(h, "JNI_GetCreatedJavaVMs"); }
    if (!f) { h = dlopen("libart.so", RTLD_NOW_ | 4); if (h) *(void**)&f = dlsym(h, "JNI_GetCreatedJavaVMs"); }
    if (!f) return NULL;
    if (f(&vm, 1, &n) != 0 || n < 1) return NULL;
    return vm;
}

static void hmvk_set(char* dst, unsigned cap, const char* a, const char* b) {
    Buf x; b_init(&x, dst, cap); b_s(&x, a); if (b) b_s(&x, b);
}

/* HTTP-код или 0 при сбое до ответа (причина в err) */
static int hmvk_post(const char* url, const char* ctype, const u8* body, unsigned long total, char* resp, unsigned cap, char* err, unsigned ecap) {
    void *vm, *env = NULL, *cURL, *cConn, *cHttp, *cOS, *cIS, *jurl, *jstr, *conn, *os, *in = NULL, *arr, *jm, *jk, *jv;
    void *mNew, *mOpen, *mCT, *mRT, *mDoOut, *mProp, *mGetOut, *mMeth, *mFix, *mCode, *mErr, *mGetIn, *mDisc, *mWrite, *mFlush, *mClose, *mRead, *mIClose;
    int attached = 0, rc, code = 0; unsigned long sent = 0; unsigned rn = 0;
    vkj_find_t FindClass; vkj_mid_t GetMid; vkj_callo_t CallObj; vkj_calli_t CallInt; vkj_callv_t CallVoid;
#define VKJ_FAIL(m) do { hmvk_set(err, ecap, m, NULL); code = 0; goto out; } while (0)
    resp[0] = 0;
    vm = vkj_get_vm(); if (!vm) { hmvk_set(err, ecap, "нет JavaVM", NULL); return 0; }
    rc = VKJV(vm, vkj_getenv_t, 6)(vm, &env, 0x00010006);
    if (rc == -2) { if (VKJV(vm, vkj_attach_t, 4)(vm, &env, NULL) != 0 || !env) { hmvk_set(err, ecap, "AttachCurrentThread не удался", NULL); return 0; } attached = 1; }
    else if (rc != 0 || !env) { hmvk_set(err, ecap, "GetEnv не удался", NULL); return 0; }
    FindClass = VKJ(env, vkj_find_t, 6); GetMid = VKJ(env, vkj_mid_t, 33);
    CallObj = VKJ(env, vkj_callo_t, 34); CallInt = VKJ(env, vkj_calli_t, 49); CallVoid = VKJ(env, vkj_callv_t, 61);
    cURL = FindClass(env, "java/net/URL"); cConn = FindClass(env, "java/net/URLConnection"); cHttp = FindClass(env, "java/net/HttpURLConnection");
    cOS = FindClass(env, "java/io/OutputStream"); cIS = FindClass(env, "java/io/InputStream");
    if (!cURL || !cConn || !cHttp || !cOS || !cIS || !vkj_clean(env)) VKJ_FAIL("нет классов java.net / java.io");
    mNew = GetMid(env, cURL, "<init>", "(Ljava/lang/String;)V");
    mOpen = GetMid(env, cURL, "openConnection", "()Ljava/net/URLConnection;");
    mCT = GetMid(env, cConn, "setConnectTimeout", "(I)V");
    mRT = GetMid(env, cConn, "setReadTimeout", "(I)V");
    mDoOut = GetMid(env, cConn, "setDoOutput", "(Z)V");
    mProp = GetMid(env, cConn, "setRequestProperty", "(Ljava/lang/String;Ljava/lang/String;)V");
    mGetOut = GetMid(env, cConn, "getOutputStream", "()Ljava/io/OutputStream;");
    mGetIn = GetMid(env, cConn, "getInputStream", "()Ljava/io/InputStream;");
    mMeth = GetMid(env, cHttp, "setRequestMethod", "(Ljava/lang/String;)V");
    mFix = GetMid(env, cHttp, "setFixedLengthStreamingMode", "(I)V");
    mCode = GetMid(env, cHttp, "getResponseCode", "()I");
    mErr = GetMid(env, cHttp, "getErrorStream", "()Ljava/io/InputStream;");
    mDisc = GetMid(env, cHttp, "disconnect", "()V");
    mWrite = GetMid(env, cOS, "write", "([BII)V"); mFlush = GetMid(env, cOS, "flush", "()V"); mClose = GetMid(env, cOS, "close", "()V");
    mRead = GetMid(env, cIS, "read", "([B)I"); mIClose = GetMid(env, cIS, "close", "()V");
    if (!vkj_clean(env) || !mNew || !mOpen || !mCT || !mRT || !mDoOut || !mProp || !mGetOut || !mGetIn || !mMeth || !mFix || !mCode || !mErr || !mDisc || !mWrite || !mFlush || !mClose || !mRead || !mIClose)
        VKJ_FAIL("не нашлись методы Java");
    jstr = VKJ(env, vkj_str_t, 167)(env, url); if (!jstr) VKJ_FAIL("NewStringUTF");
    jurl = VKJ(env, vkj_newobj_t, 28)(env, cURL, mNew, jstr); if (!jurl || !vkj_clean(env)) VKJ_FAIL("плохой адрес загрузки");
    conn = CallObj(env, jurl, mOpen); if (!conn || !vkj_clean(env)) VKJ_FAIL("openConnection не удался");
    CallVoid(env, conn, mCT, 15000); CallVoid(env, conn, mRT, 60000); if (!vkj_clean(env)) VKJ_FAIL("таймауты");
    jm = VKJ(env, vkj_str_t, 167)(env, "POST"); CallVoid(env, conn, mMeth, jm); if (!vkj_clean(env)) VKJ_FAIL("setRequestMethod");
    CallVoid(env, conn, mDoOut, 1); if (!vkj_clean(env)) VKJ_FAIL("setDoOutput");
    jk = VKJ(env, vkj_str_t, 167)(env, "Content-Type"); jv = VKJ(env, vkj_str_t, 167)(env, ctype);
    CallVoid(env, conn, mProp, jk, jv); if (!vkj_clean(env)) VKJ_FAIL("setRequestProperty");
    CallVoid(env, conn, mFix, (int)total); if (!vkj_clean(env)) VKJ_FAIL("setFixedLengthStreamingMode");
    os = CallObj(env, conn, mGetOut); if (!os || !vkj_clean(env)) VKJ_FAIL("нет соединения с VK");
    arr = VKJ(env, vkj_newarr_t, 176)(env, 65536); if (!arr) VKJ_FAIL("NewByteArray");
    while (sent < total) {
        unsigned long n = total - sent < 65536 ? total - sent : 65536;
        VKJ(env, vkj_setreg_t, 208)(env, arr, 0, (int)n, (const signed char*)(body + sent));
        CallVoid(env, os, mWrite, arr, 0, (int)n);
        if (!vkj_clean(env)) VKJ_FAIL("обрыв при отправке данных");
        sent += n;
    }
    CallVoid(env, os, mFlush); CallVoid(env, os, mClose); if (!vkj_clean(env)) VKJ_FAIL("обрыв при завершении отправки");
    code = CallInt(env, conn, mCode); if (!vkj_clean(env)) VKJ_FAIL("нет ответа от VK");
    in = CallObj(env, conn, code >= 400 ? mErr : mGetIn);
    if (!vkj_clean(env)) in = NULL;
    if (in) {
        for (;;) {
            int r = CallInt(env, in, mRead, arr);
            if (!vkj_clean(env) || r < 0) break;
            if (r == 0) continue;
            if (rn + (unsigned)r > cap - 1) r = (int)(cap - 1 - rn);
            if (r > 0) { VKJ(env, vkj_getreg_t, 200)(env, arr, 0, r, (signed char*)(resp + rn)); rn += (unsigned)r; }
            if (rn >= cap - 1) break;
        }
        CallVoid(env, in, mIClose); vkj_clean(env);
    }
    resp[rn] = 0;
    CallVoid(env, conn, mDisc); vkj_clean(env);
    if (code != 200) { Buf x; b_init(&x, err, ecap); b_s(&x, "VK: HTTP "); b_int(&x, code); }
out:
    if (attached) VKJV(vm, vkj_detach_t, 5)(vm);
    return code;
#undef VKJ_FAIL
}

/* ───────────── мини-разбор JSON ───────────── */
/* значение после «"key":» (первое вхождение) или NULL */
static const char* hmvk_find(const char* js, const char* key) {
    unsigned kl = slen(key);
    for (; js && *js; js++) {
        if (js[0] == '"' && sprefix(js + 1, key) && js[1 + kl] == '"' && js[2 + kl] == ':') {
            js += kl + 3; while (*js == ' ') js++; return js;
        }
    }
    return NULL;
}
static int hmvk_hex(char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }
static int hmvk_u4(const char* p) {
    int i, v = 0, d;
    for (i = 0; i < 4; i++) { d = hmvk_hex(p[i]); if (d < 0) return -1; v = v * 16 + d; }
    return v;
}
/* строковое значение с разэкранированием; 1 — прочитано целиком */
static int hmvk_str(const char* js, const char* key, char* out, unsigned cap) {
    const char* p = hmvk_find(js, key); unsigned k = 0;
    out[0] = 0;
    if (!p || *p != '"') return 0;
    for (p++; *p && *p != '"'; p++) {
        unsigned cp = (unsigned char)*p; int raw = 1;
        if (*p == '\\' && p[1]) {
            p++; raw = 0; cp = (unsigned char)*p;
            if (*p == 'n') cp = '\n'; else if (*p == 't') cp = '\t'; else if (*p == 'r') cp = '\r';
            else if (*p == 'u') {
                int v = hmvk_u4(p + 1); if (v < 0) return 0;
                p += 4; cp = (unsigned)v;
                if (cp >= 0xD800 && cp < 0xDC00 && p[1] == '\\' && p[2] == 'u') {
                    int lo = hmvk_u4(p + 3);
                    if (lo >= 0xDC00 && lo < 0xE000) { cp = 0x10000 + ((cp - 0xD800) << 10) + (unsigned)(lo - 0xDC00); p += 6; }
                }
            }
        }
        if (k + 5 >= cap) return 0;
        if (raw || cp < 0x80) out[k++] = (char)cp;
        else if (cp < 0x800) { out[k++] = (char)(0xC0 | (cp >> 6)); out[k++] = (char)(0x80 | (cp & 63)); }
        else if (cp < 0x10000) { out[k++] = (char)(0xE0 | (cp >> 12)); out[k++] = (char)(0x80 | ((cp >> 6) & 63)); out[k++] = (char)(0x80 | (cp & 63)); }
        else { out[k++] = (char)(0xF0 | (cp >> 18)); out[k++] = (char)(0x80 | ((cp >> 12) & 63)); out[k++] = (char)(0x80 | ((cp >> 6) & 63)); out[k++] = (char)(0x80 | (cp & 63)); }
    }
    out[k] = 0;
    return *p == '"';
}
/* число как есть (строкой): id сообщества отрицательный, а long на arm32 — 32 бита */
static int hmvk_num(const char* js, const char* key, char* out, unsigned cap) {
    const char* p = hmvk_find(js, key); unsigned k = 0;
    out[0] = 0;
    if (!p) return 0;
    if (*p == '-' && k + 1 < cap) out[k++] = *p++;
    while (*p >= '0' && *p <= '9' && k + 1 < cap) out[k++] = *p++;
    out[k] = 0;
    return k > 0;
}

/* ───────────── запросы к API ───────────── */
static void hmvk_enc(Buf* b, const char* s) {
    static const char hx[] = "0123456789ABCDEF";
    for (; s && *s; s++) {
        unsigned char c = (unsigned char)*s;
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_' || c == '.' || c == '~') b_ch(b, (char)c);
        else { b_ch(b, '%'); b_ch(b, hx[c >> 4]); b_ch(b, hx[c & 15]); }
    }
}
static void hmvk_param(Buf* b, const char* name, const char* val) {
    if (b->n) b_ch(b, '&');
    b_s(b, name); b_ch(b, '='); hmvk_enc(b, val);
}

/* params — уже закодированные «a=1&b=2». 1 — успех; 0 — причина в err, код ошибки VK в *vkErr */
static int hmvk_api(const char* tok, const char* method, const char* params, char* resp, char* err, unsigned ecap, int* vkErr) {
    char url[128]; Buf b; unsigned long cap = (unsigned long)slen(params) + 3 * HMVK_TOK_MAX + 64; char* body;
    int att, ok = 0;
    *vkErr = 0;
    body = (char*)malloc(cap); if (!body) { hmvk_set(err, ecap, "мало памяти", NULL); return 0; }
    b_init(&b, url, sizeof url); b_s(&b, "https://api.vk.com/method/"); b_s(&b, method);
    b_init(&b, body, (unsigned)cap); b_s(&b, params);
    hmvk_param(&b, "access_token", tok); hmvk_param(&b, "v", "5.199");
    for (att = 0; att < 3; att++) {
        char code[16], text[200];
        if (hmvk_post(url, "application/x-www-form-urlencoded", (const u8*)body, b.n, resp, HMVK_RESP, err, ecap) != 200) break;
        if (!hmvk_find(resp, "error")) { ok = 1; break; }
        hmvk_num(resp, hmvk_find(resp, "error_code") ? "error_code" : "code", code, sizeof code);
        if (!hmvk_str(resp, "error_msg", text, sizeof text)) hmvk_str(resp, "description", text, sizeof text);
        {   const char* p; int v = 0; for (p = code; *p >= '0' && *p <= '9'; p++) v = v * 10 + (*p - '0'); *vkErr = v; }
        {   Buf x; b_init(&x, err, ecap); b_s(&x, "VK "); b_s(&x, code); b_s(&x, " ("); b_s(&x, method); b_s(&x, "): "); b_s(&x, text); }
        if (*vkErr != 6 && *vkErr != 9) break;                  /* 6/9 — слишком часто: ждём и повторяем */
        {   int w = *vkErr == 6 ? 1 : 5; while (w-- > 0) usleep(1000000); }
    }
    free(body);
    return ok;
}

/* POST файла на upload_url */
static int hmvk_upload(const char* url, const char* field, const char* filename, const char* mime,
                       const u8* data, unsigned long len, char* resp, char* err, unsigned ecap) {
    static const char bnd[] = "----hassleVK7d3f9a1c5b";
    unsigned long cap = len + 1024, off; u8* body = (u8*)malloc(cap); Buf b; char ct[96]; int code;
    if (!body) { hmvk_set(err, ecap, "мало памяти", NULL); return 0; }
    b_init(&b, (char*)body, 512);
    b_s(&b, "--"); b_s(&b, bnd); b_s(&b, "\r\nContent-Disposition: form-data; name=\""); b_s(&b, field);
    b_s(&b, "\"; filename=\""); b_s(&b, filename); b_s(&b, "\"\r\nContent-Type: "); b_s(&b, mime); b_s(&b, "\r\n\r\n");
    off = b.n;
    memcpy(body + off, data, len); off += len;
    b_init(&b, (char*)body + off, 128); b_s(&b, "\r\n--"); b_s(&b, bnd); b_s(&b, "--\r\n");
    off += b.n;
    b_init(&b, ct, sizeof ct); b_s(&b, "multipart/form-data; boundary="); b_s(&b, bnd);
    code = hmvk_post(url, ct, body, off, resp, HMVK_RESP, err, ecap);
    free(body);
    return code == 200;
}

/* «<b>…</b>» и &lt; из подписей для Telegram → обычный текст (VK разметку не понимает) */
static void hmvk_plain(char* s) {
    unsigned i = 0, k = 0;
    while (s[i]) {
        if (s[i] == '<') { while (s[i] && s[i] != '>') i++; if (s[i]) i++; continue; }
        if (s[i] == '&') {
            if (sprefix(s + i, "&lt;")) { s[k++] = '<'; i += 4; continue; }
            if (sprefix(s + i, "&gt;")) { s[k++] = '>'; i += 4; continue; }
            if (sprefix(s + i, "&amp;")) { s[k++] = '&'; i += 5; continue; }
            if (sprefix(s + i, "&quot;")) { s[k++] = '"'; i += 6; continue; }
        }
        s[k++] = s[i++];
    }
    s[k] = 0;
}

/* загрузить файл и получить строку вложения «photo…» / «doc…»; asType: 0 — фото, 1 — голосовое, 2 — обычный документ */
static int hmvk_attach(const char* tok, const char* peer, int asType, const u8* data, unsigned long len,
                       char* attach, unsigned acap, char* resp, char* err, unsigned ecap) {
    char q[256], owner[24], id[24], key[96], srv[24], hash[128]; Buf b; int ve = 0, ok = 0;
    char *url = (char*)malloc(2048), *big = NULL, *form = NULL;
    if (!url) { hmvk_set(err, ecap, "мало памяти", NULL); return 0; }
    b_init(&b, q, sizeof q);
    if (asType) hmvk_param(&b, "type", asType == 1 ? "audio_message" : "doc");
    hmvk_param(&b, "peer_id", peer);
    if (!hmvk_api(tok, asType ? "docs.getMessagesUploadServer" : "photos.getMessagesUploadServer", q, resp, err, ecap, &ve)) goto out;
    if (!hmvk_str(resp, "upload_url", url, 2048)) { hmvk_set(err, ecap, "VK не дал адрес загрузки", NULL); goto out; }
    if (!hmvk_upload(url, asType ? "file" : "photo", asType ? "voice.ogg" : "screen.png", asType ? "audio/ogg" : "image/png", data, len, resp, err, ecap)) goto out;
    big = (char*)malloc(32768); form = (char*)malloc(100000);
    if (!big || !form) { hmvk_set(err, ecap, "мало памяти", NULL); goto out; }
    b_init(&b, form, 100000);
    if (asType) {
        if (!hmvk_str(resp, "file", big, 32768) || !big[0]) { hmvk_set(err, ecap, "VK не принял файл: ", resp); goto out; }
        hmvk_param(&b, "file", big);
        if (!hmvk_api(tok, "docs.save", form, resp, err, ecap, &ve)) goto out;
    } else {
        if (!hmvk_str(resp, "photo", big, 32768) || !big[0] || seq(big, "[]") ||
            !hmvk_num(resp, "server", srv, sizeof srv) || !hmvk_str(resp, "hash", hash, sizeof hash)) { hmvk_set(err, ecap, "VK не принял картинку: ", resp); goto out; }
        hmvk_param(&b, "server", srv); hmvk_param(&b, "photo", big); hmvk_param(&b, "hash", hash);
        if (!hmvk_api(tok, "photos.saveMessagesPhoto", form, resp, err, ecap, &ve)) goto out;
    }
    if (!hmvk_num(resp, "owner_id", owner, sizeof owner) || !hmvk_num(resp, "id", id, sizeof id)) { hmvk_set(err, ecap, "VK не вернул id файла", NULL); goto out; }
    hmvk_str(resp, "access_key", key, sizeof key);
    b_init(&b, attach, acap); b_s(&b, asType ? "doc" : "photo"); b_s(&b, owner); b_ch(&b, '_'); b_s(&b, id);
    if (key[0]) { b_ch(&b, '_'); b_s(&b, key); }
    ok = 1;
out:
    free(url); free(big); free(form);
    return ok;
}

/*
 * Главный вход. token — «vk1.…@peer_id». voice: 0 — PNG-картинка, 1 — Ogg/Opus голосовым.
 * kb — клавиатура уже в формате VK (её переводит VK.js) или пусто. editCmid > 0 — заменить вложение в этом сообщении.
 * outCmid — номер сообщения в диалоге. Возвращает 200 при успехе, иначе 0 (причина в err).
 */
static int hmvk_send(const char* token, int voice, const u8* data, unsigned long len, const char* caption, const char* kb,
                     long editCmid, long* outCmid, char* err, unsigned ecap) {
    char tok[HMVK_TOK_MAX], peer[24], attach[200], rnd[24]; Buf b; unsigned i, k = 0; int ve = 0, ok = 0;
    static volatile int seqNo;
    char *resp, *form; unsigned long fcap;
    for (i = 0; token[i] && token[i] != '@' && i < sizeof tok - 1; i++) tok[i] = token[i];
    tok[i] = 0;
    if (token[i] == '@') for (i++; token[i] >= '0' && token[i] <= '9' && k < sizeof peer - 1; i++) peer[k++] = token[i];
    peer[k] = 0;
    if (!peer[0]) { hmvk_set(err, ecap, "VK: не задан peer_id (токен@peer_id)", NULL); return 0; }
    fcap = (unsigned long)(slen(caption) + slen(kb)) * 3 + 1024;
    resp = (char*)malloc(HMVK_RESP); form = (char*)malloc(fcap);
    if (!resp || !form) { hmvk_set(err, ecap, "мало памяти", NULL); goto out; }
    if (!hmvk_attach(tok, peer, voice ? 1 : 0, data, len, attach, sizeof attach, resp, err, ecap)) {
        /* голосовым не приняли — отправляем обычным файлом, чтобы реплика не пропала (если нет прав, причина останется в err) */
        if (!voice || !hmvk_attach(tok, peer, 2, data, len, attach, sizeof attach, resp, err, ecap)) goto out;
    }
    for (;;) {
        b_init(&b, form, (unsigned)fcap);
        if (editCmid > 0) {
            char num[24]; Buf n; b_init(&n, num, sizeof num); b_int(&n, editCmid);
            hmvk_param(&b, "peer_id", peer); hmvk_param(&b, "conversation_message_id", num);
        } else {
            Buf n; b_init(&n, rnd, sizeof rnd);
            b_int(&n, (long)((time(NULL) % 2000000L) * 1000L + (__atomic_add_fetch(&seqNo, 1, __ATOMIC_RELAXED) % 1000)));
            hmvk_param(&b, "peer_ids", peer); hmvk_param(&b, "random_id", rnd); hmvk_param(&b, "disable_mentions", "1");
        }
        hmvk_param(&b, "message", caption); hmvk_param(&b, "attachment", attach); hmvk_param(&b, "dont_parse_links", "1");
        if (kb && kb[0]) hmvk_param(&b, "keyboard", kb);
        else if (editCmid > 0) hmvk_param(&b, "keyboard", "{\"inline\":true,\"buttons\":[]}");
        ok = hmvk_api(tok, editCmid > 0 ? "messages.edit" : "messages.send", form, resp, err, ecap, &ve);
        if (!ok && (ve == 911 || ve == 912) && kb && kb[0]) { dlog2("vk: кнопки не приняты, шлю без них: ", err); kb = ""; continue; }
        break;
    }
    if (ok) {
        char num[24]; const char* p; long v = 0;
        if (editCmid > 0) v = editCmid;
        else if (hmvk_num(resp, "conversation_message_id", num, sizeof num)) for (p = num; *p >= '0' && *p <= '9'; p++) v = v * 10 + (*p - '0');
        if (outCmid) *outCmid = v;
    } else if (editCmid > 0 && ve) {                          /* Screen.js по этим словам понимает, что править нельзя, и шлёт новым фото */
        char t[300]; hmvk_set(t, sizeof t, "message can't be edited: ", err); hmvk_set(err, ecap, t, NULL);
    }
out:
    free(resp); free(form);
    return ok ? 200 : 0;
}

/*
 * hm_ds.h — отправка снимков и голосовых в Discord. Подключают hassle_screen.c и hassle_voice.c.
 * Это не мод (расширение .h — build_konstt.py отдельно его не собирает).
 *
 * Discord включается сам: если токен от скрипта начинается с «ds.». Формат: ds.ТОКЕН_БОТА@ID_КАНАЛА
 * (ID канала подставляет DS.js). Боту в канале нужны права «Прикреплять файлы» и «Отправлять голосовые сообщения».
 *
 *   Фото:     POST /channels/{канал}/messages (multipart); замена картинки — PATCH того же сообщения.
 *   Голосовое: /attachments → PUT файла → сообщение с флагом 8192. У такого сообщения не может быть ни текста,
 *              ни кнопок, поэтому подпись с кнопками уходит следом отдельным сообщением.
 *              Не вышло — один файл voice.ogg с подписью и кнопками.
 *
 * ID сообщений Discord не влезают в long, поэтому везде строки. Токен в журнал не пишется.
 * Все вызовы блокирующие — звать только из своих фоновых потоков.
 */
#pragma once
#include "hm_vk.h"                          /* JNI-типы, разбор строк JSON, malloc */

#define HMDS_API  "https://discord.com/api/v10"
#define HMDS_ID   24                        /* snowflake: до 20 цифр */

static int hmds_is_token(const char* t) { return t && sprefix(t, "ds."); }

/* ───────────── HTTP(S) через java.net.HttpURLConnection ───────────── */
/* HTTP-код; 0 — сбой до ответа (причина в err); -1 — система не умеет этот метод (PATCH) */
#ifndef HMDS_HTTP_STUB
static int hmds_http(const char* method, const char* url, const char* auth, const char* ctype,
                     const u8* body, unsigned long total, char* resp, unsigned cap, char* err, unsigned ecap) {
    void *vm, *env = NULL, *cURL, *cConn, *cHttp, *cOS, *cIS, *jurl, *conn, *os, *in = NULL, *arr;
    void *mNew, *mOpen, *mCT, *mRT, *mDoOut, *mProp, *mGetOut, *mMeth, *mFix, *mCode, *mErr, *mGetIn, *mDisc, *mWrite, *mFlush, *mClose, *mRead, *mIClose;
    int attached = 0, rc, code = 0; unsigned long sent = 0; unsigned rn = 0;
    vkj_find_t FindClass; vkj_mid_t GetMid; vkj_callo_t CallObj; vkj_calli_t CallInt; vkj_callv_t CallVoid; vkj_str_t Str;
#define DSJ_FAIL(m) do { hmvk_set(err, ecap, m, NULL); code = 0; goto out; } while (0)
    resp[0] = 0;
    vm = vkj_get_vm(); if (!vm) { hmvk_set(err, ecap, "нет JavaVM", NULL); return 0; }
    rc = VKJV(vm, vkj_getenv_t, 6)(vm, &env, 0x00010006);
    if (rc == -2) { if (VKJV(vm, vkj_attach_t, 4)(vm, &env, NULL) != 0 || !env) { hmvk_set(err, ecap, "AttachCurrentThread не удался", NULL); return 0; } attached = 1; }
    else if (rc != 0 || !env) { hmvk_set(err, ecap, "GetEnv не удался", NULL); return 0; }
    FindClass = VKJ(env, vkj_find_t, 6); GetMid = VKJ(env, vkj_mid_t, 33); Str = VKJ(env, vkj_str_t, 167);
    CallObj = VKJ(env, vkj_callo_t, 34); CallInt = VKJ(env, vkj_calli_t, 49); CallVoid = VKJ(env, vkj_callv_t, 61);
    cURL = FindClass(env, "java/net/URL"); cConn = FindClass(env, "java/net/URLConnection"); cHttp = FindClass(env, "java/net/HttpURLConnection");
    cOS = FindClass(env, "java/io/OutputStream"); cIS = FindClass(env, "java/io/InputStream");
    if (!cURL || !cConn || !cHttp || !cOS || !cIS || !vkj_clean(env)) DSJ_FAIL("нет классов java.net / java.io");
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
        DSJ_FAIL("не нашлись методы Java");
    jurl = VKJ(env, vkj_newobj_t, 28)(env, cURL, mNew, Str(env, url)); if (!jurl || !vkj_clean(env)) DSJ_FAIL("плохой адрес");
    conn = CallObj(env, jurl, mOpen); if (!conn || !vkj_clean(env)) DSJ_FAIL("openConnection не удался");
    CallVoid(env, conn, mCT, 15000); CallVoid(env, conn, mRT, 60000); if (!vkj_clean(env)) DSJ_FAIL("таймауты");
    CallVoid(env, conn, mMeth, Str(env, method)); if (!vkj_clean(env)) { code = -1; hmvk_set(err, ecap, "нет метода ", method); goto out; }
    if (auth) {   /* Discord требует свой User-Agent: с «Dalvik/…» запрос могут отклонить */
        CallVoid(env, conn, mProp, Str(env, "Authorization"), Str(env, auth));
        CallVoid(env, conn, mProp, Str(env, "User-Agent"), Str(env, "DiscordBot (https://github.com/BensonZahar/Hud.js, 1.0)"));
    }
    CallVoid(env, conn, mProp, Str(env, "Content-Type"), Str(env, ctype));
    CallVoid(env, conn, mDoOut, 1); if (!vkj_clean(env)) DSJ_FAIL("заголовки запроса");
    CallVoid(env, conn, mFix, (int)total); if (!vkj_clean(env)) DSJ_FAIL("setFixedLengthStreamingMode");
    os = CallObj(env, conn, mGetOut); if (!os || !vkj_clean(env)) DSJ_FAIL("нет соединения с Discord (включён ли обход?)");
    arr = VKJ(env, vkj_newarr_t, 176)(env, 65536); if (!arr) DSJ_FAIL("NewByteArray");
    while (sent < total) {
        unsigned long n = total - sent < 65536 ? total - sent : 65536;
        VKJ(env, vkj_setreg_t, 208)(env, arr, 0, (int)n, (const signed char*)(body + sent));
        CallVoid(env, os, mWrite, arr, 0, (int)n);
        if (!vkj_clean(env)) DSJ_FAIL("обрыв при отправке данных");
        sent += n;
    }
    CallVoid(env, os, mFlush); CallVoid(env, os, mClose); if (!vkj_clean(env)) DSJ_FAIL("обрыв при завершении отправки");
    code = CallInt(env, conn, mCode); if (!vkj_clean(env)) DSJ_FAIL("нет ответа от Discord");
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
out:
    if (attached) VKJV(vm, vkj_detach_t, 5)(vm);
    return code;
#undef DSJ_FAIL
}
#endif

/* ───────────── разбор ответа ───────────── */
/* строковое поле ВЕРХНЕГО уровня: в сообщении Discord «id» есть и у вложений, и у автора — нужен именно свой */
static int hmds_top_str(const char* js, const char* key, char* out, unsigned cap) {
    unsigned kl = slen(key); int depth = 0;
    out[0] = 0;
    while (*js) {
        if (*js == '{' || *js == '[') depth++;
        else if (*js == '}' || *js == ']') depth--;
        else if (*js == '"') {
            const char* s = ++js;
            while (*js && *js != '"') { if (*js == '\\' && js[1]) js++; js++; }
            if (!*js) return 0;
            if (depth == 1 && (unsigned)(js - s) == kl && sprefix(s, key)) {
                const char* v = js + 1; unsigned k = 0;
                while (*v == ' ') v++;
                if (*v == ':') {
                    for (v++; *v == ' '; v++) {}
                    if (*v != '"') return 0;
                    for (v++; *v && *v != '"' && k + 1 < cap; v++) out[k++] = *v;
                    out[k] = 0; return k > 0;
                }
            }
        }
        js++;
    }
    return 0;
}

/* retry_after: секунды (дробные) → целые с округлением вверх */
static int hmds_retry(const char* resp) {
    const char* p = hmvk_find(resp, "retry_after"); int v = 0;
    if (p) while (*p >= '0' && *p <= '9' && v < 1000) v = v * 10 + (*p++ - '0');
    return v + 1 > 30 ? 30 : v + 1;
}

static void hmds_error(int code, const char* resp, char* err, unsigned ecap) {
    Buf b; char msg[160], num[12]; const char* p = hmvk_find(resp, "code"); unsigned k = 0;
    if (code <= 0) return;                                  /* причину уже записал hmds_http */
    while (p && *p >= '0' && *p <= '9' && k + 1 < sizeof num) num[k++] = *p++;
    num[k] = 0;
    hmvk_str(resp, "message", msg, sizeof msg);
    b_init(&b, err, ecap);
    if (seq(num, "10008")) b_s(&b, "message to edit not found: ");     /* по этим словам Screen.js шлёт новое фото */
    b_s(&b, "Discord "); b_int(&b, code); if (num[0]) { b_s(&b, "/"); b_s(&b, num); }
    if (msg[0]) { b_s(&b, ": "); b_s(&b, msg); }
}

/* запрос к API с повтором при 429. 1 — успех */
static int hmds_call(const char* bot, const char* method, const char* url, const char* ctype,
                     const u8* body, unsigned long len, char* resp, int* pcode, char* err, unsigned ecap) {
    char auth[HMVK_TOK_MAX + 8]; Buf b; int att, code = 0;
    b_init(&b, auth, sizeof auth); b_s(&b, "Bot "); b_s(&b, bot);
    for (att = 0; att < 3; att++) {
        code = hmds_http(method, url, auth, ctype, body, len, resp, HMVK_RESP, err, ecap);
        if (code != 429) break;
        {   int w = hmds_retry(resp); dlog_i("discord: 429, жду секунд: ", w); while (w-- > 0) usleep(1000000); }
    }
    if (pcode) *pcode = code;
    if (code >= 200 && code < 300) return 1;
    hmds_error(code, resp, err, ecap);
    return 0;
}

/* ───────────── подпись: HTML Telegram → разметка Discord → строка JSON ───────────── */
static void hmds_caption(const char* html, char* out, unsigned cap) {
    Buf b; b_init(&b, out, cap);
    while (html && *html) {
        char c = *html;
        if (c == '<') {
            if (sprefix(html, "<b>") || sprefix(html, "</b>")) b_s(&b, "**");
            while (*html && *html != '>') html++;
            if (*html) html++;
            continue;
        }
        if (c == '&') {
            if (sprefix(html, "&lt;"))   { c = '<'; html += 3; }
            else if (sprefix(html, "&gt;"))   { c = '>'; html += 3; }
            else if (sprefix(html, "&amp;"))  { c = '&'; html += 4; }
            else if (sprefix(html, "&quot;")) { c = '"'; html += 5; }
        }
        if (c == '*' || c == '_' || c == '~' || c == '`' || c == '|' || c == '\\') b_ch(&b, '\\');   /* ники вида Имя_Фамилия */
        b_ch(&b, c);
        html++;
    }
}
static void hmds_jstr(Buf* b, const char* s) {
    b_ch(b, '"');
    for (; s && *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') { b_ch(b, '\\'); b_ch(b, (char)c); }
        else if (c == '\n') b_s(b, "\\n");
        else if (c >= 32) b_ch(b, (char)c);
    }
    b_ch(b, '"');
}
/* "content":…,"components":[…],"allowed_mentions":… — без внешних скобок.
   kb — {"components":[…]} от DS.js или пусто (тогда кнопки убираются). */
static void hmds_fields(Buf* b, const char* caption, const char* kb) {
    char md[1600]; unsigned i, n = slen(kb);
    hmds_caption(caption, md, sizeof md);
    b_s(b, "\"content\":"); hmds_jstr(b, md);
    if (n > 2 && kb[0] == '{' && kb[n - 1] == '}') { b_ch(b, ','); for (i = 1; i + 1 < n; i++) b_ch(b, kb[i]); }
    else b_s(b, ",\"components\":[]");
    b_s(b, ",\"allowed_mentions\":{\"parse\":[]}");
}

/* «ds.ТОКЕН@КАНАЛ» → токен бота и канал */
static int hmds_split(const char* token, char* bot, unsigned bcap, char* chan, unsigned ccap) {
    unsigned i, k = 0, n = 0;
    if (!hmds_is_token(token)) return 0;
    for (i = 3; token[i] && token[i] != '@' && n + 1 < bcap; i++) bot[n++] = token[i];
    bot[n] = 0;
    if (token[i] == '@') for (i++; token[i] >= '0' && token[i] <= '9' && k + 1 < ccap; i++) chan[k++] = token[i];
    chan[k] = 0;
    return n > 0 && k > 0;
}
static void hmds_msgurl(char* url, unsigned cap, const char* chan, const char* mid) {
    Buf b; b_init(&b, url, cap); b_s(&b, HMDS_API "/channels/"); b_s(&b, chan); b_s(&b, "/messages");
    if (mid && mid[0]) { b_ch(&b, '/'); b_s(&b, mid); }
}

/* сообщение с одним файлом (multipart); editMid не пуст — заменить в нём файл, подпись и кнопки */
static int hmds_file(const char* bot, const char* chan, const char* filename, const char* mime, const u8* data, unsigned long len,
                     const char* caption, const char* kb, const char* editMid, char* outMid, char* resp, int* pcode, char* err, unsigned ecap) {
    static const char bnd[] = "----hassleDS4b81e6c2f0";
    char url[160], ct[96]; Buf b; unsigned long off, head = (unsigned long)slen(kb) + 4096;
    u8* body = (u8*)malloc(len + head + 128); int ok;
    if (!body) { hmvk_set(err, ecap, "мало памяти", NULL); return 0; }
    b_init(&b, (char*)body, (unsigned)head);
    b_s(&b, "--"); b_s(&b, bnd);
    b_s(&b, "\r\nContent-Disposition: form-data; name=\"payload_json\"\r\nContent-Type: application/json\r\n\r\n{");
    hmds_fields(&b, caption, kb);
    b_s(&b, ",\"attachments\":[{\"id\":0,\"filename\":\""); b_s(&b, filename); b_s(&b, "\"}]}\r\n--"); b_s(&b, bnd);
    b_s(&b, "\r\nContent-Disposition: form-data; name=\"files[0]\"; filename=\""); b_s(&b, filename);
    b_s(&b, "\"\r\nContent-Type: "); b_s(&b, mime); b_s(&b, "\r\n\r\n");
    off = b.n;
    memcpy(body + off, data, len); off += len;
    b_init(&b, (char*)body + off, 128); b_s(&b, "\r\n--"); b_s(&b, bnd); b_s(&b, "--\r\n");
    off += b.n;
    b_init(&b, ct, sizeof ct); b_s(&b, "multipart/form-data; boundary="); b_s(&b, bnd);
    hmds_msgurl(url, sizeof url, chan, editMid);
    ok = hmds_call(bot, editMid && editMid[0] ? "PATCH" : "POST", url, ct, body, off, resp, pcode, err, ecap);
    if (ok && outMid) hmds_top_str(resp, "id", outMid, HMDS_ID);
    free(body);
    return ok;
}

/*
 * Снимок. editMid — пусто или ID сообщения, в котором заменить картинку. outMid — ID сообщения.
 * Возвращает 200 при успехе, иначе HTTP-код или 0 (причина в err).
 */
static int hmds_screen(const char* token, const u8* png, unsigned long len, const char* caption, const char* kb,
                       const char* editMid, char* outMid, char* err, unsigned ecap) {
    char bot[HMVK_TOK_MAX], chan[HMDS_ID]; char* resp; int ok, code = 0;
    outMid[0] = 0;
    if (!hmds_split(token, bot, sizeof bot, chan, sizeof chan)) { hmvk_set(err, ecap, "Discord: в токене нет канала (обновите DS.js)", NULL); return 0; }
    resp = (char*)malloc(HMVK_RESP); if (!resp) { hmvk_set(err, ecap, "мало памяти", NULL); return 0; }
    ok = hmds_file(bot, chan, "screen.png", "image/png", png, len, caption, kb, editMid, outMid, resp, &code, err, ecap);
    if (!ok && code == 400 && kb[0]) { dlog2("discord: 400 с кнопками, шлю без них: ", err); ok = hmds_file(bot, chan, "screen.png", "image/png", png, len, caption, "", editMid, outMid, resp, &code, err, ecap); }
    if (!ok && code == -1 && editMid && editMid[0]) { char t[200]; hmvk_set(t, sizeof t, "message can't be edited: ", err); hmvk_set(err, ecap, t, NULL); }
    free(resp);
    return ok ? 200 : code > 0 ? code : 0;
}

/* ───────────── волна голосового ─────────────
   Декодера Opus тут нет; при переменном битрейте тихие пакеты маленькие, громкие большие — по их размерам и рисуем. */
#define HMDS_WAVE 64
static int hmds_packets(const u8* d, unsigned long len, unsigned* bucket, unsigned* cnt, unsigned total) {
    unsigned long p = 0; unsigned sz = 0; int n = 0;
    while (p + 27 <= len && d[p] == 'O' && d[p + 1] == 'g' && d[p + 2] == 'g' && d[p + 3] == 'S') {
        unsigned segs = d[p + 26], i; unsigned long body = 0;
        if (p + 27 + segs > len) break;
        for (i = 0; i < segs; i++) {
            unsigned l = d[p + 27 + i]; sz += l; body += l;
            if (l < 255) {
                if (n >= 2 && bucket && total) { unsigned q = (unsigned)(n - 2) * HMDS_WAVE / total; if (q < HMDS_WAVE) { bucket[q] += sz; cnt[q]++; } }   /* 0 и 1 — заголовки Opus */
                n++; sz = 0;
            }
        }
        p += 27 + segs + body;
    }
    return n > 2 ? n - 2 : 0;
}
static void hmds_waveform(const u8* d, unsigned long len, char* out) {
    static const char a[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    unsigned bucket[HMDS_WAVE], cnt[HMDS_WAVE], i, n = 0, max = 0, k = 0; u8 w[HMDS_WAVE];
    unsigned total = (unsigned)hmds_packets(d, len, NULL, NULL, 0);
    for (i = 0; i < HMDS_WAVE; i++) { bucket[i] = 0; cnt[i] = 0; }
    hmds_packets(d, len, bucket, cnt, total);
    for (i = 0; i < HMDS_WAVE; i++) if (cnt[i]) { bucket[n] = bucket[i] / cnt[i]; if (bucket[n] > max) max = bucket[n]; n++; }
    if (!n) { n = 1; w[0] = 0; }
    else for (i = 0; i < n; i++) w[i] = (u8)(max ? bucket[i] * 255u / max : 0);
    for (i = 0; i < n; i += 3) {
        unsigned v = (unsigned)w[i] << 16 | (i + 1 < n ? (unsigned)w[i + 1] << 8 : 0) | (i + 2 < n ? w[i + 2] : 0);
        out[k++] = a[v >> 18]; out[k++] = a[(v >> 12) & 63];
        out[k++] = i + 1 < n ? a[(v >> 6) & 63] : '='; out[k++] = i + 2 < n ? a[v & 63] : '=';
    }
    out[k] = 0;
}

/* настоящее голосовое: три запроса. 1 — отправлено, ID в vid */
static int hmds_voice_bubble(const char* bot, const char* chan, const u8* ogg, unsigned long len, int durMs,
                             char* vid, char* resp, char* err, unsigned ecap) {
    char url[160], wave[HMDS_WAVE * 2], js[512]; Buf b; int code = 0, ok = 0;
    char *up = (char*)malloc(2048), *name = (char*)malloc(1024), *msg = (char*)malloc(2048);
    if (!up || !name || !msg) { hmvk_set(err, ecap, "мало памяти", NULL); goto out; }
    b_init(&b, js, sizeof js); b_s(&b, "{\"files\":[{\"id\":\"0\",\"filename\":\"voice-message.ogg\",\"file_size\":"); b_int(&b, (long)len); b_s(&b, "}]}");
    b_init(&b, url, sizeof url); b_s(&b, HMDS_API "/channels/"); b_s(&b, chan); b_s(&b, "/attachments");
    if (!hmds_call(bot, "POST", url, "application/json", (const u8*)js, slen(js), resp, &code, err, ecap)) goto out;
    if (!hmvk_str(resp, "upload_url", up, 2048) || !hmvk_str(resp, "upload_filename", name, 1024)) { hmvk_set(err, ecap, "Discord не дал адрес загрузки", NULL); goto out; }
    code = hmds_http("PUT", up, NULL, "audio/ogg", ogg, len, resp, HMVK_RESP, err, ecap);   /* адрес уже с подписью — токен сюда не нужен */
    if (code < 200 || code >= 300) { if (code > 0) { Buf e; b_init(&e, err, ecap); b_s(&e, "загрузка файла: HTTP "); b_int(&e, code); } goto out; }
    hmds_waveform(ogg, len, wave);
    b_init(&b, msg, 2048);
    b_s(&b, "{\"flags\":8192,\"attachments\":[{\"id\":\"0\",\"filename\":\"voice-message.ogg\",\"uploaded_filename\":"); hmds_jstr(&b, name);
    b_s(&b, ",\"duration_secs\":"); b_int(&b, durMs / 1000); b_ch(&b, '.'); b_int(&b, (durMs % 1000) / 100);
    b_s(&b, ",\"waveform\":\""); b_s(&b, wave); b_s(&b, "\"}]}");
    hmds_msgurl(url, sizeof url, chan, NULL);
    if (!hmds_call(bot, "POST", url, "application/json", (const u8*)msg, b.n, resp, &code, err, ecap)) goto out;
    hmds_top_str(resp, "id", vid, HMDS_ID);
    ok = 1;
out:
    free(up); free(name); free(msg);
    return ok;
}

/* Голосовое целиком. 200 — ушло, иначе 0 (причина в err) */
static int hmds_voice(const char* token, const u8* ogg, unsigned long len, int durMs, const char* caption, const char* kb,
                      char* err, unsigned ecap) {
    char bot[HMVK_TOK_MAX], chan[HMDS_ID], vid[HMDS_ID], url[160]; char *resp, *js = NULL; Buf b; int ok = 0, code = 0, att;
    vid[0] = 0;
    if (!hmds_split(token, bot, sizeof bot, chan, sizeof chan)) { hmvk_set(err, ecap, "Discord: в токене нет канала (обновите DS.js)", NULL); return 0; }
    resp = (char*)malloc(HMVK_RESP); if (!resp) { hmvk_set(err, ecap, "мало памяти", NULL); return 0; }
    if (!hmds_voice_bubble(bot, chan, ogg, len, durMs, vid, resp, err, ecap)) {
        dlog2("discord: голосовым не вышло, шлю файлом: ", err);
        ok = hmds_file(bot, chan, "voice.ogg", "audio/ogg", ogg, len, caption, kb, NULL, NULL, resp, &code, err, ecap);
        if (!ok && code == 400 && kb[0]) ok = hmds_file(bot, chan, "voice.ogg", "audio/ogg", ogg, len, caption, "", NULL, NULL, resp, &code, err, ecap);
        goto out;
    }
    js = (char*)malloc((unsigned long)slen(kb) + 4096); if (!js) { hmvk_set(err, ecap, "мало памяти", NULL); goto out; }
    hmds_msgurl(url, sizeof url, chan, NULL);
    for (att = 0; att < 2 && !ok; att++) {                     /* вторая попытка — без кнопок */
        const char* k = att ? "" : kb;
        b_init(&b, js, slen(kb) + 4096);
        b_ch(&b, '{'); hmds_fields(&b, caption, k);
        b_s(&b, ",\"flags\":4096");                            /* без второго уведомления: о голосовом уже пришло */
        if (vid[0]) { b_s(&b, ",\"message_reference\":{\"message_id\":\""); b_s(&b, vid); b_s(&b, "\",\"fail_if_not_exists\":false}"); }
        b_ch(&b, '}');
        ok = hmds_call(bot, "POST", url, "application/json", (const u8*)js, b.n, resp, &code, err, ecap);
        if (!ok && code != 400) break;
    }
out:
    free(resp); free(js);
    return ok ? 200 : 0;
}

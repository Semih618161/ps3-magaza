/* USB'deki linkler.txt dosyasini sirayla indirir.
   Foto/video/muzik: https linki. PKG: yalnizca GitHub release linki. */
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/process.h>
#include <sysmodule/sysmodule.h>
#include <net/net.h>
#include <curl/curl.h>
#include <ctype.h>
#include <malloc.h>
#include <unistd.h>
#include <rsx/rsx.h>
#include <sysutil/video.h>
#include <sysutil/sysutil.h>
#include <io/pad.h>

SYS_PROCESS_PARAM(1001, 0x100000);

static int uzanti(const char *url, const char *ext) {
    size_t a = strlen(url), b = strlen(ext);
    return a > b && !strcasecmp(url + a - b, ext);
}

static int izinli(const char *url) {
    if (strncmp(url, "https://", 8) || strstr(url, "..")) return 0;
    if (uzanti(url, ".pkg"))
        return !strncmp(url, "https://github.com/", 19) &&
               (strstr(url, "/releases/download/") ||
                strstr(url, "/releases/latest/download/"));
    return uzanti(url, ".jpg") || uzanti(url, ".jpeg") || uzanti(url, ".png") ||
           uzanti(url, ".mp4") || uzanti(url, ".mp3");
}


/* 5x7 yazi tipi, ASCII 32-90 */
static const unsigned long long FONT[59] = {
0x0000000000,0x00005F0000,0x0007000700,0x147F147F14,0x242A7F2A12,0x2313086462,0x3649552250,0x0005030000,
0x001C224100,0x0041221C00,0x14083E0814,0x08083E0808,0x0050300000,0x0808080808,0x0060600000,0x2010080402,
0x3E5149453E,0x00427F4000,0x4261514946,0x2141454B31,0x1814127F10,0x2745454539,0x3C4A494930,0x0171090503,
0x3649494936,0x064949291E,0x0036360000,0x0056360000,0x0814224100,0x1414141414,0x0041221408,0x0201510906,
0x324979413E,0x7E1111117E,0x7F49494936,0x3E41414122,0x7F4141221C,0x7F49494941,0x7F09090901,0x3E4149497A,
0x7F0808087F,0x00417F4100,0x2040413F01,0x7F08142241,0x7F40404040,0x7F020C027F,0x7F0408107F,0x3E4141413E,
0x7F09090906,0x3E4151215E,0x7F09192946,0x4649494931,0x01017F0101,0x3F4040403F,0x1F2040201F,0x3F4038403F,
0x6314081463,0x0708700807,0x6151494543};

static gcmContextData *ctx;
static u32 *fb[2], ofs[2], W, H;
static int aktif, calis = 1;

static void olay(u64 durum, u64 p, void *u) { if (durum == SYSUTIL_EXIT_GAME) calis = 0; }

static void ekran_ac(void) {
    videoState st; videoResolution res; videoConfiguration cfg;
    void *host = memalign(1024 * 1024, 1024 * 1024);
    ctx = rsxInit(0x10000, 1024 * 1024, host);
    videoGetState(0, 0, &st);
    videoGetResolution(st.displayMode.resolution, &res);
    W = res.width; H = res.height;
    memset(&cfg, 0, sizeof cfg);
    cfg.resolution = st.displayMode.resolution;
    cfg.format = VIDEO_BUFFER_FORMAT_XRGB;
    cfg.aspect = st.displayMode.aspect;
    cfg.pitch = W * 4;
    videoConfigure(0, &cfg, NULL, 0);
    gcmSetFlipMode(GCM_FLIP_VSYNC);
    for (int i = 0; i < 2; i++) {
        fb[i] = rsxMemalign(64, W * H * 4);
        rsxAddressToOffset(fb[i], &ofs[i]);
        gcmSetDisplayBuffer(i, ofs[i], W * 4, W, H);
    }
    gcmResetFlipStatus();
}

static void goster(void) {
    gcmSetFlip(ctx, aktif);
    rsxFlushBuffer(ctx);
    gcmSetWaitFlip(ctx);
    while (gcmGetFlipStatus() != 0) usleep(200);
    gcmResetFlipStatus();
    aktif ^= 1;
}

static void yaz(int sutun, int satir, u32 renk, const char *m) {
    int o = H / 240, x = (sutun * 6 + 20) * o, y = (satir * 11 + 16) * o;
    for (; *m && x + 6 * o < (int)W; m++, x += 6 * o) {
        int k = toupper((unsigned char)*m);
        if (k < 32 || k > 90) k = k == '_' ? '-' : '?';
        for (int i = 0; i < 5; i++)
            for (int j = 0; j < 7; j++)
                if (FONT[k - 32] >> ((4 - i) * 8 + j) & 1)
                    for (int a = 0; a < o * o; a++)
                        fb[aktif][(y + j * o + a / o) * W + x + i * o + a % o] = renk;
    }
}

#define BEYAZ 0xFFFFFF
#define SARI  0xFFD040

static char linkler[50][512], gecmis[14][80], durum[80] = "HAZIR";
static int sirada[50], adet, gecmis_adet, sekme, imlec, su_an = -1, iptal;
static char usb[32];
static const char *ad(const char *u) { const char *p = strrchr(u, '/'); return p ? p + 1 : u; }

static void ciz(int yuzde) {
    char m[120];
    memset(fb[aktif], 0, W * H * 4);
    yaz(0, 0, sekme == 0 ? SARI : BEYAZ, "LINKLER");
    yaz(12, 0, sekme == 1 ? SARI : BEYAZ, "INDIRMELER");
    yaz(27, 0, sekme == 2 ? SARI : BEYAZ, "GECMIS");
    if (sekme == 0) {
        int bas = imlec < 13 ? 0 : imlec - 12;
        for (int i = bas; i < adet && i < bas + 13; i++) {
            snprintf(m, sizeof m, "%c [%c] %.55s", i == imlec ? '>' : ' ', sirada[i] ? 'X' : ' ', ad(linkler[i]));
            yaz(0, 2 + i - bas, i == imlec ? SARI : BEYAZ, m);
        }
    } else if (sekme == 1) {
        int r = 2;
        for (int i = 0; i < adet && r < 15; i++) {
            if (!sirada[i]) continue;
            if (i == su_an) snprintf(m, sizeof m, "%%%d %.55s", yuzde, ad(linkler[i]));
            else snprintf(m, sizeof m, "SIRADA %.55s", ad(linkler[i]));
            yaz(0, r++, i == su_an ? SARI : BEYAZ, m);
        }
    } else {
        for (int i = 0; i < gecmis_adet; i++) yaz(0, 2 + i, BEYAZ, gecmis[i]);
    }
    yaz(0, 16, SARI, durum);
    yaz(0, 17, BEYAZ, su_an < 0 ? "L1/R1:BOLUM  X:SEC  START:INDIR  O:CIK" : "O:IPTAL");
    goster();
}

static void ekle(const char *s) {
    if (gecmis_adet == 14) memmove(gecmis[0], gecmis[1], sizeof gecmis - sizeof gecmis[0]), gecmis_adet--;
    snprintf(gecmis[gecmis_adet++], 80, "%s", s);
}

/* Yeni basilan tuslari verir */
static int tuslar(void) {
    static int eski;
    static padData p;
    padInfo bilgi;
    padData yeni;
    ioPadGetInfo(&bilgi);
    if (bilgi.status[0]) { ioPadGetData(0, &yeni); if (yeni.len) p = yeni; }
    int t = p.BTN_UP | p.BTN_DOWN << 1 | p.BTN_CROSS << 2 | p.BTN_START << 3 |
            p.BTN_CIRCLE << 4 | p.BTN_L1 << 5 | p.BTN_R1 << 6;
    int basilan = t & ~eski;
    eski = t;
    return basilan;
}

static int ilerleme(void *v, double toplam, double inen, double a, double b) {
    sysUtilCheckCallback();
    int t = tuslar();
    if (t & 16) iptal = 1;
    if (t & 32) sekme = (sekme + 2) % 3;
    if (t & 64) sekme = (sekme + 1) % 3;
    ciz(toplam > 0 ? (int)(inen * 100 / toplam) : 0);
    return iptal || !calis;
}

static int son_hata;

static int indir(const char *url, const char *hedef, const char *sertifika) {
    char gecici[600];
    snprintf(gecici, sizeof gecici, "%s.part", hedef);
    FILE *f = fopen(gecici, "wb");
    if (!f) return 0;
    CURL *c = curl_easy_init();
    if (!c) { fclose(f); return 0; }
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, f);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS, CURLPROTO_HTTPS);
    curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(c, CURLOPT_CAINFO, sertifika);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "usb-indirici/0.1");
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_PROGRESSFUNCTION, ilerleme);
    CURLcode r = curl_easy_perform(c);
    son_hata = r;
    curl_easy_cleanup(c);
    int ok = fclose(f) == 0 && r == CURLE_OK;
    if (ok) { remove(hedef); ok = rename(gecici, hedef) == 0; }
    if (!ok) remove(gecici);
    return ok;
}

int main(void) {
    char yol[600], sertifika[64], satir[512], m[600];
    FILE *f = NULL;
    ekran_ac();
    ioPadInit(7);
    sysUtilRegisterCallback(SYSUTIL_EVENT_SLOT0, olay, NULL);
    for (int i = 0; i < 8 && !f; i++) {
        snprintf(usb, sizeof usb, "/dev_usb00%d", i);
        snprintf(yol, sizeof yol, "%s/linkler.txt", usb);
        f = fopen(yol, "r");
    }
    if (f) {
        while (adet < 50 && fgets(satir, sizeof satir, f)) {
            satir[strcspn(satir, "\r\n")] = 0;
            if (izinli(satir)) strcpy(linkler[adet++], satir);
        }
        fclose(f);
    } else strcpy(durum, "USB'DE LINKLER.TXT YOK");

    snprintf(yol, sizeof yol, "%s/gecmis.txt", usb);
    if ((f = fopen(yol, "r"))) {
        while (fgets(satir, sizeof satir, f)) { satir[strcspn(satir, "\r\n")] = 0; ekle(satir); }
        fclose(f);
    }
    snprintf(sertifika, sizeof sertifika, "%s/cacert.pem", usb);
    snprintf(yol, sizeof yol, "%s/indirilen", usb);
    mkdir(yol, 0777);
    mkdir("/dev_hdd0/packages", 0777);
    sysModuleLoad(SYSMODULE_NET);
    netInitialize();
    curl_global_init(CURL_GLOBAL_ALL);

    while (calis) {
        sysUtilCheckCallback();
        int t = tuslar();
        if (t & 16) break;
        if (t & 32) sekme = (sekme + 2) % 3;
        if (t & 64) sekme = (sekme + 1) % 3;
        if (sekme == 0 && adet) {
            if (t & 1) imlec = (imlec + adet - 1) % adet;
            if (t & 2) imlec = (imlec + 1) % adet;
            if (t & 4) sirada[imlec] ^= 1;
        }
        if (t & 8) {
            sekme = 1;
            iptal = 0;
            for (int i = 0; i < adet && calis && !iptal; i++) {
                if (!sirada[i]) continue;
                su_an = i;
                strcpy(durum, "INDIRILIYOR");
                if (uzanti(linkler[i], ".pkg"))
                    snprintf(yol, sizeof yol, "/dev_hdd0/packages/%s", ad(linkler[i]));
                else
                    snprintf(yol, sizeof yol, "%s/indirilen/%s", usb, ad(linkler[i]));
                son_hata = 0;
                int ok = indir(linkler[i], yol, sertifika);
                snprintf(m, sizeof m, "%s %d %.60s", ok ? "TAMAM" : iptal ? "IPTAL" : "HATA", son_hata, ad(linkler[i]));
                ekle(m);
                snprintf(yol, sizeof yol, "%s/gecmis.txt", usb);
                if ((f = fopen(yol, "a"))) { fprintf(f, "%s\n", m); fclose(f); }
                snprintf(durum, sizeof durum, "%.70s", m);
                sirada[i] = 0;
            }
            su_an = -1;
        }
        ciz(0);
    }
    curl_global_cleanup();
    netDeinitialize();
    ioPadEnd();
    return 0;
}

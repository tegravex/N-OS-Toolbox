#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <algorithm>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <switch.h>
#include <curl/curl.h>
#include <jansson.h>
#include <archive.h>
#include <archive_entry.h>
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>

struct AppItem {
    std::string name, author, cat, desc, repo, match, zip_url, dir, check;
    bool installed = false;
};

using Apps = std::vector<AppItem>;
using Ints = std::vector<int>;
using Bytes = std::vector<u8>;

static const std::string kBruBase = std::string("https://") + "switch.cdn." + "fortheusers.org/";
static const std::string kApiBase = std::string("https://") + "api.github." + "com/repos/";
static constexpr const char *kVerFile = "sdmc:/atmosphere/version.txt";
static const std::vector<std::string> kTabs = {"All", "Tools", "Overlays & Sys", "Emulators", "Games"};

static bool Exists(const std::string &p) { struct stat st{}; return !p.empty() && stat(p.c_str(), &st) == 0; }

static void Mkdirs(const std::string &d) {
    std::string c;
    for (size_t i = 0; i < d.size(); ++i) {
        c.push_back(d[i]);
        if (d[i] == '/' && c.size() > 6) mkdir(c.c_str(), 0777);
    }
    if (!c.empty() && c.back() != '/') mkdir(c.c_str(), 0777);
}

static std::string Low(std::string s) {
    for (size_t i = 0; i < s.size(); ++i) s[i] = (char)std::tolower((unsigned char)s[i]);
    return s;
}

static size_t MemCb(void *p, size_t s, size_t n, void *u) { ((std::string *)u)->append((char *)p, s * n); return s * n; }
static size_t FileCb(void *p, size_t s, size_t n, void *u) { return std::fwrite(p, s, n, (FILE *)u); }

static Apps DefaultApps() {
    return {
        {"Sphaira", "NaGaa95", "Tools", "Modern hbmenu replacement with file manager & MTP.", "NaGaa95/sphaira", "sphaira.zip", "", "sdmc:/switch/sphaira/", "sdmc:/switch/sphaira/sphaira.nro", false},
        {"N-OS Toolbox", "tegravex", "Tools", "Update N-OS CFW and download Switch homebrew.", "tegravex/NOS-Toolbox", "NOS-Toolbox.nro", "", "sdmc:/switch/NOS-Toolbox/", "sdmc:/switch/NOS-Toolbox/NOS-Toolbox.nro", false},
        {"HB App Store", "fortheusers", "Tools", "Community homebrew app store for Switch.", "fortheusers/hb-appstore", "appstore.nro", "", "sdmc:/switch/appstore/", "sdmc:/switch/appstore/appstore.nro", false},
        {"JKSV", "J-D-K", "Tools", "Backup and restore game save data.", "J-D-K/JKSV", "JKSV.nro", "", "sdmc:/switch/JKSV/", "sdmc:/switch/JKSV/JKSV.nro", false},
        {"Checkpoint", "BernardoGiordano", "Tools", "Save manager with built-in cheat database.", "BernardoGiordano/Checkpoint", "Checkpoint.nro", "", "sdmc:/switch/Checkpoint/", "sdmc:/switch/Checkpoint/Checkpoint.nro", false},
        {"DBI", "rashevskyv", "Tools", "Title installer, MTP server, and SD cleanup tool.", "rashevskyv/dbi", "DBI.nro", "", "sdmc:/switch/DBI/", "sdmc:/switch/DBI/DBI.nro", false},
        {"Awoo Installer", "Huntereb", "Tools", "NSP/NSZ/XCI installer over USB, LAN, or SD.", "Huntereb/Awoo-Installer", "Awoo-Installer.nro", "", "sdmc:/switch/Awoo-Installer/", "sdmc:/switch/Awoo-Installer/Awoo-Installer.nro", false},
        {"NX-Shell", "joel16", "Tools", "File manager with ZIP extraction and FTP.", "joel16/NX-Shell", "NX-Shell.nro", "", "sdmc:/switch/NX-Shell/", "sdmc:/switch/NX-Shell/NX-Shell.nro", false},
        {"FTPD", "mtheall", "Tools", "Wireless FTP server for Switch SD card.", "mtheall/ftpd", "ftpd.nro", "", "sdmc:/switch/ftpd/", "sdmc:/switch/ftpd/ftpd.nro", false},
        {"Hekate Toolbox", "WerWolv", "Overlays & Sys", "Manage sysmodules and reboot to Hekate.", "WerWolv/Hekate-Toolbox", "HekateToolbox.nro", "", "sdmc:/switch/HekateToolbox/", "sdmc:/switch/HekateToolbox/HekateToolbox.nro", false},
        {"MissionControl", "ndeadly", "Overlays & Sys", "Use PS4/PS5/Xbox/Wii Bluetooth controllers.", "ndeadly/MissionControl", ".zip", "", "sdmc:/", "sdmc:/atmosphere/contents/010000000000bd00/exefs.nsp", false},
        {"Status Monitor", "masagrator", "Overlays & Sys", "Real-time FPS, CPU/GPU clock, and temp overlay.", "masagrator/Status-Monitor-Overlay", ".zip", "", "sdmc:/", "sdmc:/switch/.overlays/Status-Monitor-Overlay.ovl", false},
        {"mGBA", "mgba-emu", "Emulators", "Game Boy / Color / Advance emulator.", "mgba-emu/mgba", "Switch", "", "sdmc:/switch/mgba/", "sdmc:/switch/mgba/mgba.nro", false},
        {"melonDS", "RSDuck", "Emulators", "Nintendo DS emulator with JIT recompiler.", "RSDuck/melonDS", ".zip", "", "sdmc:/switch/melonDS/", "sdmc:/switch/melonDS/melonDS.nro", false},
        {"PPSSPP", "hrydgard", "Emulators", "PlayStation Portable (PSP) emulator.", "hrydgard/ppsspp", "Switch", "", "sdmc:/switch/ppsspp/", "sdmc:/switch/ppsspp/PPSSPP_libnx.nro", false},
        {"nxmp", "proconsule", "Games", "Hardware-accelerated MKV/MP4 media player.", "proconsule/nxmp", ".zip", "", "sdmc:/", "sdmc:/switch/nxmp/nxmp.nro", false}
    };
}

struct State {
    SDL_Renderer *ren = nullptr;
    TTF_Font *lg = nullptr, *sm = nullptr;
    std::string ver, tag = "Unchecked", zip_url, query, status = "Press [Y] to load all 350+ HB App Store apps.";
    float prog = -1.0f;
    Apps apps;
    Ints vis;
    int tab = 0, cur = 0, scr = 0;
};

static void CheckInstalled(State &st) {
    for (size_t i = 0; i < st.apps.size(); ++i) st.apps[i].installed = Exists(st.apps[i].check);
}

static void Filter(State &st, bool reset = true) {
    st.vis.clear();
    std::string q = Low(st.query);
    for (int i = 0; i < (int)st.apps.size(); ++i) {
        if (kTabs[st.tab] != "All" && st.apps[i].cat != kTabs[st.tab]) continue;
        if (!q.empty() && Low(st.apps[i].name).find(q) == std::string::npos && Low(st.apps[i].author).find(q) == std::string::npos) continue;
        st.vis.push_back(i);
    }
    if (reset) { st.cur = 0; st.scr = 0; }
    else if (st.cur >= (int)st.vis.size()) st.cur = st.vis.empty() ? 0 : (int)st.vis.size() - 1;
}

static void Box(SDL_Renderer *r, SDL_Rect rc, SDL_Color fill, SDL_Color bdr, int bw = 1) {
    SDL_SetRenderDrawColor(r, fill.r, fill.g, fill.b, 255);
    SDL_RenderFillRect(r, &rc);
    SDL_SetRenderDrawColor(r, bdr.r, bdr.g, bdr.b, 255);
    for (int i = 0; i < bw; ++i) { SDL_Rect b = {rc.x + i, rc.y + i, rc.w - 2 * i, rc.h - 2 * i}; SDL_RenderDrawRect(r, &b); }
}

static void Txt(SDL_Renderer *r, TTF_Font *f, const std::string &t, int x, int y, SDL_Color c, int w = 0) {
    if (!f || t.empty()) return;
    SDL_Surface *s = w > 0 ? TTF_RenderUTF8_Blended_Wrapped(f, t.c_str(), c, (Uint32)w) : TTF_RenderUTF8_Blended(f, t.c_str(), c);
    if (!s) return;
    SDL_Texture *tx = SDL_CreateTextureFromSurface(r, s);
    if (tx) { SDL_Rect d = {x, y, s->w, s->h}; SDL_RenderCopy(r, tx, nullptr, &d); SDL_DestroyTexture(tx); }
    SDL_FreeSurface(s);
}

static void Draw(State &st) {
    SDL_Renderer *r = st.ren;
    SDL_SetRenderDrawColor(r, 45, 45, 45, 255);
    SDL_RenderClear(r);

    Box(r, {0, 0, 1280, 54}, {34, 34, 34, 255}, {69, 69, 69, 255});
    Txt(r, st.lg, "N-OS Toolbox", 24, 14, {240, 240, 240, 255});
    Box(r, {210, 10, 340, 34}, {25, 25, 25, 255}, {85, 85, 85, 255});
    Txt(r, st.sm, st.query.empty() ? ("[ZR] Search " + std::to_string(st.apps.size()) + " apps...") : ("Search: " + st.query + " ([ZL] Clear)"), 222, 18, {0, 210, 200, 255});
    Txt(r, st.sm, "N-OS: " + st.ver + "  |  Apps: " + std::to_string(st.apps.size()), 860, 19, {195, 195, 195, 255});

    Box(r, {0, 54, 1280, 40}, {38, 38, 38, 255}, {69, 69, 69, 255});
    int tx = 24;
    for (int t = 0; t < (int)kTabs.size(); ++t) {
        int w = (t == 0) ? 70 : (t == 2 ? 160 : 130);
        Box(r, {tx, 55, w, 38}, t == st.tab ? SDL_Color{56, 56, 56, 255} : SDL_Color{38, 38, 38, 255}, t == st.tab ? SDL_Color{0, 210, 200, 255} : SDL_Color{60, 60, 60, 255}, t == st.tab ? 2 : 1);
        Txt(r, st.sm, kTabs[t], tx + 14, 65, {240, 240, 240, 255});
        tx += w;
    }

    Box(r, {0, 94, 830, 546}, {43, 43, 43, 255}, {69, 69, 69, 255});
    int n = (int)st.vis.size();
    for (int row = 0; row < 10; ++row) {
        int idx = st.scr + row;
        if (idx >= n) break;
        const AppItem &a = st.apps[st.vis[idx]];
        bool sel = (idx == st.cur);
        int ry = 98 + row * 54;
        Box(r, {4, ry, 822, 52}, sel ? SDL_Color{55, 60, 63, 255} : SDL_Color{40, 40, 40, 255}, sel ? SDL_Color{0, 210, 200, 255} : SDL_Color{58, 58, 58, 255}, sel ? 2 : 1);
        Txt(r, st.lg, a.name.substr(0, 24), 20, ry + 13, {245, 245, 245, 255});
        Txt(r, st.sm, a.author.substr(0, 22), 340, ry + 17, {170, 170, 170, 255});
        Txt(r, st.sm, a.cat, 560, ry + 17, {180, 180, 180, 255});
        if (a.installed) Txt(r, st.sm, "[INSTALLED]", 716, ry + 17, {0, 210, 200, 255});
    }

    Box(r, {830, 94, 450, 546}, {38, 38, 38, 255}, {69, 69, 69, 255});
    if (n > 0 && st.cur < n) {
        const AppItem &s = st.apps[st.vis[st.cur]];
        Txt(r, st.lg, s.name, 854, 114, {245, 245, 245, 255});
        Txt(r, st.sm, "Author: " + s.author, 854, 154, {200, 200, 200, 255});
        Txt(r, st.sm, "Category: " + s.cat, 854, 178, {200, 200, 200, 255});
        Box(r, {854, 212, 402, 220}, {30, 30, 30, 255}, {66, 66, 66, 255});
        Txt(r, st.sm, s.desc, 868, 224, {226, 226, 226, 255}, 374);
        Box(r, {854, 514, 402, 48}, {50, 50, 50, 255}, {0, 210, 200, 255}, 2);
        Txt(r, st.lg, s.installed ? "[A] Reinstall / Update" : "[A] Install App", 940, 526, {255, 255, 255, 255});
        Box(r, {854, 572, 402, 40}, {44, 44, 44, 255}, {102, 102, 102, 255});
        Txt(r, st.sm, "[X] Update N-OS (" + st.tag + ")", 920, 584, {220, 220, 220, 255});
    }

    Box(r, {0, 640, 1280, 38}, {32, 32, 32, 255}, {69, 69, 69, 255});
    Txt(r, st.sm, "Status: " + st.status, 24, 651, {220, 220, 220, 255});
    if (st.prog >= 0.0f) {
        int fw = (int)(320.0f * std::clamp(st.prog, 0.0f, 1.0f));
        Box(r, {934, 648, 320, 22}, {22, 22, 22, 255}, {90, 90, 90, 255});
        if (fw > 2) Box(r, {935, 649, fw - 2, 20}, {0, 210, 200, 255}, {0, 210, 200, 255}, 0);
Use code with caution.
}
Box(r, {0, 678, 1280, 42}, {27, 27, 27, 255}, {60, 60, 60, 255});
Txt(r, st.sm, "[A] Install   [ZR] Search   [L/R] Tab   [Y] Load 350+ HB Apps   [X] Update N-OS   [+] Exit", 24, 690, {184, 184, 184, 255});
Txt(r, st.sm, n == 0 ? "0/0" : (std::to_string(st.cur + 1) + "/" + std::to_string(n)), 1180, 690, {184, 184, 184, 255});
SDL_RenderPresent(r);
}
static int ProgCb(void *p, curl_off_t tot, curl_off_t now, curl_off_t, curl_off_t) {
State *st = (State *)p;
if (st && tot > 0) { float f = (float)now / (float)tot; if (f - st->prog >= 0.04f || f >= 0.99f) { st->prog = f; Draw(*st); } }
return 0;
}
static bool GetStr(const std::string &u, std::string &out) {
out.clear();
CURL *c = curl_easy_init();
if (!c) return false;
curl_easy_setopt(c, CURLOPT_URL, u.c_str());
curl_easy_setopt(c, CURLOPT_USERAGENT, "NOS-Toolbox/3.1");
curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);
curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, MemCb);
curl_easy_setopt(c, CURLOPT_WRITEDATA, &out);
CURLcode res = curl_easy_perform(c);
long code = 0; curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
curl_easy_cleanup(c);
return res == CURLE_OK && code >= 200 && code < 300;
}
static bool GetFile(const std::string &u, const std::string &dst, State *st) {
FILE *fp = std::fopen(dst.c_str(), "wb");
if (!fp) return false;
CURL *c = curl_easy_init();
if (!c) { std::fclose(fp); return false; }
if (st) { st->prog = 0.0f; Draw(*st); }
curl_easy_setopt(c, CURLOPT_URL, u.c_str());
curl_easy_setopt(c, CURLOPT_USERAGENT, "NOS-Toolbox/3.1");
curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L);
curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, FileCb);
curl_easy_setopt(c, CURLOPT_WRITEDATA, fp);
curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, ProgCb);
curl_easy_setopt(c, CURLOPT_XFERINFODATA, st);
CURLcode res = curl_easy_perform(c);
long code = 0; curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
curl_easy_cleanup(c);
std::fclose(fp);
if (st) st->prog = -1.0f;
return res == CURLE_OK && code >= 200 && code < 300;
}
static bool Unzip(const std::string &zip, const std::string &root) {
struct archive *a = archive_read_new();
archive_read_support_format_all(a);
archive_read_support_filter_all(a);
if (archive_read_open_filename(a, zip.c_str(), 10240) != ARCHIVE_OK) { archive_read_free(a); return false; }
struct archive_entry *e = nullptr;
Bytes buf(0x10000);
while (archive_read_next_header(a, &e) == ARCHIVE_OK) {
const char *pn = archive_entry_pathname(e);
if (!pn) continue;
std::string full = root + "/" + pn;
if (archive_entry_filetype(e) == AE_IFDIR || full.back() == '/') { Mkdirs(full); archive_read_data_skip(a); }
else {
size_t sl = full.find_last_of('/');
if (sl != std::string::npos) Mkdirs(full.substr(0, sl));
if (full == "sdmc:/switch/NOS-Toolbox/NOS-Toolbox.nro") full += ".new";
FILE *o = std::fopen(full.c_str(), "wb");
if (o) { la_ssize_t r; while ((r = archive_read_data(a, buf.data(), buf.size())) > 0) std::fwrite(buf.data(), 1, (size_t)r, o); std::fclose(o); }
else archive_read_data_skip(a);
}
}
archive_read_close(a);
archive_read_free(a);
return true;
}
static bool GitHubAsset(const std::string &repo, const std::string &match, std::string &tag, std::string &url) {
std::string b;
if (!GetStr(kApiBase + repo + "/releases/latest", b)) return false;
json_error_t err{};
json_t *root = json_loads(b.c_str(), 0, &err);
if (!root) return false;
const char *t = json_string_value(json_object_get(root, "tag_name"));
if (t) tag = t;
json_t *as = json_object_get(root, "assets");
bool ok = false;
if (json_is_array(as)) {
size_t i = 0; json_t *v = nullptr;
json_array_foreach(as, i, v) {
const char *nm = json_string_value(json_object_get(v, "name"));
const char *dl = json_string_value(json_object_get(v, "browser_download_url"));
if (nm && dl && (match.empty() || std::strstr(nm, match.c_str()))) { url = dl; ok = true; break; }
}
}
json_decref(root);
return ok;
}
static void LoadAllBru(Apps &apps) {
std::string b;
if (!GetStr(kBruBase + "repo.json", b)) return;
json_error_t err{};
json_t *root = json_loads(b.c_str(), 0, &err);
if (!root) return;
json_t *pkgs = json_object_get(root, "packages");
if (json_is_array(pkgs)) {
size_t i = 0; json_t *it = nullptr;
json_array_foreach(pkgs, i, it) {
const char *pn = json_string_value(json_object_get(it, "name"));
if (!pn || !pn[0]) continue;
const char *ti = json_string_value(json_object_get(it, "title"));
const char *au = json_string_value(json_object_get(it, "author"));
const char *ca = json_string_value(json_object_get(it, "category"));
const char *de = json_string_value(json_object_get(it, "details"));
const char *bi = json_string_value(json_object_get(it, "binary"));
std::string name = (ti && ti[0]) ? ti : pn;
bool dup = false;
for (size_t j = 0; j < apps.size(); ++j) if (apps[j].name == name) dup = true;
if (dup) continue;
std::string cat = (ca && std::strcmp(ca, "emu") == 0) ? "Emulators" : ((ca && std::strcmp(ca, "game") == 0) ? "Games" : "Tools");
std::string chk = (bi && bi[0] && std::strcmp(bi, "none") != 0) ? (bi[0] == '/' ? std::string("sdmc:") + bi : std::string("sdmc:/") + bi) : ("sdmc:/switch/" + std::string(pn) + "/" + std::string(pn) + ".nro");
apps.push_back({name, (au && au[0]) ? au : "SwitchBru", cat, (de && de[0]) ? de : "HB App Store package.", "", "", kBruBase + "zips/" + std::string(pn) + ".zip", "sdmc:/", chk, false});
}
}
json_decref(root);
}
int main(int, char **) {
socketInitializeDefault(); curl_global_init(CURL_GLOBAL_DEFAULT); plInitialize(PlServiceType_User);
SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK); TTF_Init();
SDL_Window *win = SDL_CreateWindow("N-OS Toolbox", 0, 0, 1280, 720, 0);
SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
PlFontData fd{}; plGetSharedFontByType(&fd, PlSharedFontType_Standard);
State st; st.ren = ren;
st.lg = TTF_OpenFontRW(SDL_RWFromConstMem(fd.address, fd.size), 1, 21);
st.sm = TTF_OpenFontRW(SDL_RWFromConstMem(fd.address, fd.size), 1, 14);
FILE *vf = std::fopen(kVerFile, "rb");
if (vf) { char buf[128]{}; size_t n = std::fread(buf, 1, 127, vf); std::fclose(vf); while (n > 0 && buf[n - 1] <= ' ') buf[--n] = 0; st.ver = buf; }
if (st.ver.empty()) st.ver = "unknown";
st.apps = DefaultApps(); CheckInstalled(st); Filter(st, true);
PadState pad; padConfigureInput(1, HidNpadStyleSet_NpadStandard); padInitializeDefault(&pad);
Draw(st);
while (appletMainLoop()) {
SDL_Event ev; while (SDL_PollEvent(&ev)) {}
padUpdate(&pad); u64 k = padGetButtonsDown(&pad);
if (k & HidNpadButton_Plus) break;
int tot = (int)st.vis.size();
if (tot > 0 && (k & (HidNpadButton_Down | HidNpadButton_StickLDown))) { st.cur = (st.cur + 1) % tot; if (st.cur < st.scr) st.scr = st.cur; if (st.cur >= st.scr + 10) st.scr = st.cur - 9; Draw(st); }
if (tot > 0 && (k & (HidNpadButton_Up | HidNpadButton_StickLUp))) { st.cur = (st.cur - 1 + tot) % tot; if (st.cur < st.scr) st.scr = st.cur; if (st.cur >= st.scr + 10) st.scr = st.cur - 9; Draw(st); }
if (k & HidNpadButton_R) { st.tab = (st.tab + 1) % (int)kTabs.size(); Filter(st, true); Draw(st); }
if (k & HidNpadButton_L) { st.tab = (st.tab - 1 + (int)kTabs.size()) % (int)kTabs.size(); Filter(st, true); Draw(st); }
if (k & HidNpadButton_ZR) {
SwkbdConfig kbd;
if (R_SUCCEEDED(swkbdCreate(&kbd, 0))) {
swkbdConfigMakePresetDefault(&kbd); swkbdConfigSetHeaderText(&kbd, "Search Apps"); swkbdConfigSetInitialText(&kbd, st.query.c_str());
char out[128]{}; if (R_SUCCEEDED(swkbdShow(&kbd, out, sizeof(out)))) { st.query = out; Filter(st, true); }
swkbdClose(&kbd); Draw(st);
}
}
if (k & HidNpadButton_ZL && !st.query.empty()) { st.query.clear(); Filter(st, true); Draw(st); }
if (k & HidNpadButton_Y) { st.status = "Loading 350+ HB App Store apps..."; Draw(st); LoadAllBru(st.apps); CheckInstalled(st); Filter(st, false); st.status = "Loaded " + std::to_string(st.apps.size()) + " apps."; Draw(st); }
if (k & HidNpadButton_A && tot > 0) {
AppItem &a = st.apps[st.vis[st.cur]];
st.status = "Installing " + a.name + "..."; Draw(st);
Mkdirs("sdmc:/atmosphere/tmp");
if (!a.zip_url.empty()) {
st.status = (GetFile(a.zip_url, "sdmc:/atmosphere/tmp/app.zip", &st) && Unzip("sdmc:/atmosphere/tmp/app.zip", "sdmc:")) ? ("Installed " + a.name + ".") : ("Failed installing " + a.name + ".");
} else if (GitHubAsset(a.repo, a.match, st.tag, st.zip_url)) {
Mkdirs(a.dir);
if (st.zip_url.size() >= 4 && st.zip_url.substr(st.zip_url.size() - 4) == ".zip") st.status = (GetFile(st.zip_url, "sdmc:/atmosphere/tmp/app.zip", &st) && Unzip("sdmc:/atmosphere/tmp/app.zip", "sdmc:")) ? ("Installed " + a.name + ".") : ("Failed " + a.name + ".");
else { std::string dst = a.dir + a.match; if (dst == "sdmc:/switch/NOS-Toolbox/NOS-Toolbox.nro") dst += ".new"; st.status = GetFile(st.zip_url, dst, &st) ? ("Installed " + a.name + ".") : ("Failed " + a.name + "."); }
} else st.status = "Release not found for " + a.name + ".";
CheckInstalled(st); Draw(st);
}
if (k & HidNpadButton_X) {
st.status = "Checking tegravex/NeutOS..."; Draw(st);
if (GitHubAsset("tegravex/NeutOS", ".zip", st.tag, st.zip_url)) {
if (st.tag == st.ver) st.status = "N-OS is up to date (" + st.ver + ").";
else {
st.status = "Updating N-OS to " + st.tag + "..."; Draw(st); Mkdirs("sdmc:/atmosphere/tmp");
if (GetFile(st.zip_url, "sdmc:/atmosphere/tmp/upd.zip", &st) && Unzip("sdmc:/atmosphere/tmp/upd.zip", "sdmc:")) {
FILE *f = std::fopen(kVerFile, "wb"); if (f) { std::fwrite(st.tag.data(), 1, st.tag.size(), f); std::fclose(f); }
st.ver = st.tag; st.status = "Updated N-OS to " + st.tag + ". Reboot to apply.";
} else st.status = "Failed updating N-OS.";
}
} else st.status = "No release found on tegravex/NeutOS.";
Draw(st);
}
}
TTF_CloseFont(st.lg); TTF_CloseFont(st.sm); TTF_Quit(); SDL_DestroyRenderer(ren); SDL_DestroyWindow(win); SDL_Quit();
plExit(); curl_global_cleanup(); socketExit(); return 0;
}

<FollowUp>
Copy this short **`source/main.cpp`** into **`tegravex/NOS-Toolbox`** along with **`Makefile`** and **`.github/workflows/build.yml`** and hit **Run workflow**—it will compile **`NOS-Toolbox.nro`** in ~30 seconds!
</FollowUp>
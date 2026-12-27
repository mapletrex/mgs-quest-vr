#include "discs.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <map>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>
static bool ends(const std::string &s, const char *e) { size_t n = strlen(e); if (s.size() < n) return false; for (size_t i = 0; i < n; i++) if (tolower(s[s.size() - n + i]) != e[i]) return false; return true; }
static long long sizeOf(const std::string &p) { struct stat s; return stat(p.c_str(), &s) ? -1 : (long long)s.st_size; }
static std::string baseName(const std::string &p) { size_t i = p.rfind('/'); return i == std::string::npos ? p : p.substr(i + 1); }
static std::string mb(long long n) { return std::to_string(n >> 20) + " MB"; }
int discNumber(const std::string &path) {
    FILE *f = fopen(path.c_str(), "rb"); if (!f) return 0;
    static const unsigned char sync[12] = {0, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 0}; std::vector<unsigned char> b(2352 * 60); size_t n = fread(b.data(), 1, b.size(), f); fclose(f);
    if (n < 2352u * 24 || memcmp(b.data(), sync, 12) || memcmp(&b[16 * 2352 + 25], "CD001", 5)) return 0;
    for (size_t i = 16 * 2352; i + 11 < n; i++) if (b[i] == 'S' && !memcmp(&b[i], "SLPM_862.4", 10)) { int d = b[i + 10] - '6'; if (d >= 1 && d <= 3) return d; }
    return -1; }
static void list(const std::string &dir, int depth, std::vector<std::string> &out) {
    DIR *d = opendir(dir.c_str()); if (!d) return; struct dirent *e;
    while ((e = readdir(d))) { if (e->d_name[0] == '.') continue; std::string p = dir + "/" + e->d_name; struct stat s; if (stat(p.c_str(), &s)) continue;
        if (S_ISDIR(s.st_mode)) { if (depth > 0) list(p, depth - 1, out); } else out.push_back(p); }
    closedir(d); }
/* Unpacks the disc images from a .zip (stored or deflated, up to 4 GB). */
static uint32_t le(const unsigned char *p, int n) { uint32_t v = 0; for (int i = n; i--;) v = v << 8 | p[i]; return v; }
static bool unzip(const std::string &zip, const std::string &into, std::vector<std::string> &made, std::vector<std::string> &notes, const std::function<void(const std::string &)> &progress) {
    FILE *f = fopen(zip.c_str(), "rb"); if (!f) return false;
    long long size = sizeOf(zip); std::vector<unsigned char> tail((size_t)std::min<long long>(size, 66000)); fseeko(f, size - (long long)tail.size(), SEEK_SET); if (fread(tail.data(), 1, tail.size(), f) != tail.size()) { fclose(f); return false; }
    long at = -1; for (long i = (long)tail.size() - 22; i >= 0; i--) if (!memcmp(&tail[i], "PK\5\6", 4)) { at = i; break; }
    if (at < 0) { fclose(f); return false; }
    unsigned count = le(&tail[at + 10], 2); uint32_t dirSize = le(&tail[at + 12], 4), dirAt = le(&tail[at + 16], 4); if (dirAt == 0xffffffffu || dirSize > 16u << 20) { notes.push_back(baseName(zip) + ": this kind of zip is not supported"); fclose(f); return false; }
    std::vector<unsigned char> dir(dirSize); fseeko(f, dirAt, SEEK_SET); if (fread(dir.data(), 1, dirSize, f) != dirSize) { fclose(f); return false; }
    bool any = false; size_t p = 0;
    for (unsigned k = 0; k < count && p + 46 <= dir.size() && !memcmp(&dir[p], "PK\1\2", 4); k++) {
        unsigned method = le(&dir[p + 10], 2), nl = le(&dir[p + 28], 2), xl = le(&dir[p + 30], 2), cl = le(&dir[p + 32], 2); uint32_t packed = le(&dir[p + 20], 4), full = le(&dir[p + 24], 4), crc = le(&dir[p + 16], 4), head = le(&dir[p + 42], 4); std::string name((char *)&dir[p + 46], std::min<size_t>(nl, dir.size() - p - 46)); p += 46 + nl + xl + cl;
        if (!ends(name, ".bin") || full < 100u << 20 || packed == 0xffffffffu) continue;
        std::string out = into + "/" + baseName(name); any = true; if (sizeOf(out) == full) { made.push_back(out); continue; }
        unsigned char lh[30]; fseeko(f, head, SEEK_SET); if (fread(lh, 1, 30, f) != 30 || memcmp(lh, "PK\3\4", 4)) continue;
        fseeko(f, le(lh + 26, 2) + le(lh + 28, 2), SEEK_CUR); std::string part = out + ".part"; FILE *o = fopen(part.c_str(), "wb"); if (!o) { notes.push_back("Cannot write to " + into); continue; }
        std::vector<unsigned char> in(1 << 20), un(1 << 20); uint32_t left = packed, done = 0, sum = crc32(0, nullptr, 0); bool ok = method == 0 || method == 8; z_stream z{}; if (method == 8) inflateInit2(&z, -15); int last = -1;
        while (ok && done < full) { size_t n = fread(in.data(), 1, std::min<size_t>(in.size(), left), f); left -= (uint32_t)n; if (!n) { ok = false; break; }
            if (method == 0) { sum = crc32(sum, in.data(), (uInt)n); ok = fwrite(in.data(), 1, n, o) == n; done += (uint32_t)n; }
            else { z.next_in = in.data(); z.avail_in = (uInt)n; while (z.avail_in && ok) { z.next_out = un.data(); z.avail_out = (uInt)un.size(); int r = inflate(&z, Z_NO_FLUSH); size_t m = un.size() - z.avail_out; sum = crc32(sum, un.data(), (uInt)m); ok = fwrite(un.data(), 1, m, o) == m && (r == Z_OK || r == Z_STREAM_END); done += (uint32_t)m; if (r == Z_STREAM_END) break; } }
            int pc = (int)(done * 100ull / full); if (pc != last && progress) progress("Unpacking " + baseName(name) + "  " + std::to_string(last = pc) + "%"); }
        if (method == 8) inflateEnd(&z);
        if (fclose(o)) ok = false;
        if (ok && done == full && sum == crc && !rename(part.c_str(), out.c_str())) made.push_back(out); else { remove(part.c_str()); notes.push_back("Could not unpack " + baseName(name) + " (" + mb(full) + " needed)"); } }
    fclose(f); return any; }
DiscSet findDiscs(const std::vector<std::string> &folders, const std::string &work, const std::function<void(const std::string &)> &progress) {
    DiscSet r; std::vector<std::string> files; for (auto &d : folders) list(d, 3, files);
    mkdir(work.c_str(), 0755); std::string unpacked = work + "/discs"; mkdir(unpacked.c_str(), 0755); std::map<int, std::string> bin; bool vr = false, odd = false;
    auto look = [&](const std::string &p) { long long n = sizeOf(p); if ((!ends(p, ".bin") && !ends(p, ".img")) || n < 50 << 20) return; if (progress) progress("Checking " + baseName(p));
        int d = discNumber(p); if (n % 2352) d = d > 0 ? -2 : 0;
        if (d == 1 || d == 2) { if (!bin.count(d)) bin[d] = p; } else if (d == 3) vr = true; else if (d == -2) r.notes.push_back(baseName(p) + ": the file is cut short. Copy it again."); else if (d == -1) { odd = true; r.notes.push_back(baseName(p) + ": a PlayStation disc, but not this version of the game"); } };
    for (auto &p : files) look(p);
    if (!bin.count(1) || !bin.count(2)) for (auto &p : files) if (ends(p, ".zip") && sizeOf(p) > 50 << 20) { std::vector<std::string> made; if (unzip(p, unpacked, made, r.notes, progress)) for (auto &m : made) look(m); }
    /* The game wants the .cue beside its .bin, naming it without a folder. */
    for (auto &b : bin) { std::string cue = b.second.substr(0, b.second.rfind('/') + 1) + ".mgsvr-disc" + std::to_string(b.first) + ".cue"; FILE *f = fopen(cue.c_str(), "wb"); if (!f) { r.notes.push_back("Cannot write next to " + baseName(b.second)); continue; }
        fprintf(f, "FILE \"%s\" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n", baseName(b.second).c_str()); if (fclose(f)) { r.notes.push_back("No space left on the headset"); continue; } r.cue[b.first - 1] = cue; r.notes.push_back("Disc " + std::to_string(b.first) + ": " + baseName(b.second)); }
    if (vr && !bin.count(1)) r.notes.push_back("Found the VR-Disc only. The story needs Disc 1 and Disc 2.");
    (void)odd; return r; }

// rdc_lz4.c - unpacks the frame section of a RenderDoc capture (.rdc) into memory and searches it for a byte
// pattern, printing what stands around every hit as hexadecimal dwords and as floats.
//
// What it is for: constants a shader was drawn with sit in the capture as plain floats. Knowing four of them
// (say the luminance weights 0.11 0.30 0.59 1.0 a shader is known to use) finds the constant buffer, and the
// floats next to them are the other constants of that draw: no RenderDoc needed, and it works on a machine
// that cannot replay the capture.
//
//   cc -O2 -o rdc_lz4 rdc_lz4.c
//   python3 rdc_sections.py CAPTURE.rdc        -> "data at D", "stored S", "unpacked U" of the framecapture section
//   ./rdc_lz4 CAPTURE.rdc D S U HEXPATTERN BEFORE AFTER [HEXPATTERN2 OFFSET2]
//
// HEXPATTERN is the bytes to find (ae47e13d9a99993e3d0a173f0000803f = the four floats above, little-endian);
// BEFORE and AFTER are how many bytes to print around a hit. With HEXPATTERN2 and OFFSET2 a hit counts only
// when the second pattern stands OFFSET2 bytes from the first.
//
// The section is a row of LZ4 blocks, each led by its packed size (i32); a block may refer back into the
// blocks before it. The decoder here is the plain LZ4 block format, written for this tool.
// License: MIT.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t hex_bytes(const char* text, unsigned char* out, size_t room) {
    size_t n = strlen(text) / 2;
    if (n > room) n = room;
    for (size_t i = 0; i < n; i++) {
        unsigned v = 0;
        sscanf(text + 2 * i, "%2x", &v);
        out[i] = (unsigned char)v;
    }
    return n;
}

int main(int argc, char** argv) {
    if (argc < 8) {
        fprintf(stderr, "usage: rdc_lz4 CAPTURE.rdc DATA_OFFSET STORED UNPACKED HEXPATTERN BEFORE AFTER [HEXPATTERN2 OFFSET2]\n");
        return 1;
    }
    FILE* f = fopen(argv[1], "rb");
    if (!f) return fprintf(stderr, "cannot open %s\n", argv[1]), 2;
    const unsigned long long off = strtoull(argv[2], 0, 10), stored = strtoull(argv[3], 0, 10), unpacked = strtoull(argv[4], 0, 10);
    const long before = atol(argv[6]), after = atol(argv[7]);
    unsigned char pat[256], pat2[256];
    const size_t plen = hex_bytes(argv[5], pat, sizeof pat);
    size_t plen2 = 0;
    long rel = 0;
    if (argc > 9) {
        plen2 = hex_bytes(argv[8], pat2, sizeof pat2);
        rel = atol(argv[9]);
    }
    if (!plen) return fprintf(stderr, "empty pattern\n"), 1;

    unsigned char* in = malloc(stored);
    unsigned char* out = malloc(unpacked + 65536 * 2);
    if (!in || !out) return fprintf(stderr, "not enough memory\n"), 3;
    fseek(f, (long)off, SEEK_SET);
    if (fread(in, 1, stored, f) != stored) return fprintf(stderr, "the file is shorter than the section\n"), 3;
    fclose(f);

    size_t op = 0, ip = 0;
    while (ip + 4 <= stored && op < unpacked) {
        int32_t size;
        memcpy(&size, in + ip, 4);
        ip += 4;
        if (size <= 0 || ip + (size_t)size > stored) {
            fprintf(stderr, "bad block size %d at %zu\n", size, ip);
            break;
        }
        const unsigned char* s = in + ip;
        const unsigned char* e = s + size;
        while (s < e) {
            const unsigned token = *s++;
            size_t literals = token >> 4;
            if (literals == 15) {
                unsigned b;
                do { b = *s++; literals += b; } while (b == 255 && s < e);
            }
            if (s + literals > e || op + literals > unpacked + 65536) return fprintf(stderr, "bad literal run at %zu\n", op), 4;
            memcpy(out + op, s, literals);
            op += literals;
            s += literals;
            if (s >= e) break;
            const unsigned back = s[0] | (s[1] << 8);
            s += 2;
            size_t match = token & 15;
            if (match == 15) {
                unsigned b;
                do { b = *s++; match += b; } while (b == 255 && s < e);
            }
            match += 4;
            if (back == 0 || back > op || op + match > unpacked + 65536) return fprintf(stderr, "bad match at %zu\n", op), 4;
            const unsigned char* m = out + op - back;
            for (size_t i = 0; i < match; i++) out[op + i] = m[i];      // byte by byte: the source may overlap the target
            op += match;
        }
        ip += size;
    }
    fprintf(stderr, "unpacked %zu of %llu bytes\n", op, unpacked);

    size_t hits = 0;
    for (size_t i = 0; i + plen <= op; i++) {
        if (out[i] != pat[0] || memcmp(out + i, pat, plen) != 0) continue;
        if (plen2) {
            const long long at = (long long)i + rel;
            if (at < 0 || (size_t)at + plen2 > op || memcmp(out + at, pat2, plen2) != 0) continue;
        }
        hits++;
        printf("HIT %zu\n", i);
        const size_t a = i >= (size_t)before ? i - before : 0;
        size_t b = i + plen + after;
        if (b > op) b = op;
        for (size_t k = a; k + 16 <= b; k += 16) {
            float v[4];
            uint32_t u[4];
            memcpy(v, out + k, 16);
            memcpy(u, out + k, 16);
            printf("  %+6ld: %08x %08x %08x %08x  %g %g %g %g\n", (long)k - (long)i, u[0], u[1], u[2], u[3], v[0], v[1], v[2], v[3]);
        }
    }
    fprintf(stderr, "hits %zu\n", hits);
    return 0;
}

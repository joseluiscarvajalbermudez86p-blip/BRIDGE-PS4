// Dibujo por software en un buffer 1920x1080 (misma base que Doctor del Mando).
#pragma once
#include <stdint.h>

#define SCREEN_W 1920
#define SCREEN_H 1080

static const struct { char c; uint8_t row[7]; } FONT[] = {
 {'A',{14,17,17,31,17,17,17}}, {'B',{30,17,17,30,17,17,30}}, {'C',{14,17,16,16,16,17,14}},
 {'D',{30,17,17,17,17,17,30}}, {'E',{31,16,16,30,16,16,31}}, {'F',{31,16,16,30,16,16,16}},
 {'G',{14,17,16,23,17,17,15}}, {'H',{17,17,17,31,17,17,17}}, {'I',{14,4,4,4,4,4,14}},
 {'J',{7,2,2,2,2,18,12}},      {'K',{17,18,20,24,20,18,17}}, {'L',{16,16,16,16,16,16,31}},
 {'M',{17,27,21,21,17,17,17}}, {'N',{17,17,25,21,19,17,17}}, {'O',{14,17,17,17,17,17,14}},
 {'P',{30,17,17,30,16,16,16}}, {'Q',{14,17,17,17,21,18,13}}, {'R',{30,17,17,30,20,18,17}},
 {'S',{15,16,16,14,1,1,30}},   {'T',{31,4,4,4,4,4,4}},       {'U',{17,17,17,17,17,17,14}},
 {'V',{17,17,17,17,17,10,4}},  {'W',{17,17,17,21,21,21,10}}, {'X',{17,17,10,4,10,17,17}},
 {'Y',{17,17,17,10,4,4,4}},    {'Z',{31,1,2,4,8,16,31}},
 {'0',{14,17,19,21,25,17,14}}, {'1',{4,12,4,4,4,4,14}},      {'2',{14,17,1,2,4,8,31}},
 {'3',{31,2,4,2,1,17,14}},     {'4',{2,6,10,18,31,2,2}},     {'5',{31,16,30,1,1,17,14}},
 {'6',{6,8,16,30,17,17,14}},   {'7',{31,1,2,4,8,8,8}},       {'8',{14,17,17,14,17,17,14}},
 {'9',{14,17,17,15,1,2,12}},
 {':',{0,4,4,0,4,4,0}},        {'%',{24,25,2,4,8,19,3}},     {'-',{0,0,0,31,0,0,0}},
 {'+',{0,4,4,31,4,4,0}},       {'.',{0,0,0,0,0,12,12}},      {'/',{0,1,2,4,8,16,0}},
 {',',{0,0,0,0,12,4,8}},      {'[',{14,8,8,8,8,8,14}},     {']',{14,2,2,2,2,2,14}},
};

static void rect(uint32_t *fb, int x, int y, int w, int h, uint32_t c) {
    for (int j = y < 0 ? 0 : y; j < y + h && j < SCREEN_H; j++)
        for (int i = x < 0 ? 0 : x; i < x + w && i < SCREEN_W; i++)
            fb[j * SCREEN_W + i] = c;
}

static void circle(uint32_t *fb, int cx, int cy, int r, uint32_t c) {
    for (int y = -r; y <= r; y++)
        for (int x = -r; x <= r; x++)
            if (x * x + y * y <= r * r) rect(fb, cx + x, cy + y, 1, 1, c);
}

static int textWidth(const char *s, int scale) {
    int n = 0;
    while (s[n]) n++;
    return n ? n * 6 * scale - scale : 0;
}

static void text(uint32_t *fb, int x, int y, const char *s, int scale, uint32_t c) {
    for (; *s; s++, x += 6 * scale)
        for (unsigned g = 0; g < sizeof(FONT) / sizeof(FONT[0]); g++) {
            if (FONT[g].c != *s) continue;
            for (int row = 0; row < 7; row++)
                for (int col = 0; col < 5; col++)
                    if (FONT[g].row[row] & (16 >> col))
                        rect(fb, x + col * scale, y + row * scale, scale, scale, c);
        }
}

static void textCenter(uint32_t *fb, int cx, int y, const char *s, int scale, uint32_t c) {
    text(fb, cx - textWidth(s, scale) / 2, y, s, scale, c);
}


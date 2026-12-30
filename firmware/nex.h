/* NexChord FM1: types shared by the engine, the song generator and the screen.
 * SPDX-License-Identifier: MIT */
#pragma once
#include <stdint.h>

typedef struct { const char *n; uint8_t len, iv[6]; } qual_t;
typedef struct { const char *n; uint8_t s[7]; uint16_t flats; } scale_t;

/* One sound. The names are the phone app's (app/js/engine.js, PATCH0). */
typedef struct {
    float saw, pul, tri, sub, noi, pw, pwm, det, cut, res, ef, kt, hp, vf, a, d, s, r, fa, fd, fs, fr;
    float lr, lp, lf, la, ld, drv, ch, dl, rv, g, gl, wid, tpan, bark, pe, pd, wow, fold, rm, rmr, mrf, mlf, click;
    float brt, damp, sus, pr, pre, prl, c1, m1, i1, md1, ms1, c2, m2, i2, md2, ms2, l2, cd2;
    uint8_t eng, uni; int8_t oct; uint8_t lsync, w1, w2, pol2, pad;
    float kd, kr, krs, kfd, kfr, khp, kgl, k1, k2, k3, dup, ddn, nrm, idrv;      /* worked out from the above by eng_cook() */
} patch_t;
typedef struct { const char *n; uint8_t cat; patch_t p; } sound_t;
typedef struct { const char *n; float k[6], s[6], cd, h[5], t[3], x[2], room; uint8_t rim, lofi; } kit_t;
typedef struct { const char *n; uint8_t bpm, g, kit, sw, b[8][8]; } beatdef_t;      /* two steps a byte, low nibble first */
typedef struct { const char *n; uint8_t st; const char *c, *b; } phrase_t;
typedef struct { const char *n; uint8_t sc, len, cnt; struct { uint8_t root, q, deg; } c[8]; } prog_t;
typedef struct { uint8_t n, v[8]; } lst_t;
typedef struct {
    const char *n, *sub; uint8_t bpm0, bpm1, col, dens, skin, fx[8];
    lst_t sc, ch, lay, ba, hp, kits, beats, hands, bm;
} style_t;

enum { E_VA, E_FM, E_WT, E_KS, E_PD, E_REED };
enum { M_BLOCK, M_STRUM, M_STRUM2, M_SLOP, M_HARP, M_ARP, M_PHRASE, NMODE };
enum { B_ROOT, B_PULSE, B_OCTAVE, B_OFFBEAT, B_GROOVE, B_WALK, B_KICK, B_OFF, NBASS };
enum { PT_UP, PT_DOWN, PT_UPDOWN, PT_CONV, PT_THUMB, PT_SKIP, PT_RANDOM, NPAT };
enum { PART_CHORD, PART_BASS, PART_LEAD, PART_LAYER, PART_DRUMS, NPART };
enum { X_TONE, X_BITE, X_ATTACK, X_RELEASE, X_FAT, X_MOTION, X_SPACE, X_GRIT, NMACRO };
enum { G_ECHO, G_FEED, G_VERB, G_SIZE, G_SHIM, G_DRIVE, G_CRUSH, G_PUMP, NFX };

#define NSEC 4
#define MAXCH 16
#define MAXHOOK 72

/* ---- A song, as edited and saved. Bytes only, so a half-written change can never be a broken one. ---- */
typedef struct { uint8_t root, q, len, bass; } chord_t;        /* bass 255: the root */
typedef struct { uint8_t p, d, n, v; } hook_t;                 /* step, length, note, velocity */
typedef struct {
    chord_t ch[MAXCH];
    uint8_t beat[8][8];
    hook_t hook[MAXHOOK];
    uint8_t nch, nhook, rsv[2];
} section_t;
typedef struct {
    uint32_t magic;
    char name[24];
    uint8_t style, mash, skin, key, scale, bpm, swing, kit;    /* swing 0..100 */
    uint8_t snd[4], vol[NPART], mute;                          /* chord, bass, lead, layer (255: none) */
    uint8_t mac[4][NMACRO];                                    /* 0..100, 50 as designed */
    uint8_t mode, spd, dir, rate, aoct, gate, pat, phrase, bass, dtime;
    uint8_t fx[NFX], filter, dial, spread, sec, motion, space, rsv[6];   /* filter 0..200, 100 open; dial 8: no inversion */
    section_t s[NSEC];
} song_t;

/* ---- What the engine plays: a song worked out into notes and sounds ---- */
typedef struct { uint8_t n, bass, len, idx, note[6]; } vchord_t;
typedef struct {
    vchord_t ch[MAXCH];
    uint8_t beat[8][8];
    hook_t hook[MAXHOOK];
    uint8_t nch, nhook, len, drums;                            /* len: steps in the loop */
} esec_t;
typedef struct {
    patch_t p[4];
    esec_t s[NSEC];
    const char *phc, *phb;                                     /* the comping phrase and its bass line, or NULL */
    float bpm, swing, spd, gate, vol[NPART], fx[NFX], filter, dtime;
    uint8_t layer, mode, dir, rate, aoct, pat, bass, kit;
} bank_t;

/* ---- Engine calls (from the main loop) ---- */
enum { C_CHORD, C_CHORD_OFF, C_LEAD, C_LEAD_OFF, C_HIT, C_PLAY, C_STOP, C_PANIC, C_SECTION, C_BANK,
       C_PUNCH, C_BEND, C_BASS_NOW };
enum { P_STUT = 7, P_TAPE = 8, P_DIVE = 16, P_RISE = 32, P_CRUSH = 64, P_ECHO = 128, P_WASH = 256 };   /* low bits: stutter length 1..5 */
typedef struct { uint8_t t, a, b, c; uint8_t note[6]; int16_t v; } ecmd_t;

typedef struct {                                               /* what the screen shows; written by the engine */
    volatile uint32_t step, clkq;                              /* sixteenths since play; the same in 1/256 */
    volatile uint32_t secpos;                                  /* step inside the section */
    volatile uint32_t hits;                                    /* bit i: drum i was hit (the screen clears) */
    volatile uint8_t playing, si, ci, next, count, held, order_i, banked;
    volatile float pump, level;
    volatile uint8_t voices, maxv;
} estat_t;
extern estat_t est;
extern volatile uint8_t eng_song_mode, eng_trans, eng_fills, eng_metro, eng_rec_hush;
extern volatile float eng_human;

void eng_init(void);
void eng_cook(patch_t *p);                                     /* after any change to a patch: its curves, worked out once */
int eng_cmd(const ecmd_t *c);
bank_t *eng_bank(void);                                        /* the bank now playing, or the one waiting to */
bank_t *eng_free_bank(void);                                   /* one to write a new song into */
void eng_queue(bank_t *b, int at_bar);                         /* and play it: now, or from the next bar */
void eng_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void eng_silence(void);
void eng_overload(void);                                       /* a block took nearly all its time: sound fewer voices */
/* the app gives this: a note out over MIDI, from the audio interrupt */
void eng_note_out(uint32_t part, uint32_t note, uint32_t vel);
extern const kit_t *eng_kits;                                  /* data.h's KIT, given by the app */

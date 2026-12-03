/* Deterministic regressions for the block decoder.
 *
 * 1. A stored block followed by a compressed block.  The uncompressed path
 *    moved the output pointer without shrinking the remaining output size, so
 *    the next block was decoded with an output end past the caller's buffer.
 *    Here the second block simply does not fit: a correct decoder has to
 *    return an error, and a decoder that forgot to shrink the budget returns
 *    success after writing past the end of the buffer (which AddressSanitizer
 *    reports, and which the return value also gives away).
 *
 *    The stream is built by hand:
 *      [level] [0x80 len(24) stored bytes] [compressed block from another buffer]
 *
 *    Found by zpaq-std against 2.3.1; see NEWS.
 *
 * 2. A match-length extension cut off at the end of the literal stream.  Both
 *    match-length branches read the two (or three) bytes of a 254 (or 255)
 *    extension without first checking that they fit in the input, so a block
 *    that ends right after the 254 read past it.  The blocks are built by
 *    hand and a correct decoder returns an error; on the buggy decoder the
 *    return value might be an error too (a later stream is empty), so the
 *    read itself is what the sanitizer jobs catch.
 *
 *    Found by the nightly fuzzer against 2.3.2; see NEWS.
 *
 * SPDX-License-Identifier: GPL-2.0
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lizard_compress.h"
#include "lizard_decompress.h"

#define STORED_SIZE  140000
#define SECOND_SIZE  200000
#define OUT_SIZE     300000                       /* less than STORED + SECOND */
#define TOTAL        (STORED_SIZE + SECOND_SIZE)

static void fill_stored(unsigned char* p)
{
    unsigned s = 1;
    int i;
    for (i = 0; i < STORED_SIZE; i++) { s = s * 1103515245u + 12345u; p[i] = (unsigned char)(s >> 16); }
}

static void fill_text(unsigned char* p)
{
    static const char text[] = "the quick brown fox jumps over the lazy dog, again and again. ";
    int i;
    for (i = 0; i < SECOND_SIZE; i++) p[i] = (unsigned char)text[i % (sizeof(text) - 1)];
}

/* Blocks whose last sequence is a match-length extension with its length bytes
 * missing: the 254 byte is the last literal byte.  The literal stream is the
 * last part of the input, so the missing bytes are past the end of it.
 *
 * Layout: [level][no Huffman streams][len][offset16][offset24 lengths]
 *         [flags][literals] */
static int test_truncated_match_length(void)
{
    /* Token 31 (24-bit offset, long match): its match length comes from the
       literal stream, and 254 asks for two more bytes that are not there. */
    static const unsigned char long_off[] = {
        23,                                 /* level -23 (LIZv1) */
        0x00,                               /* every stream is stored raw */
        0x00, 0x00, 0x00,                   /* length stream: empty */
        0x00, 0x00, 0x00,                   /* offset16 stream: empty */
        0x00, 0x00, 0x00,                   /* offset24 stream: empty */
        0x01, 0x00, 0x00, 0x1F,             /* flags: one token, 31 */
        0x01, 0x00, 0x00, 0xFE              /* literals: one byte, 254 */
    };
    /* Token 127 (short match, 12 literals): the literal-length extension is
       followed by the match-length one, and 254 again ends the input. */
    static const unsigned char short_match[] = {
        23,
        0x00,
        0x00, 0x00, 0x00,
        0x00, 0x00, 0x00,
        0x00, 0x00, 0x00,
        0x01, 0x00, 0x00, 0x7F,             /* flags: one token, 127 */
        0x0E, 0x00, 0x00,                   /* literals stream: 14 bytes */
        0x05,                               /* 7 + 5 = 12 literal bytes */
        'a', 'a', 'a', 'a', 'a', 'a', 'a', 'a', 'a', 'a', 'a', 'a',
        0xFE                                /* match length: 254 */
    };
    const unsigned char* const cases[2] = { long_off, short_match };
    const int sizes[2] = { (int)sizeof(long_off), (int)sizeof(short_match) };
    unsigned char out[64];
    int i, failed = 0;

    for (i = 0; i < 2; i++) {
        int dsize = Lizard_decompress_safe((const char*)cases[i], (char*)out, sizes[i], (int)sizeof(out));
        if (dsize >= 0) { printf("FAIL: truncated match length %d decoded (%d bytes)\n", i + 1, dsize); failed++; }
    }
    return failed;
}

int main(void)
{
    unsigned char* stored = malloc(STORED_SIZE);
    unsigned char* text = malloc(SECOND_SIZE);
    unsigned char* out = malloc(OUT_SIZE);          /* exactly the caller's buffer */
    unsigned char* second = malloc((size_t)Lizard_compressBound(SECOND_SIZE));
    unsigned char* stream = malloc((size_t)Lizard_compressBound(TOTAL) + SECOND_SIZE + 16);
    int level, failed = 0, checked = 0;

    if (!stored || !text || !out || !second || !stream) { printf("allocation failure\n"); return 1; }
    fill_stored(stored);
    fill_text(text);

    for (level = 10; level <= 49; level++) {
        int secondSize, off = 0, dsize;

        /* A compressed block for the second half. */
        secondSize = Lizard_compress((const char*)text, (char*)second, SECOND_SIZE,
                                     Lizard_compressBound(SECOND_SIZE), level);
        if (secondSize <= 1) { printf("FAIL: level -%d cannot compress the second block\n", level); failed++; continue; }
        if ((unsigned char)second[0] != (unsigned char)level) {
            printf("FAIL: level -%d: the block does not start with the level\n", level); failed++; continue;
        }

        /* [level][stored block][compressed block] */
        stream[off++] = (unsigned char)level;
        stream[off++] = 0x80;                              /* LIZARD_FLAG_UNCOMPRESSED */
        stream[off++] = (unsigned char)(STORED_SIZE & 0xFF);
        stream[off++] = (unsigned char)((STORED_SIZE >> 8) & 0xFF);
        stream[off++] = (unsigned char)((STORED_SIZE >> 16) & 0xFF);
        memcpy(stream + off, stored, STORED_SIZE); off += STORED_SIZE;
        memcpy(stream + off, second + 1, (size_t)(secondSize - 1)); off += secondSize - 1;

        /* The output buffer is exactly OUT_SIZE: the second block cannot fit. */
        dsize = Lizard_decompress_safe((const char*)stream, (char*)out, off, OUT_SIZE);
        if (dsize >= 0) {
            printf("FAIL: level -%d decoded %d bytes into a %d byte buffer\n", level, dsize, OUT_SIZE);
            failed++;
            continue;
        }
        checked++;
    }

    free(stored); free(text); free(out); free(second); free(stream);

    failed += test_truncated_match_length();

    if (failed) { printf("FAILED: %d case(s)\n", failed); return 1; }
    printf("OK: %d levels, stored block followed by a compressed one that does not fit, and 2 truncated match lengths\n", checked);
    return 0;
}

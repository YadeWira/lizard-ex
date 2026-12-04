/*
  Lizardcli - Lizard Command Line Interface
  Copyright (C) Yann Collet 2011-2016
  Copyright (C) Przemyslaw Skibinski 2016-2017

  GPL v2 License

  This program is free software; you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation; either version 2 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License along
  with this program; if not, write to the Free Software Foundation, Inc.,
  51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.

  You can contact the author at :
  - Lizard source repository : https://github.com/inikep/lizard
*/
/*
  Note : this is stand-alone program.
  It is not part of Lizard compression library, it is a user program of the Lizard library.
  The license of Lizard library is BSD.
  The license of xxHash library is BSD.
  The license of this compression CLI program is GPLv2.
*/


/****************************
*  Includes
*****************************/
#include "platform.h" /* Compiler options, IS_CONSOLE */
#include "util.h"     /* UTIL_HAS_CREATEFILELIST, UTIL_createFileList */
#include <stdio.h>    /* fprintf, getchar */
#include <stdlib.h>   /* exit, calloc, free */
#include <string.h>   /* strcmp, strlen */
#include <errno.h>    /* errno, strerror */
#include "bench.h"    /* BMK_benchFile, BMK_SetNbIterations, BMK_SetBlocksize, BMK_SetPause */
#include "lizardio.h"    /* LizardIO_compressFilename, LizardIO_decompressFilename, LizardIO_compressMultipleFilenames */
#include "lizard_compress.h" /* LizardHC_DEFAULT_CLEVEL, LIZARD_VERSION_STRING */
#include "lizard_decompress.h" /* Lizard_decompress_safe */



/*****************************
*  Constants
******************************/

#define PROGRAM_NAME "lizard"
#define PROGRAM_VERSION LIZARD_VERSION_STRING
#define COMPRESSOR_NAME "Lizard command line interface"
#define AUTHOR "Y.Collet & P.Skibinski"
#define WELCOME_MESSAGE "%s %i-bit %s (%s)\n", COMPRESSOR_NAME, (int)(sizeof(void*)*8), LIZARD_VERSION_STRING, __DATE__
#define LIZARD_EXTENSION ".liz"
#define LIZARDCAT "lizardcat"
#define UNLIZARD "unlizard"

#define KB *(1U<<10)
#define MB *(1U<<20)
#define GB *(1U<<30)

#define LIZARD_BLOCKSIZEID_DEFAULT 4


/*-************************************
*  Macros
***************************************/
#define PRINT_STDOUT(...)      fprintf(stdout, __VA_ARGS__)
#define DISPLAY(...)           fprintf(stderr, __VA_ARGS__)
#define DISPLAYLEVEL(l, ...)   if (displayLevel>=l) { DISPLAY(__VA_ARGS__); }
static unsigned displayLevel = 2;   /* 0 : no display ; 1: errors only ; 2 : downgradable normal ; 3 : non-downgradable normal; 4 : + information */


/*-************************************
*  Exceptions
***************************************/
#define DEBUG 0
#define DEBUGOUTPUT(...) if (DEBUG) DISPLAY(__VA_ARGS__);
#define EXM_THROW(error, ...)                                             \
{                                                                         \
    DEBUGOUTPUT("Error defined at %s, line %i : \n", __FILE__, __LINE__); \
    DISPLAYLEVEL(1, "Error %i : ", error);                                \
    DISPLAYLEVEL(1, __VA_ARGS__);                                         \
    DISPLAYLEVEL(1, "\n");                                                \
    exit(error);                                                          \
}


/*-************************************
*  Version modifiers
***************************************/
#define EXTENDED_ARGUMENTS
#define EXTENDED_HELP
#define EXTENDED_FORMAT
#define DEFAULT_COMPRESSOR   LizardIO_compressFilename
#define DEFAULT_DECOMPRESSOR LizardIO_decompressFilename
int LizardIO_compressFilename_Legacy(const char* input_filename, const char* output_filename, int compressionlevel);   /* hidden function */


/*-***************************
*  Functions
*****************************/
static int usage(const char* exeName)
{
    PRINT_STDOUT( "Usage :\n");
    PRINT_STDOUT( "      %s [arg] [input] [output]\n", exeName);
    PRINT_STDOUT( "\n");
    PRINT_STDOUT( "input   : a filename\n");
    PRINT_STDOUT( "          with no FILE, or when FILE is - or %s, read standard input\n", stdinmark);
    PRINT_STDOUT( "commands :\n");
    PRINT_STDOUT( "  a FILE... : compress (same as -z)\n");
    PRINT_STDOUT( "  x FILE... : decompress (same as -d)\n");
    PRINT_STDOUT( "  t FILE... : test integrity (same as -t)\n");
    PRINT_STDOUT( "  list FILE... : one line per frame\n");
    PRINT_STDOUT( "  info FILE... : describe any file\n");
    PRINT_STDOUT( "  bench FILE... : benchmark (same as -b)\n");
    PRINT_STDOUT( "  selftest : internal round trips\n");
    PRINT_STDOUT( "Arguments :\n");
    PRINT_STDOUT( " -10...-19 : compression method fastLZ4 = 16-bit bytewise codewords\n");
    PRINT_STDOUT( "             higher number == more compression but slower\n");
    PRINT_STDOUT( " -20...-29 : compression method LIZv1 = 24-bit bytewise codewords\n");
#ifndef LIZARD_NO_HUFFMAN
    PRINT_STDOUT( " -30...-39 : compression method fastLZ4 + Huffman\n");
    PRINT_STDOUT( " -40...-49 : compression method LIZv1 + Huffman\n");
#endif
    PRINT_STDOUT( " -d     : decompression (default for %s extension)\n", LIZARD_EXTENSION);
    PRINT_STDOUT( " -z     : force compression\n");
    PRINT_STDOUT( " -f     : overwrite output without prompting \n");
    PRINT_STDOUT( " -o FILE : write to FILE (exact path; the value is a separate argument)\n");
    PRINT_STDOUT( "--rm    : remove source file(s) after successful de/compression \n");
    PRINT_STDOUT( " -h/-H  : display help/long help and exit\n");
    return 0;
}

static int usage_command(const char* exeName, const char* cmd)
{
    PRINT_STDOUT("%s %s\n\n", exeName, cmd);
    if (!strcmp(cmd, "a")) {
        PRINT_STDOUT("usage: %s a [options] FILE [OUTPUT]\n\n", exeName);
        PRINT_STDOUT("Compress.  FILE gets FILE%s, or OUTPUT/-o, or --output-dir=DIR.\n",
                     LIZARD_EXTENSION);
    } else if (!strcmp(cmd, "x")) {
        PRINT_STDOUT("usage: %s x [options] FILE%s [OUTPUT]\n\n", exeName, LIZARD_EXTENSION);
        PRINT_STDOUT("Decompress.  FILE%s gets FILE, or OUTPUT/-o, or --output-dir=DIR.\n",
                     LIZARD_EXTENSION);
    } else if (!strcmp(cmd, "t")) {
        PRINT_STDOUT("usage: %s t [options] FILE...\n\n", exeName);
        PRINT_STDOUT("Decode and verify in memory; writes nothing.\n");
    } else if (!strcmp(cmd, "list")) {
        PRINT_STDOUT("usage: %s list [FILE...]\n\n", exeName);
        PRINT_STDOUT("One line per frame: compressed size, original size if stored, checksum, block size.\n");
    } else if (!strcmp(cmd, "info")) {
        PRINT_STDOUT("usage: %s info [FILE...]\n\n", exeName);
        PRINT_STDOUT("Describe any file.  A file that is not a lizard stream prints\n");
        PRINT_STDOUT("'not a lizard stream' and exits 0.\n");
    } else if (!strcmp(cmd, "bench")) {
        PRINT_STDOUT("usage: %s bench [options] [FILE...]\n\n", exeName);
        PRINT_STDOUT("Measure compression and decompression on this machine; same as -b.\n");
    } else if (!strcmp(cmd, "selftest")) {
        PRINT_STDOUT("usage: %s selftest\n\n", exeName);
        PRINT_STDOUT("Internal block round trips at several levels and sizes.\n");
    }
    PRINT_STDOUT("\nRun '%s -H' for every option.\n", exeName);
    return 0;
}

static int usage_advanced(const char* exeName)
{
    PRINT_STDOUT(WELCOME_MESSAGE);
    usage(exeName);
    PRINT_STDOUT( "\n");
    PRINT_STDOUT( "Advanced arguments :\n");
    PRINT_STDOUT( " -V     : display Version number and exit\n");
    PRINT_STDOUT( " -v     : verbose mode\n");
    PRINT_STDOUT( " -q     : suppress warnings; specify twice to suppress errors too\n");
    PRINT_STDOUT( " -c     : force write to standard output, even if it is the console\n");
    PRINT_STDOUT( " -t     : test compressed file integrity\n");
    PRINT_STDOUT( " -m     : multiple input files (implies automatic output filenames)\n");
    PRINT_STDOUT( "--output-dir=DIR : put the derived output name inside DIR\n");
#ifdef UTIL_HAS_CREATEFILELIST
    PRINT_STDOUT( " -r     : operate recursively on directories (sets also -m)\n");
#endif
    PRINT_STDOUT( " -B#    : Block size [1-7] = 128KB, 256KB, 1MB, 4MB, 16MB, 64MB, 256MB (default : 4)\n");
    PRINT_STDOUT( " -BD    : Block dependency (improve compression ratio)\n");
    /* PRINT_STDOUT( " -BX    : enable block checksum (default:disabled)\n");   *//* Option currently inactive */
    PRINT_STDOUT( "--no-frame-crc : disable stream checksum (default:enabled)\n");
    PRINT_STDOUT( "--content-size : compressed frame includes original size (default:not present)\n");
    PRINT_STDOUT( "--[no-]sparse  : sparse mode (default:enabled on file, disabled on stdout)\n");
    PRINT_STDOUT( "--json         : list/info: one JSON object per line\n");
    PRINT_STDOUT( "--no-sync      : do not fsync the output and its directory\n");
    PRINT_STDOUT( "--no-verify    : do not re-read a compressed file before renaming it\n");
    PRINT_STDOUT( "--max-output=SIZE, --max-memory=SIZE : refuse to decode more than SIZE (K/M/G)\n");
    PRINT_STDOUT( "--clean-temps  : remove old temporary files before writing\n");
    PRINT_STDOUT( "--color=auto|always|never, --progress=auto|always|never\n");
    PRINT_STDOUT( "Benchmark arguments :\n");
    PRINT_STDOUT( " -b#    : benchmark file(s), using # compression level (default : 1) \n");
    PRINT_STDOUT( " -e#    : test all compression levels from -bX to # (default : 1)\n");
    PRINT_STDOUT( " -i#    : minimum evaluation time in seconds (default : 3s)\n");
    PRINT_STDOUT( " -B#    : cut file into independent blocks of size # bytes [32+]\n");
    PRINT_STDOUT( "                      or predefined block size [1-7] (default: 4)\n");
    EXTENDED_HELP;
    return 0;
}

static int usage_longhelp(const char* exeName)
{
    usage_advanced(exeName);
    PRINT_STDOUT( "\n");
    PRINT_STDOUT( "****************************\n");
    PRINT_STDOUT( "***** Advanced comment *****\n");
    PRINT_STDOUT( "****************************\n");
    PRINT_STDOUT( "\n");
    PRINT_STDOUT( "Which values can [output] have ? \n");
    PRINT_STDOUT( "---------------------------------\n");
    PRINT_STDOUT( "[output] : a filename \n");
    PRINT_STDOUT( "          '%s', or '-' for standard output (pipe mode)\n", stdoutmark);
    PRINT_STDOUT( "          '%s' to discard output (test mode) \n", NULL_OUTPUT);
    PRINT_STDOUT( "[output] can be left empty. In this case, it receives the following value :\n");
    PRINT_STDOUT( "          - a named input always gets the derived name:\n");
    PRINT_STDOUT( "               + for compression, filename%s \n", LIZARD_EXTENSION);
    PRINT_STDOUT( "               + for decompression, the filename without '%s'\n", LIZARD_EXTENSION);
    PRINT_STDOUT( "                    > if input filename has no '%s' extension : error \n", LIZARD_EXTENSION);
    PRINT_STDOUT( "          - use -c, --stdout or '-' to write to standard output\n");
    PRINT_STDOUT( "\n");
    PRINT_STDOUT( "stdin, stdout and the console : \n");
    PRINT_STDOUT( "--------------------------------\n");
    PRINT_STDOUT( "To protect the console from binary flooding (bad argument mistake)\n");
    PRINT_STDOUT( "%s will refuse to read from console, or write to console \n", exeName);
    PRINT_STDOUT( "except if '-c' command is specified, to force output to console \n");
    PRINT_STDOUT( "\n");
    PRINT_STDOUT( "Simple example :\n");
    PRINT_STDOUT( "----------------\n");
    PRINT_STDOUT( "1 : compress 'filename' fast, using default output name 'filename.liz'\n");
    PRINT_STDOUT( "          %s filename\n", exeName);
    PRINT_STDOUT( "\n");
    PRINT_STDOUT( "Short arguments can be aggregated. For example :\n");
    PRINT_STDOUT( "----------------------------------\n");
    PRINT_STDOUT( "2 : compress 'filename' in high compression mode, overwrite output if exists\n");
    PRINT_STDOUT( "          %s -19 -f filename \n", exeName);
    PRINT_STDOUT( "    is equivalent to :\n");
    PRINT_STDOUT( "          %s -19f filename \n", exeName);
    PRINT_STDOUT( "\n");
    PRINT_STDOUT( "%s can be used in 'pure pipe mode'. For example :\n", exeName);
    PRINT_STDOUT( "-------------------------------------\n");
    PRINT_STDOUT( "3 : compress data stream from 'generator', send result to 'consumer'\n");
    PRINT_STDOUT( "          generator | %s | consumer \n", exeName);
    return 0;
}

static int version_info(void)
{
    fprintf(stdout,
           PROGRAM_NAME " " PROGRAM_VERSION "\n"
           "Copyright (C) 2011-2017 " AUTHOR "\n"
           "Program license: GNU GPL version 2 <http://gnu.org/licenses/gpl.html>\n"
           "Library license: 2-Clause BSD <http://opensource.org/license/BSD-2-Clause>\n"
           "This is free software: you are free to change and redistribute it.\n"
           "There is NO WARRANTY, to the extent permitted by law.\n" );
#if defined(__clang__)
    fprintf(stdout, "Compiler: clang " __clang_version__ "\n");
#elif defined(__GNUC__)
    fprintf(stdout, "Compiler: gcc " __VERSION__ "\n");
#elif defined(_MSC_VER)
    fprintf(stdout, "Compiler: MSVC %d\n", (int)_MSC_VER);
#else
    fprintf(stdout, "Compiler: unknown\n");
#endif
#if defined(_WIN32)
    fprintf(stdout, "System: Windows, %d-bit, built %s\n", (int)(sizeof(void*)*8), __DATE__);
#elif defined(__APPLE__)
    fprintf(stdout, "System: macOS, %d-bit, built %s\n", (int)(sizeof(void*)*8), __DATE__);
#elif defined(__linux__)
    fprintf(stdout, "System: Linux, %d-bit, built %s\n", (int)(sizeof(void*)*8), __DATE__);
#else
    fprintf(stdout, "System: unknown, %d-bit, built %s\n", (int)(sizeof(void*)*8), __DATE__);
#endif
    return 0;
}

static int badusage(const char* exeName)
{
    DISPLAYLEVEL(1, "Incorrect parameters\n");
    if (displayLevel >= 1) usage(exeName);
    exit(2);   /* usage error: the c-ex contract reserves 2 for it */
}


static void waitEnter(void)
{
    DISPLAY("Press enter to continue...\n");
    (void)getchar();
}


static const char* lastNameFromPath(const char* path)
{
    const char* name = strrchr(path, '/');
    if (name==NULL) name = strrchr(path, '\\');   /* windows */
    if (name==NULL) return path;
    return name+1;
}

static int g_json = 0;   /* list/info: one JSON object per line */

/* SIZE: decimal bytes, optionally followed by K, M or G (1024-based). */
static unsigned long long parse_size(const char* s)
{
    unsigned long long v = 0;
    int any = 0;
    while (*s >= '0' && *s <= '9') { v = v * 10 + (unsigned)(*s - '0'); s++; any = 1; }
    if (!any) return 0;
    if (*s) {
        unsigned long long mul;
        char const c = *s++;
        if (*s) return 0;
        if (c == 'k' || c == 'K') mul = 1024ULL;
        else if (c == 'm' || c == 'M') mul = 1024ULL * 1024ULL;
        else if (c == 'g' || c == 'G') mul = 1024ULL * 1024ULL * 1024ULL;
        else return 0;
        if (v > (~0ULL) / mul) return 0;
        v *= mul;
    }
    return v;
}

/* auto = 0, always = 1, never = 2; -1 for an unknown value */
static int parse_tri_mode(const char* v)
{
    if (!strcmp(v, "auto")) return 0;
    if (!strcmp(v, "always")) return 1;
    if (!strcmp(v, "never")) return 2;
    return -1;
}

static void json_string(const char* s)
{
    putchar('"');
    for (; *s; s++) {
        unsigned char const c = (unsigned char)*s;
        if (c == '"' || c == '\\') printf("\\%c", c);
        else if (c < 0x20) printf("\\u%04x", (unsigned)c);
        else putchar(c);
    }
    putchar('"');
}


/*-************************************
*  c-ex metadata commands (list, info, selftest)
**************************************/
static unsigned long long read_le(const unsigned char* p, unsigned n)
{
    unsigned long long v = 0;
    unsigned i;
    for (i = 0; i < n; i++) v |= ((unsigned long long)p[i]) << (8 * i);
    return v;
}

typedef struct {
    unsigned version;
    int block_indep;
    int block_checksum;
    int content_checksum;
    int has_content_size;
    unsigned long long content_size;
    unsigned block_id;
    unsigned long long header_size;
} frame_header_t;

static const char* block_size_name(unsigned id)
{
    switch (id) {
    case 1: return "128 KB";
    case 2: return "256 KB";
    case 3: return "1 MB";
    case 4: return "4 MB";
    case 5: return "16 MB";
    case 6: return "64 MB";
    case 7: return "256 MB";
    default: return "invalid size";
    }
}

/* @result : 1 = header read, 0 = not a lizard stream (EOF or other magic),
             -1 = truncated or unsupported header */
static int read_frame_header(FILE* f, frame_header_t* h)
{
    unsigned char b[8];
    unsigned char flg, bd;

    if (fread(b, 1, 4, f) != 4) return 0;
    if (read_le(b, 4) != 0x184D2206U) return 0;
    if (fread(&flg, 1, 1, f) != 1) return -1;
    if (fread(&bd, 1, 1, f) != 1) return -1;

    h->version = (unsigned)(flg >> 6) & 3;
    h->block_indep = (flg >> 5) & 1;
    h->block_checksum = (flg >> 4) & 1;
    h->has_content_size = (flg >> 3) & 1;
    h->content_checksum = (flg >> 2) & 1;
    h->block_id = (unsigned)(bd >> 4) & 7;
    h->content_size = 0;
    h->header_size = 6;
    if (h->version != 1) return -1;
    if (h->has_content_size) {
        if (fread(b, 1, 8, f) != 8) return -1;
        h->content_size = read_le(b, 8);
        h->header_size += 8;
    }
    if (fread(b, 1, 1, f) != 1) return -1;   /* header checksum */
    h->header_size += 1;
    return 1;
}

static int skip_ll(FILE* f, unsigned long long n)
{
    unsigned char buf[65536];
    while (n) {
        size_t const chunk = n > sizeof(buf) ? sizeof(buf) : (size_t)n;
        if (fread(buf, 1, chunk, f) != chunk) return 0;
        n -= chunk;
    }
    return 1;
}

static FILE* open_meta_input(const char* name)
{
    FILE* f;
    if (!strcmp(name, stdinmark)) { SET_BINARY_MODE(stdin); return stdin; }
    f = fopen(name, "rb");
    if (f == NULL) DISPLAYLEVEL(1, "%s: %s\n", name, strerror(errno));
    return f;
}

static int list_file(const char* name)
{
    FILE* const f = open_meta_input(name);
    int frames = 0, failed = 0;

    if (f == NULL) return 1;
    for (;;) {
        frame_header_t h;
        unsigned long long csize;
        int const r = read_frame_header(f, &h);
        if (r == 0) break;                       /* EOF or not ours */
        if (r < 0) { DISPLAYLEVEL(1, "%s: damaged frame header\n", name); failed = 1; break; }
        csize = h.header_size;
        for (;;) {
            unsigned char b[4];
            unsigned long long block;
            if (fread(b, 1, 4, f) != 4) { failed = 1; break; }
            block = read_le(b, 4);
            csize += 4;
            if (block == 0) break;               /* EndMark */
            block &= 0x7FFFFFFFULL;
            if (!skip_ll(f, block)) { failed = 1; break; }
            csize += block;
            if (h.block_checksum) {
                if (!skip_ll(f, 4)) { failed = 1; break; }
                csize += 4;
            }
        }
        if (failed) { DISPLAYLEVEL(1, "%s: truncated frame\n", name); break; }
        if (h.content_checksum) {
            if (!skip_ll(f, 4)) { DISPLAYLEVEL(1, "%s: truncated frame\n", name); failed = 1; break; }
            csize += 4;
        }
        frames++;
        if (g_json) {
            printf("{\"file\":"); json_string(name);
            printf(",\"frame\":%d,\"compressed\":%llu,\"original\":", frames, csize);
            if (h.has_content_size) printf("%llu", h.content_size); else printf("null");
            printf(",\"content_checksum\":%s", h.content_checksum ? "\"xxh32\"" : "null");
            printf(",\"block_size\":"); json_string(block_size_name(h.block_id));
            printf("}\n");
        } else {
            printf("%s: frame %d: %llu bytes compressed, ", name, frames, csize);
            if (h.has_content_size) printf("%llu bytes original, ", h.content_size);
            else printf("original size not stored, ");
            printf("%s, block size %s\n",
                   h.content_checksum ? "XXH32 content checksum" : "no content checksum",
                   block_size_name(h.block_id));
        }
    }
    if (f != stdin) fclose(f);
    if (failed) return 1;
    if (frames == 0) { DISPLAYLEVEL(1, "%s: not a lizard stream\n", name); return 1; }
    return 0;
}

static int info_file(const char* name)
{
    FILE* const f = open_meta_input(name);
    frame_header_t h;
    int r;

    if (f == NULL) return 1;
    r = read_frame_header(f, &h);
    if (f != stdin) fclose(f);
    if (r == 0) {
        if (g_json) {
            printf("{\"file\":"); json_string(name);
            printf(",\"format\":\"other\"}\n");
        } else printf("%s: not a lizard stream\n", name);
        return 0;
    }
    if (r < 0) { DISPLAYLEVEL(1, "%s: damaged frame header\n", name); return 1; }
    if (g_json) {
        printf("{\"file\":"); json_string(name);
        printf(",\"format\":\"lizard\",\"version\":%u", h.version);
        printf(",\"block_independent\":%s", h.block_indep ? "true" : "false");
        printf(",\"original\":");
        if (h.has_content_size) printf("%llu", h.content_size); else printf("null");
        printf(",\"content_checksum\":%s", h.content_checksum ? "\"xxh32\"" : "null");
        printf(",\"block_checksum\":%s", h.block_checksum ? "true" : "false");
        printf(",\"block_size\":"); json_string(block_size_name(h.block_id));
        printf("}\n");
    } else {
        printf("%s: lizard frame, version %u, blocks %s, ", name, h.version,
               h.block_indep ? "independent" : "linked");
        if (h.has_content_size) printf("%llu bytes original, ", h.content_size);
        else printf("original size not stored, ");
        printf("%s, block checksum %s, block size %s\n",
               h.content_checksum ? "XXH32 content checksum" : "no content checksum",
               h.block_checksum ? "on" : "off",
               block_size_name(h.block_id));
    }
    return 0;
}

static int list_info_files(int const is_list, const char** names, unsigned n)
{
    unsigned i;
    int failed = 0;
    if (n == 0) return is_list ? list_file(stdinmark) : info_file(stdinmark);
    for (i = 0; i < n; i++)
        failed += is_list ? list_file(names[i]) : info_file(names[i]);
    return failed ? 1 : 0;
}

static int self_test(void)
{
    static const int levels[] = { 10, 20, 30, 40, 49 };
    static const size_t sizes[] = { 1, 7, 64, 1000, 70000 };
    unsigned i, j;
    int cases = 0;

    for (i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        size_t const n = sizes[i];
        unsigned char* const src = (unsigned char*)malloc(n);
        unsigned char* const out = (unsigned char*)malloc(n);
        if (src == NULL || out == NULL) {
            free(src); free(out);
            DISPLAYLEVEL(1, "selftest: allocation failure\n");
            return 1;
        }
        for (j = 0; j < n; j++) src[j] = (unsigned char)((j * 31u + (j >> 8)) & 0xFF);
        for (j = 0; j < sizeof(levels) / sizeof(levels[0]); j++) {
            int const bound = Lizard_compressBound((int)n);
            unsigned char* const c = (unsigned char*)malloc((size_t)bound);
            int csize, dsize;
            if (c == NULL) {
                free(src); free(out);
                DISPLAYLEVEL(1, "selftest: allocation failure\n");
                return 1;
            }
            csize = Lizard_compress((const char*)src, (char*)c, (int)n, bound, levels[j]);
            dsize = (csize > 0) ?
                Lizard_decompress_safe((const char*)c, (char*)out, csize, (int)n) : -1;
            if (csize <= 0 || dsize != (int)n || memcmp(src, out, n) != 0) {
                DISPLAYLEVEL(1, "selftest: block round trip failed at level -%d, %u bytes\n",
                             levels[j], (unsigned)n);
                free(c); free(src); free(out);
                return 1;
            }
            free(c);
            cases++;
        }
        free(src); free(out);
    }
    printf("selftest: OK (%d block round trips)\n", cases);
    return 0;
}


/*! readU32FromChar() :
    @return : unsigned integer value reach from input in `char` format
    Will also modify `*stringPtr`, advancing it to position where it stopped reading.
    Note : this function can overflow if result > MAX_UINT */
static unsigned readU32FromChar(const char** stringPtr)
{
    unsigned result = 0;
    while ((**stringPtr >='0') && (**stringPtr <='9'))
        result *= 10, result += **stringPtr - '0', (*stringPtr)++ ;
    return result;
}

typedef enum { om_auto, om_compress, om_decompress, om_test, om_bench,
               om_list, om_info, om_selftest } operationMode_e;

int main(int argc, const char** argv)
{
    int i,
        cLevel=1,
        cLevelLast=1,
        forceStdout=0,
        main_pause=0,
        multiple_inputs=0,
        after_options=0,
        command_seen=0,
        benchBlockBytes=0,
        output_is_derived=0,
        output_from_o=0,
        operationResult=0;
    operationMode_e mode = om_auto;
    const char* input_filename = NULL;
    const char* output_filename= NULL;
    const char* output_dir = NULL;
    const char* command_name = NULL;
    char* dynNameSpace = NULL;
    const char** inFileNames = (const char**) calloc(argc, sizeof(char*));
    unsigned ifnIdx=0;
    const char nullOutput[] = NULL_OUTPUT;
    const char extension[] = LIZARD_EXTENSION;
    size_t blockSize = LizardIO_setBlockSizeID(LIZARD_BLOCKSIZEID_DEFAULT);
    const char* const exeName = lastNameFromPath(argv[0]);
#ifdef UTIL_HAS_CREATEFILELIST
    const char** extendedFileList = NULL;
    char* fileNamesBuf = NULL;
    unsigned fileNamesNb, recursive=0;
#endif

    /* Init */
    if (inFileNames==NULL) {
        DISPLAY("Allocation error : not enough memory \n");
        return 1;
    }
    inFileNames[0] = stdinmark;
    LizardIO_setOverwrite(0);

    /* lizardcat predefined behavior */
    if (!strcmp(exeName, LIZARDCAT)) {
        mode = om_decompress;
        LizardIO_setOverwrite(1);
        forceStdout=1;
        output_filename=stdoutmark;
        displayLevel=1;
        multiple_inputs=1;
    }
    if (!strcmp(exeName, UNLIZARD)) { mode = om_decompress; }

    /* command switches */
    for(i=1; i<argc; i++) {
        const char* argument = argv[i];

        if(!argument) continue;   /* Protection if argument empty */

        /* Short commands (note : aggregated short commands are allowed) */
        if (argument[0]=='-') {
            /* '-' means stdin/stdout */
            if (argument[1]==0) {
                if (!input_filename) input_filename=stdinmark;
                else output_filename=stdoutmark;
                continue;
            }

            /* "--" ends the options: what follows is a file name, even if it
               is the name of a command ("a", "x", "t"). */
            if ((argument[1]=='-') && (argument[2]==0)) { after_options=1; continue; }

            /* long commands (--long-word) */
            if (argument[1]=='-') {
                if (!strncmp(argument, "--output-dir=", 13)) { output_dir = argument+13; continue; }
                if (!strcmp(argument, "--output-dir")) {
                    if (i+1 >= argc) badusage(exeName);
                    output_dir = argv[++i];
                    continue;
                }
                if (!strcmp(argument,  "--compress")) { mode = om_compress; continue; }
                if ((!strcmp(argument, "--decompress"))
                    || (!strcmp(argument, "--uncompress"))) { mode = om_decompress; continue; }
                if (!strcmp(argument,  "--multiple")) { multiple_inputs = 1; continue; }
                if (!strcmp(argument,  "--test")) { mode = om_test; continue; }
                if (!strcmp(argument,  "--force")) { LizardIO_setOverwrite(1); continue; }
                if (!strcmp(argument,  "--no-force")) { LizardIO_setOverwrite(0); continue; }
                if (!strcmp(argument,  "--no-sync")) { LizardIO_setNoSync(1); continue; }
                if (!strcmp(argument,  "--verify")) { LizardIO_setVerify(1); continue; }
                if (!strcmp(argument,  "--clean-temps")) { LizardIO_setCleanTemps(1); continue; }
                if (!strncmp(argument, "--color=", 8)) {
                    int const m = parse_tri_mode(argument + 8);
                    if (m < 0) badusage(exeName);
                    LizardIO_setColorMode(m);
                    continue;
                }
                if (!strcmp(argument,  "--color")) {
                    int m;
                    if (i+1 >= argc) badusage(exeName);
                    m = parse_tri_mode(argv[++i]);
                    if (m < 0) badusage(exeName);
                    LizardIO_setColorMode(m);
                    continue;
                }
                if (!strcmp(argument,  "--no-color")) { LizardIO_setColorMode(2); continue; }
                if (!strncmp(argument, "--progress=", 11)) {
                    int const m = parse_tri_mode(argument + 11);
                    if (m < 0) badusage(exeName);
                    LizardIO_setProgressMode(m);
                    continue;
                }
                if (!strcmp(argument,  "--progress")) {
                    int m;
                    if (i+1 >= argc) badusage(exeName);
                    m = parse_tri_mode(argv[++i]);
                    if (m < 0) badusage(exeName);
                    LizardIO_setProgressMode(m);
                    continue;
                }
                if (!strcmp(argument,  "--no-progress")) { LizardIO_setProgressMode(2); continue; }
                if (!strncmp(argument, "--max-output=", 13) || !strncmp(argument, "--max-memory=", 13)) {
                    unsigned long long const n = parse_size(argument + 13);
                    if (n == 0) badusage(exeName);
                    LizardIO_setMaxOutput(n);
                    continue;
                }
                if (!strcmp(argument, "--max-output") || !strcmp(argument, "--max-memory")) {
                    unsigned long long n;
                    if (i+1 >= argc) badusage(exeName);
                    n = parse_size(argv[++i]);
                    if (n == 0) badusage(exeName);
                    LizardIO_setMaxOutput(n);
                    continue;
                }
                if (!strcmp(argument,  "--no-verify")) { LizardIO_setVerify(0); continue; }
                if (!strcmp(argument,  "--sync")) { LizardIO_setNoSync(0); continue; }
                if ((!strcmp(argument, "--stdout"))
                    || (!strcmp(argument, "--to-stdout"))) { forceStdout=1; output_filename=stdoutmark; continue; }
                if (!strcmp(argument,  "--frame-crc")) { LizardIO_setStreamChecksumMode(1); continue; }
                if (!strcmp(argument,  "--no-frame-crc")) { LizardIO_setStreamChecksumMode(0); continue; }
                if (!strcmp(argument,  "--content-size")) { LizardIO_setContentSize(1); continue; }
                if (!strcmp(argument,  "--no-content-size")) { LizardIO_setContentSize(0); continue; }
                if (!strcmp(argument,  "--json")) { g_json = 1; LizardIO_setProgressMode(2); continue; }
                if (!strcmp(argument,  "--sparse")) { LizardIO_setSparseFile(2); continue; }
                if (!strcmp(argument,  "--no-sparse")) { LizardIO_setSparseFile(0); continue; }
                if (!strcmp(argument,  "--verbose")) { displayLevel++; continue; }
                if (!strcmp(argument,  "--quiet")) { if (displayLevel) displayLevel--; continue; }
                if (!strcmp(argument,  "--version")) { version_info(); goto _cleanup; }
                if (!strcmp(argument,  "--help")) {
                    if (command_name) usage_command(exeName, command_name);
                    else usage_advanced(exeName);
                    goto _cleanup;
                }
                if (!strcmp(argument,  "--keep")) { LizardIO_setRemoveSrcFile(0); continue; }   /* keep source file (default) */
                if (!strcmp(argument,  "--rm")) { LizardIO_setRemoveSrcFile(1); continue; }
            }

            while (argument[1]!=0) {
                argument ++;

                if ((*argument>='0') && (*argument<='9')) {
                    cLevel = readU32FromChar(&argument);
                    argument--;
                    continue;
                }


                switch(argument[0])
                {
                    /* Display help */
                case 'h': if (command_name) usage_command(exeName, command_name);
                          else usage_advanced(exeName);
                          goto _cleanup;
                case 'H': if (command_name) usage_command(exeName, command_name);
                          else usage_longhelp(exeName);
                          goto _cleanup;
                    /* Display version info */
                case 'V': version_info(); goto _cleanup;

                case 'e':
                    argument++;
                    cLevelLast = readU32FromChar(&argument);
                    argument--;
                    break;

                    /* Compression (default) */
                case 'z': mode = om_compress; break;

                    /* Decoding */
                case 'd': mode = om_decompress; break;

                    /* Force stdout, even if stdout==console */
                case 'c': forceStdout=1; output_filename=stdoutmark; break;

                    /* Test integrity */
                case 't': mode = om_test; break;

                    /* Overwrite */
                case 'f': LizardIO_setOverwrite(1); break;

                    /* Exact output path; the value is the next argument,
                       never glued (-oFILE is rejected). */
                case 'o':
                    if (argument[1] != 0) badusage(exeName);
                    if (i+1 >= argc) badusage(exeName);
                    output_filename = argv[++i];
                    if (!strcmp(output_filename, "-")) output_filename = stdoutmark;
                    output_from_o = 1;
                    break;

                    /* Verbose mode */
                case 'v': displayLevel++; break;

                    /* Quiet mode */
                case 'q': if (displayLevel) displayLevel--; break;

                    /* keep source file (default anyway, so useless) (for xz/lzma compatibility) */
                case 'k': LizardIO_setRemoveSrcFile(0); break;

                    /* Modify Block Properties */
                case 'B':
                    while (argument[1]!=0) {
                        int exitBlockProperties=0;
                        switch(argument[1])
                        {
                        case 'D': LizardIO_setBlockMode(LizardIO_blockLinked); argument++; break;
                        case 'X': LizardIO_setBlockChecksumMode(1); argument ++; break;   /* disabled by default */
                        default :
                            if (argument[1] < '0' || argument[1] > '9') {
                                exitBlockProperties=1;
                                break;
                            } else {
                                unsigned B;
                                argument++;
                                B = readU32FromChar(&argument);
                                argument--;
                                if (B < 1) badusage(exeName);
                                if (B <= 7) {
                                    blockSize = LizardIO_setBlockSizeID(B);
                                    BMK_SetBlockSize(blockSize);
                                    DISPLAYLEVEL(2, "using blocks of size %u KB \n", (U32)(blockSize>>10));
                                } else {
                                    if (B < 32) badusage(exeName);
                                    BMK_SetBlockSize(B);
                                    benchBlockBytes = (int)B;
                                }
                                break;
                            }
                        }
                        if (exitBlockProperties) break;
                    }
                    break;

                    /* Benchmark */
                case 'b': mode = om_bench; multiple_inputs=1;
                    break;

#ifdef UTIL_HAS_CREATEFILELIST
                    /* recursive */
                case 'r': recursive=1;
                    /* fallthrough */
#endif
                    /* Treat non-option args as input files.  See https://code.google.com/p/lizard/issues/detail?id=151 */
                    /* fallthrough */
                case 'm': multiple_inputs=1;
                    break;

                    /* Modify Nb Seconds (benchmark only) */
                case 'i':
                    {   unsigned iters;
                        argument++;
                        iters = readU32FromChar(&argument);
                        argument--;
                        BMK_setNotificationLevel(displayLevel);
                        BMK_SetNbSeconds(iters);   /* notification if displayLevel >= 3 */
                    }
                    break;

                    /* Pause at the end (hidden option) */
                case 'p': main_pause=1; break;

                    /* Specific commands for customized versions */
                EXTENDED_ARGUMENTS;

                    /* Unrecognised command */
                default : badusage(exeName);
                }
            }
            continue;
        }

        /* The first bare argument is the c-ex command, when it is one.  A
           file whose name is "a", "x" or "t" is passed as ./a or after --. */
        if (!command_seen && !input_filename && !multiple_inputs && !after_options) {
            operationMode_e m = om_auto;
            if (!strcmp(argument, "a")) m = om_compress;
            else if (!strcmp(argument, "x")) m = om_decompress;
            else if (!strcmp(argument, "t")) m = om_test;
            else if (!strcmp(argument, "list")) m = om_list;
            else if (!strcmp(argument, "info")) m = om_info;
            else if (!strcmp(argument, "bench")) m = om_bench;
            else if (!strcmp(argument, "selftest")) m = om_selftest;
            if (m != om_auto) {
                mode = m;
                command_name = argument;
                command_seen = 1;
                if (mode == om_bench || mode == om_list || mode == om_info)
                    multiple_inputs = 1;   /* every following bare argument is a file */
                continue;
            }
        }

        /* Store in *inFileNames[] if -m is used. */
        if (multiple_inputs) { inFileNames[ifnIdx++]=argument; continue; }

        /* Store first non-option arg in input_filename to preserve original cli logic. */
        if (!input_filename) { input_filename=argument; continue; }

        /* Second non-option arg in output_filename to preserve original cli logic. */
        if (!output_filename) {
            output_filename=argument;
            if (!strcmp (output_filename, nullOutput)) output_filename = nulmark;
            continue;
        }

        /* 3rd non-option arg should not exist */
        DISPLAYLEVEL(1, "Warning : %s won't be used ! Do you want multiple input files (-m) ? \n", argument);
    }

    if (benchBlockBytes && mode != om_bench) {
        DISPLAYLEVEL(1, "-B# >= 32 is only for bench mode\n");
        badusage(exeName);
    }

    DISPLAYLEVEL(3, WELCOME_MESSAGE);
    if ((mode == om_compress) || (mode == om_bench)) DISPLAYLEVEL(4, "Blocks size : %i KB\n", (U32)(blockSize>>10));

    if (multiple_inputs) {
        input_filename = inFileNames[0];
#ifdef UTIL_HAS_CREATEFILELIST
        if (recursive) {  /* at this stage, filenameTable is a list of paths, which can contain both files and directories */
            extendedFileList = UTIL_createFileList(inFileNames, ifnIdx, &fileNamesBuf, &fileNamesNb);
            if (extendedFileList) {
                unsigned u;
                for (u=0; u<fileNamesNb; u++) DISPLAYLEVEL(4, "%u %s\n", u, extendedFileList[u]);
                free((void*)inFileNames);
                inFileNames = extendedFileList;
                ifnIdx = fileNamesNb;
            }
        }
#endif
    }

    /* metadata commands */
    if (mode == om_list || mode == om_info) {
        operationResult = list_info_files(mode == om_list, inFileNames, ifnIdx);
        goto _cleanup;
    }
    if (mode == om_selftest) {
        operationResult = self_test();
        goto _cleanup;
    }

    /* benchmark and test modes */
    if (mode == om_bench) {
        if (benchBlockBytes >= 1024) {
            DISPLAYLEVEL(2, "bench: using blocks of size %u KB\n", (U32)benchBlockBytes >> 10);
        } else if (benchBlockBytes > 0) {
            DISPLAYLEVEL(2, "bench: using blocks of size %i bytes\n", benchBlockBytes);
        }
        BMK_setNotificationLevel(displayLevel);
        operationResult = BMK_benchFiles(inFileNames, ifnIdx, cLevel, cLevelLast);
        goto _cleanup;
    }

    if (mode == om_test) {
        LizardIO_setTestMode(1);
        output_filename = nulmark;
        mode = om_decompress;   /* defer to decompress */
    }

    /* compress or decompress */
    if (!input_filename) input_filename = stdinmark;
    /* Check if input is defined as console; trigger an error in this case */
    if (!strcmp(input_filename, stdinmark) && IS_CONSOLE(stdin) ) {
        DISPLAYLEVEL(1, "refusing to read from a console\n");
        exit(1);
    }

    /* if input==stdin and no output defined, stdout becomes default output */
    if (!strcmp(input_filename, stdinmark) && !output_filename)
        output_filename = stdoutmark;

    /* No output filename ==> try to select one automatically (when possible).
       A named input always gets the derived name (FILE.liz / FILE), whatever
       stdout is: writing a compressed stream to a redirected stdout because
       the caller forgot an output name is a footgun.  -c/--stdout and '-'
       are the explicit ways to write to stdout. */
    while ((!output_filename) && (multiple_inputs==0)) {
        if (mode == om_auto) {  /* auto-determine compression or decompression, based on file extension */
            size_t const inSize  = strlen(input_filename);
            size_t const extSize = strlen(LIZARD_EXTENSION);
            size_t const extStart= (inSize > extSize) ? inSize-extSize : 0;
            if (!strcmp(input_filename+extStart, LIZARD_EXTENSION)) mode = om_decompress;
            else mode = om_compress;
        }
        if (mode == om_compress) {   /* compression to file */
            size_t const l = strlen(input_filename);
            dynNameSpace = (char*)calloc(1,l+5);
            if (dynNameSpace==NULL) { perror(exeName); exit(1); }
            strcpy(dynNameSpace, input_filename);
            strcat(dynNameSpace, LIZARD_EXTENSION);
            output_filename = dynNameSpace;
            output_is_derived = 1;
            DISPLAYLEVEL(2, "Compressed filename will be : %s \n", output_filename);
            break;
        }
        if (mode == om_decompress) {/* decompression to file (automatic name will work only if input filename has correct format extension) */
            size_t outl;
            size_t const inl = strlen(input_filename);
            dynNameSpace = (char*)calloc(1,inl+1);
            if (dynNameSpace==NULL) { perror(exeName); exit(1); }
            strcpy(dynNameSpace, input_filename);
            outl = inl;
            if (inl>4)
                while ((outl >= inl-4) && (input_filename[outl] ==  extension[outl-inl+4])) dynNameSpace[outl--]=0;
            if (outl != inl-5) { DISPLAYLEVEL(1, "Cannot determine an output filename\n"); badusage(exeName); }
            output_filename = dynNameSpace;
            output_is_derived = 1;
            DISPLAYLEVEL(2, "Decoding file %s \n", output_filename);
        }
        break;
    }

    /* --output-dir puts a derived name inside DIR.  It is not combined with
       an exact path (-o or a second positional) or with -m (each file has its
       own name; -m support is a later step). */
    if (output_dir) {
        if (!output_is_derived) { DISPLAYLEVEL(1, "--output-dir needs a derived output name\n"); badusage(exeName); }
        {   size_t const dl = strlen(output_dir);
            const char* const base = lastNameFromPath(output_filename);
            size_t const nl = strlen(base);
            int const sep = (dl > 0) && (output_dir[dl-1] != '/') && (output_dir[dl-1] != '\\');
            char* const joined = (char*)calloc(1, dl + (size_t)sep + nl + 1);
            if (joined == NULL) { perror(exeName); exit(1); }
            memcpy(joined, output_dir, dl);
            if (sep) joined[dl] = '/';
            memcpy(joined + dl + (size_t)sep, base, nl + 1);
            free(dynNameSpace);
            dynNameSpace = joined;
            output_filename = joined;
        }
    }

    /* -o is an exact output path, so it cannot be combined with -m. */
    if (multiple_inputs && output_from_o) {
        DISPLAYLEVEL(1, "-o cannot be used with -m\n");
        badusage(exeName);
    }

    /* Check if output is defined as console; trigger an error in this case */
    if (!output_filename) output_filename = "*\\dummy^!//";
    if (!strcmp(output_filename,stdoutmark) && IS_CONSOLE(stdout) && !forceStdout) {
        DISPLAYLEVEL(1, "refusing to write to console without -c\n");
        exit(1);
    }

    /* Downgrade notification level in stdout and multiple file mode */
    if (!strcmp(output_filename,stdoutmark) && (displayLevel==2)) displayLevel=1;
    if ((multiple_inputs) && (displayLevel==2)) displayLevel=1;

    /* IO Stream/File */
    LizardIO_setNotificationLevel(displayLevel);
    if (ifnIdx == 0) multiple_inputs = 0;
    if (mode == om_decompress) {
        if (multiple_inputs)
            operationResult = LizardIO_decompressMultipleFilenames(inFileNames, ifnIdx, !strcmp(output_filename,stdoutmark) ? stdoutmark : LIZARD_EXTENSION);
        else
            operationResult = LizardIO_decompressFilename(input_filename, output_filename);
    } else {   /* compression is default action */
        {
            if (multiple_inputs)
                operationResult = LizardIO_compressMultipleFilenames(inFileNames, ifnIdx, LIZARD_EXTENSION, cLevel);
            else
                operationResult = LizardIO_compressFilename(input_filename, output_filename, cLevel);
        }
    }

_cleanup:
    if (main_pause) waitEnter();
    if (dynNameSpace) free(dynNameSpace);
#ifdef UTIL_HAS_CREATEFILELIST
    if (extendedFileList)
        UTIL_freeFileList(extendedFileList, fileNamesBuf);
    else
#endif
        free((void*)inFileNames);
    return operationResult;
}

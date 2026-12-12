#ifndef EFI_ZLIB_H
#define EFI_ZLIB_H
/* PNG-Export (nur Desktop-Werkzeuge) ist unter UEFI nicht verfuegbar: deflateInit schlaegt immer fehl. */
typedef unsigned int uInt;
typedef struct { const unsigned char *next_in; uInt avail_in; unsigned char *next_out; uInt avail_out; } z_stream;
#define Z_OK 0
#define Z_STREAM_END 1
#define Z_BUF_ERROR (-5)
#define Z_STREAM_ERROR (-2)
#define Z_NO_FLUSH 0
#define Z_FINISH 4
#define deflateInit(s, l) ((void)(s), (void)(l), Z_STREAM_ERROR)
static inline int deflate(z_stream *s, int f) { (void)s; (void)f; return Z_STREAM_ERROR; }
static inline int deflateEnd(z_stream *s) { (void)s; return Z_OK; }
static inline unsigned long crc32(unsigned long c, const unsigned char *b, uInt n) { (void)b; (void)n; return c; }
#endif

#ifndef EFI_STDIO_H
#define EFI_STDIO_H
#include <stddef.h>
#include <stdarg.h>
typedef struct EFI_FILE_IMPL FILE;
extern FILE *efi_stdio_ptrs[3];
#define stdin  (efi_stdio_ptrs[0])
#define stdout (efi_stdio_ptrs[1])
#define stderr (efi_stdio_ptrs[2])
#define EOF (-1)
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define BUFSIZ 512
FILE *fopen(const char *, const char *);
int fclose(FILE *);
size_t fread(void *, size_t, size_t, FILE *);
size_t fwrite(const void *, size_t, size_t, FILE *);
char *fgets(char *, int, FILE *);
int fgetc(FILE *);
int fseek(FILE *, long, int);
long ftell(FILE *);
int feof(FILE *);
int ferror(FILE *);
int fflush(FILE *);
int fputs(const char *, FILE *);
int fputc(int, FILE *);
#define putc fputc
int putchar(int);
int puts(const char *);
int remove(const char *);
int rename(const char *, const char *);
int printf(const char *, ...) __attribute__((format(printf, 1, 2)));
int fprintf(FILE *, const char *, ...) __attribute__((format(printf, 2, 3)));
int sprintf(char *, const char *, ...) __attribute__((format(printf, 2, 3)));
int snprintf(char *, size_t, const char *, ...) __attribute__((format(printf, 3, 4)));
int vprintf(const char *, va_list);
int vfprintf(FILE *, const char *, va_list);
int vsnprintf(char *, size_t, const char *, va_list);
int sscanf(const char *, const char *, ...);
FILE *fmemopen(void *, size_t, const char *);
#endif

#ifndef EFI_SYS_STAT_H
#define EFI_SYS_STAT_H
struct stat { long long st_size; };
static inline int mkdir(const char *p, int m) { (void)p; (void)m; return 0; }
static inline int stat(const char *p, struct stat *s) { (void)p; (void)s; return -1; }
#endif

#ifndef EFI_TIME_H
#define EFI_TIME_H
typedef long long time_t;
typedef long long clock_t;
#define CLOCKS_PER_SEC 1000000
struct tm { int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst; };
time_t time(time_t *);
struct tm *localtime(const time_t *);
struct tm *gmtime(const time_t *);
time_t mktime(struct tm *);     /* Ortszeit = UTC; normalisiert die Felder (z. B. tm_mday = 0) */
double difftime(time_t, time_t);
unsigned long long strftime(char *, unsigned long long, const char *, const struct tm *);
clock_t clock(void);
#endif

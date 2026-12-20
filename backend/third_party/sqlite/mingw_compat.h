#ifndef MEDMATE_SQLITE_MINGW_COMPAT_H
#define MEDMATE_SQLITE_MINGW_COMPAT_H

/* MinGW.org GCC 6.3.0 exports GetTickCount64 in libkernel32.a,
 * but omits its prototype in winbase.h. Declare it cleanly here
 * so official unmodified sqlite3.c compiles cleanly.
 */
#if defined(__MINGW32__) && !defined(__MINGW64_VERSION_MAJOR)
#include <windows.h>
#ifdef __cplusplus
extern "C" {
#endif
WINBASEAPI ULONGLONG WINAPI GetTickCount64(VOID);
#ifdef __cplusplus
}
#endif
#endif

#endif /* MEDMATE_SQLITE_MINGW_COMPAT_H */

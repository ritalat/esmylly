#include "os_info.hh"

#include <stdio.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>

#if defined(_MSC_VER) && _MSC_VER < 1900
/* MSVC before VS2015 doesn't have C99 snprintf and _snprintf doesn't
 * null-terminate on truncation, so everything is manually terminated bellow. */
#define snprintf _snprintf
#endif

/* Defines for ancient Windows SDKs */
#ifndef PROCESSOR_ARCHITECTURE_AMD64
#define PROCESSOR_ARCHITECTURE_AMD64 9
#endif
#ifndef PROCESSOR_ARCHITECTURE_ARM64
#define PROCESSOR_ARCHITECTURE_ARM64 12
#endif
#ifndef IMAGE_FILE_MACHINE_UNKNOWN
#define IMAGE_FILE_MACHINE_UNKNOWN 0
#endif
#ifndef IMAGE_FILE_MACHINE_AMD64
#define IMAGE_FILE_MACHINE_AMD64 0x8664
#endif
#ifndef IMAGE_FILE_MACHINE_ARM64
#define IMAGE_FILE_MACHINE_ARM64 0xAA64
#endif

namespace mly {

typedef LONG (WINAPI *RtlGetVersionPtr)(OSVERSIONINFOW *);
typedef BOOL (WINAPI *IsWow64ProcessPtr)(HANDLE, PBOOL);
typedef BOOL (WINAPI *IsWow64Process2Ptr)(HANDLE, USHORT *, USHORT *);
typedef const char *(CDECL *WineGetVersionPtr)(void);

/* This should work all they way back to Win95/NT4
 * Tested on Win98SE with VC6 */
void getOsInfo(char *buffer, size_t size) {
    OSVERSIONINFOA osvi = {0};
    osvi.dwOSVersionInfoSize = sizeof(osvi);
    SYSTEM_INFO si = {0};
    GetSystemInfo(&si);
    GetVersionExA(&osvi);

    char wine_ver_str[64] = "";
    char wow_str[64] = "";

    HMODULE hNtdll  = GetModuleHandleA("ntdll.dll");
    HMODULE hKernel = GetModuleHandleA("kernel32.dll");

    if (hNtdll) {
        /* GetVersionEx lies on Win8.1+, try getting the real version with RtlGetVersion */
        RtlGetVersionPtr pRtlGetVersion = (RtlGetVersionPtr)GetProcAddress(hNtdll, "RtlGetVersion");
        if (pRtlGetVersion) {
            OSVERSIONINFOW osviW = {0};
            osviW.dwOSVersionInfoSize = sizeof(osviW);
            if (pRtlGetVersion(&osviW) == 0) {
                osvi.dwMajorVersion = osviW.dwMajorVersion;
                osvi.dwMinorVersion = osviW.dwMinorVersion;
                osvi.dwBuildNumber = osviW.dwBuildNumber;
                osvi.dwPlatformId = VER_PLATFORM_WIN32_NT;
            }
        }

        WineGetVersionPtr pWineGetVersion = (WineGetVersionPtr)GetProcAddress(hNtdll, "wine_get_version");
        if (pWineGetVersion) {
            snprintf(wine_ver_str, sizeof(wine_ver_str), ": Wine %s", pWineGetVersion());
            wine_ver_str[sizeof(wine_ver_str) - 1] = '\0';
        }
    }

    if (hKernel) {
        IsWow64Process2Ptr pIsWow64Process2 = (IsWow64Process2Ptr)GetProcAddress(hKernel, "IsWow64Process2");
        IsWow64ProcessPtr pIsWow64Process = (IsWow64ProcessPtr)GetProcAddress(hKernel, "IsWow64Process");

        if (pIsWow64Process2) {
            USHORT processMachine = IMAGE_FILE_MACHINE_UNKNOWN, nativeMachine = 0;
            if (pIsWow64Process2(GetCurrentProcess(), &processMachine, &nativeMachine) &&
                    processMachine != IMAGE_FILE_MACHINE_UNKNOWN) {
                const char *nat =
                    (nativeMachine == IMAGE_FILE_MACHINE_AMD64) ? "x64" :
                    (nativeMachine == IMAGE_FILE_MACHINE_ARM64) ? "Arm64" : "unknown";
                snprintf(wow_str, sizeof(wow_str), " on %s", nat);
                wow_str[sizeof(wow_str) - 1] = '\0';
            }
        } else if (pIsWow64Process) {
            BOOL isWow64 = FALSE;
            if (pIsWow64Process(GetCurrentProcess(), &isWow64) && isWow64) {
                snprintf(wow_str, sizeof(wow_str), " on WoW64");
                wow_str[sizeof(wow_str) - 1] = '\0';
            }
        }
    }

    const char *arch;
    switch (si.wProcessorArchitecture) {
        case PROCESSOR_ARCHITECTURE_AMD64: arch = "x64"; break;
        case PROCESSOR_ARCHITECTURE_INTEL: arch = "x86"; break;
        case PROCESSOR_ARCHITECTURE_ARM64: arch = "Arm64"; break;
        case PROCESSOR_ARCHITECTURE_ARM: arch = "Arm"; break;
        default: arch = "unknown"; break;
    }

    const char *nt = (osvi.dwPlatformId == VER_PLATFORM_WIN32_NT) ? "NT " : "";
    char sp[64] = "";
    if (osvi.szCSDVersion[0] != '\0') {
        snprintf(sp, sizeof(sp), ": %s", osvi.szCSDVersion);
        sp[sizeof(sp) - 1] = '\0';
    }

    /* dwBuildNumber is 16 bits on Win9x */
    unsigned long build = osvi.dwBuildNumber;
    if (osvi.dwPlatformId != VER_PLATFORM_WIN32_NT)
        build &= 0xFFFF;

    snprintf(buffer, size, "Windows %s%lu.%lu (Build %lu%s%s) %s%s",
             nt,
             (unsigned long)osvi.dwMajorVersion,
             (unsigned long)osvi.dwMinorVersion,
             build,
             sp, wine_ver_str, arch, wow_str);
    if (size > 0)
        buffer[size - 1] = '\0';
}

} // namespace mly
#else
#include <sys/utsname.h>

namespace mly {

static void stripQuotes(char *s) {
    size_t len = strlen(s);
    if (len >= 2 && ((s[0] == '"' && s[len-1] == '"') ||
                     (s[0] == '\'' && s[len-1] == '\''))) {
        memmove(s, s + 1, len - 2);
        s[len - 2] = '\0';
    }
}

void getOsInfo(char *buffer, size_t size) {
    char pretty_name[128] = "";
    char name[64] = "";
    char version[64] = "";
    struct utsname un;
    uname(&un);

    FILE *f = fopen("/etc/os-release", "r");
    if (f) {
        char line[256];
        while (fgets(line, sizeof(line), f)) {
            char *nl = strpbrk(line, "\r\n");
            if (nl) *nl = '\0';

            char *eq = strchr(line, '=');
            if (!eq) continue;
            *eq = '\0';
            char *val = eq + 1;
            stripQuotes(val);

            if (strcmp(line, "PRETTY_NAME") == 0) {
                strncpy(pretty_name, val, sizeof(pretty_name) - 1);
            } else if (strcmp(line, "NAME") == 0 && name[0] == '\0') {
                strncpy(name, val, sizeof(name) - 1);
            } else if (strcmp(line, "VERSION") == 0 && version[0] == '\0') {
                strncpy(version, val, sizeof(version) - 1);
            }
        }
        fclose(f);

        if (pretty_name[0] == '\0' && name[0] != '\0') {
            if (version[0] != '\0')
                snprintf(pretty_name, sizeof(pretty_name), "%s %s", name, version);
            else
                strncpy(pretty_name, name, sizeof(pretty_name) - 1);
        }
    }

    if (pretty_name[0] != '\0')
        snprintf(buffer, size, "%s (%s %s) %s",
                 pretty_name, un.sysname, un.release, un.machine);
    else
        snprintf(buffer, size, "%s %s %s",
                 un.sysname, un.release, un.machine);
}

} // namespace mly
#endif

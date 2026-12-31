#pragma once

#if defined(_WIN32)
    #ifdef MYLLY_EXPORTS
        #define MYLLY_API __declspec(dllexport)
    #else
        #define MYLLY_API __declspec(dllimport)
    #endif
#else
    #define MYLLY_API __attribute__((visibility("default")))
#endif

#ifdef MYLLY_NAMESPACE
    #define mly MYLLY_NAMESPACE
#else
    #define mly mly
#endif

#ifdef MYLLY_ENGINE
    #define EsMylly MYLLY_ENGINE
#else
    #define EsMylly EsMylly
#endif

#ifdef MYLLY_HIMMELI
    #define Himmeli MYLLY_HIMMELI
#else
    #define Himmeli Himmeli
#endif

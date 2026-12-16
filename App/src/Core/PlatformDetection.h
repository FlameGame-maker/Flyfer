#pragma once

#if defined(_WIN32)
	#define PLATFORM_WIN32 1
#elif defined(__linux__) && !defined(__ANDROID__)
	#define PLATFORM_LINUX 1
#elif defined(__APPLE__) && defined(__MACH__)
    #include <TargetConditionals.h>
    #if defined(TARGET_OS_MAC) && TARGET_OS_MAC == 1 && (!defined(TARGET_OS_IPHONE) || TARGET_OS_IPHONE == 0)
        #define PLATFORM_MACOS 1
    #else
		#error "Unsupported Mac platform"
	#endif
#else
	#error "Unsupported platform"
#endif
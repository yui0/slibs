/* lvconfig.h - written for the cats-codec libvisual-0.4 compatible library (Linux, POSIX threads). */
#ifndef __LV_CONFIG_H__
#define __LV_CONFIG_H__
#ifndef __cplusplus
# define LV_HAVE_ISO_VARARGS	(1)
#endif
#define LV_HAVE_GNUC_VARARGS	(1)
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
# define VISUAL_BIG_ENDIAN	(1)
# define VISUAL_LITTLE_ENDIAN	(0)
#else
# define VISUAL_BIG_ENDIAN	(0)
# define VISUAL_LITTLE_ENDIAN	(1)
#endif
typedef unsigned long visual_size_t;
#define VISUAL_SIZE_T_FORMAT	"lu"
#if defined(__x86_64__)
# define VISUAL_ARCH_X86_64
#elif defined(__i386__)
# define VISUAL_ARCH_X86
#elif defined(__powerpc__)
# define VISUAL_ARCH_POWERPC
#else
# define VISUAL_ARCH_UNKNOWN
#endif
#define VISUAL_OS_LINUX
#define VISUAL_HAVE_THREADS
#define VISUAL_THREAD_MODEL_POSIX

#endif /* LV_CONFIG_H */

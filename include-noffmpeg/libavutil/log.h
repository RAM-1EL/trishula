// Stage 1 has no FFmpeg: XMA is not decoded (xma_context_silent.cpp). ReXGlue's decoder
// only installs a log callback; this header lets it compile.
#pragma once
#include <stdarg.h>
#define AV_LOG_ERROR 16
#define AV_LOG_WARNING 24
#define AV_LOG_INFO 32
#define AV_LOG_VERBOSE 40
#define AV_LOG_DEBUG 48
static inline void av_log_set_callback(void (*)(void*, int, const char*, va_list)) {}

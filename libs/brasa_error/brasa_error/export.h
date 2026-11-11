#ifndef BRASA_ERROR_API_H
#define BRASA_ERROR_API_H

#include <brasa_core/export.h>

#ifndef BRASA_ERROR_API
#if defined(BRASA_ERROR_STATIC_DEFINE)
#define BRASA_ERROR_API
#elif defined(brasa_error_EXPORTS)
#define BRASA_ERROR_API BRASA_EXPORT_API
#else
#define BRASA_ERROR_API BRASA_IMPORT_API
#endif
#endif

#endif

#ifndef BRASA_CORE_EXPORT_H
#define BRASA_CORE_EXPORT_H

#if defined(_WIN32)
#define BRASA_EXPORT_API __declspec(dllexport)
#define BRASA_IMPORT_API __declspec(dllimport)
#elif defined(__GNUC__) || defined(__clang__)
#define BRASA_EXPORT_API __attribute__((visibility("default")))
#define BRASA_IMPORT_API __attribute__((visibility("default")))
#else
#define BRASA_EXPORT_API
#define BRASA_IMPORT_API
#endif

#endif

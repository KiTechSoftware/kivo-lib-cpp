#ifndef KIVO_H
#define KIVO_H
#include <stddef.h>
#if defined(_WIN32) && defined(KIVO_SHARED)
# ifdef KIVO_BUILDING
#  define KIVO_API __declspec(dllexport)
# else
#  define KIVO_API __declspec(dllimport)
# endif
#else
# define KIVO_API
#endif
#ifdef __cplusplus
extern "C" {
#endif
/* UTF-8 JSON results are owned by the caller. Release with kivo_free.
   NULL indicates a boundary failure. Processing errors are in diagnostics. */
KIVO_API char *kivo_execute(const char *request, size_t length);
KIVO_API void kivo_free(char *response);
/* Source length is a byte count. */
KIVO_API char *kivo_read(const char *source, size_t length);
KIVO_API char *kivo_canonical(const char *source, size_t length);
KIVO_API char *kivo_format(const char *source, size_t length, const char *mode);

/* Typed values borrow storage from their document. All views expire when the
   document is freed. Strings are byte slices and may contain NUL bytes. */
typedef struct kivo_document kivo_document;
typedef struct kivo_value kivo_value;
typedef struct { const char *data; size_t length; } kivo_slice;
typedef struct { kivo_slice namespace_uri, local; } kivo_name;
typedef enum {
    KIVO_NULL, KIVO_BOOLEAN, KIVO_NUMBER, KIVO_STRING, KIVO_OBJECT, KIVO_ARRAY
} kivo_type;
/* On failure, diagnostics may receive an owned JSON response. Free it with
   kivo_free. The diagnostics argument may be NULL. */
KIVO_API kivo_document *kivo_document_read(const char *source, size_t length, char **diagnostics);
KIVO_API void kivo_document_free(kivo_document *document);
KIVO_API const kivo_value *kivo_document_root(const kivo_document *document);
KIVO_API kivo_type kivo_value_type(const kivo_value *value);
KIVO_API kivo_slice kivo_value_text(const kivo_value *value);
KIVO_API size_t kivo_property_count(const kivo_value *value);
KIVO_API const kivo_value *kivo_property_at(const kivo_value *value, size_t index, kivo_name *name);
KIVO_API size_t kivo_attribute_count(const kivo_value *value);
KIVO_API const kivo_value *kivo_attribute_at(const kivo_value *value, size_t index, kivo_name *name);
KIVO_API size_t kivo_array_count(const kivo_value *value);
/* named is set to 0 for an unnamed element, 1 for a named element. */
KIVO_API const kivo_value *kivo_array_at(const kivo_value *value, size_t index, int *named, kivo_name *name);
#ifdef __cplusplus
}
#endif
#endif

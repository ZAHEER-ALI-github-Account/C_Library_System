/*
 * wasm_api.c - the functions the web page calls.
 *
 * JavaScript copies text into memory it gets from api_alloc, passes the
 * address, and reads results back out of WebAssembly memory.
 */
#include "library.h"

#include <stdlib.h>

#define EXPORT(name) __attribute__((export_name(#name))) name

static Library lib;
static int ready;

static Library *get(void)
{
    if (!ready) { lib_init(&lib); ready = 1; }
    return &lib;
}

void *EXPORT(api_alloc)(int size) { return malloc((size_t)size); }
void  EXPORT(api_free)(void *p)   { free(p); }

const char *EXPORT(api_error)(int code) { return lib_error(code); }
int   EXPORT(api_samples)(int today)    { return lib_add_samples(get(), today); }
void  EXPORT(api_clear)(void)           { lib_free(get()); }
int   EXPORT(api_load)(const char *s)   { return lib_load(get(), s); }
char *EXPORT(api_save)(void)            { return lib_save(get()); }
char *EXPORT(api_json)(const char *query, int today) { return lib_to_json(get(), query, today); }

/* An id of 0 means "add a new one". */
int EXPORT(api_put_book)(int id, const char *title, const char *author,
                         const char *isbn, const char *category, int copies)
{
    return id ? lib_update_book(get(), id, title, author, isbn, category, copies)
              : lib_add_book(get(), title, author, isbn, category, copies);
}

int EXPORT(api_put_member)(int id, const char *name, const char *email, const char *phone)
{
    return id ? lib_update_member(get(), id, name, email, phone)
              : lib_add_member(get(), name, email, phone);
}

int EXPORT(api_remove_book)(int id)   { return lib_remove_book(get(), id); }
int EXPORT(api_remove_member)(int id) { return lib_remove_member(get(), id); }
int EXPORT(api_issue)(int book, int member, int today) { return lib_issue(get(), book, member, today); }
int EXPORT(api_return)(int loan, int today) { return lib_return(get(), loan, today); }

/*
 * library.h - core of the library management system.
 *
 * This file knows nothing about terminals, files or browsers. The terminal
 * app (main.c) and the web build (wasm_api.c) both call these functions, so
 * every rule is written once.
 */
#ifndef LIBRARY_H
#define LIBRARY_H

#include <stddef.h>

#define TITLE_LEN    120
#define AUTHOR_LEN   100
#define ISBN_LEN     24
#define CATEGORY_LEN 48
#define NAME_LEN     100
#define EMAIL_LEN    100
#define PHONE_LEN    24

#define LOAN_DAYS     14  /* how long a member keeps a book */
#define FINE_PER_DAY  10  /* rupees for each day late */
#define MAX_LOANS     3   /* books one member can hold at a time */
#define MAX_COPIES    999

typedef struct {
    int  id;
    char title[TITLE_LEN];
    char author[AUTHOR_LEN];
    char isbn[ISBN_LEN];
    char category[CATEGORY_LEN];
    int  copies;
} Book;

typedef struct {
    int  id;
    char name[NAME_LEN];
    char email[EMAIL_LEN];
    char phone[PHONE_LEN];
} Member;

/* Dates are whole days since 1970-01-01, so date arithmetic is subtraction. */
typedef struct {
    int id;
    int book_id;
    int member_id;
    int issued;
    int due;
    int returned;   /* 0 while the book is still out */
    int fine;       /* fixed when the book comes back */
} Loan;

typedef struct {
    Book   *books;   int book_count,   book_cap;
    Member *members; int member_count, member_cap;
    Loan   *loans;   int loan_count,   loan_cap;
    int next_book_id, next_member_id, next_loan_id;
} Library;

/* Functions that can fail return an id or LIB_OK, or a negative LibError. */
typedef enum {
    LIB_OK = 0,
    ERR_MEMORY = -1,
    ERR_EMPTY = -2,
    ERR_TOO_LONG = -3,
    ERR_COPIES = -4,
    ERR_NO_BOOK = -5,
    ERR_NO_MEMBER = -6,
    ERR_NO_LOAN = -7,
    ERR_NO_COPIES = -8,
    ERR_LOAN_LIMIT = -9,
    ERR_ALREADY_HAS = -10,
    ERR_BOOK_OUT = -11,
    ERR_MEMBER_HAS_BOOKS = -12,
    ERR_RETURNED = -13,
    ERR_BAD_DATA = -14,
    ERR_DUPLICATE_ISBN = -15,
    ERR_HAS_OVERDUE = -16
} LibError;

const char *lib_error(int code);

void lib_init(Library *lib);
void lib_free(Library *lib);
int  lib_add_samples(Library *lib, int today);

int  lib_add_book(Library *lib, const char *title, const char *author,
                  const char *isbn, const char *category, int copies);
int  lib_update_book(Library *lib, int id, const char *title, const char *author,
                     const char *isbn, const char *category, int copies);
int  lib_remove_book(Library *lib, int id);
Book *lib_find_book(const Library *lib, int id);
int  lib_available(const Library *lib, const Book *book);
int  lib_book_matches(const Book *book, const char *query);

int  lib_add_member(Library *lib, const char *name, const char *email, const char *phone);
int  lib_update_member(Library *lib, int id, const char *name,
                       const char *email, const char *phone);
int  lib_remove_member(Library *lib, int id);
Member *lib_find_member(const Library *lib, int id);
int  lib_member_loans(const Library *lib, int member_id);

int  lib_issue(Library *lib, int book_id, int member_id, int today);
int  lib_return(Library *lib, int loan_id, int today);
Loan *lib_find_loan(const Library *lib, int id);
int  lib_fine(const Loan *loan, int today);

/* Both return malloc'd text the caller frees, or NULL if out of memory. */
char *lib_save(const Library *lib);
char *lib_to_json(const Library *lib, const char *query, int today);

/* Replaces the contents of lib. On any error lib is left unchanged. */
int  lib_load(Library *lib, const char *text);

int  date_to_days(int year, int month, int day);
void days_to_text(int days, char out[11]);   /* YYYY-MM-DD */

#endif

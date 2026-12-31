#include "library.h"

#include <ctype.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FILE_HEADER "LIBRARY1"

/* ---------- small helpers ---------- */

const char *lib_error(int code)
{
    switch (code) {
    case ERR_MEMORY:           return "Out of memory.";
    case ERR_EMPTY:            return "Fill in the required fields.";
    case ERR_TOO_LONG:         return "One of the fields is too long.";
    case ERR_COPIES:           return "Copies must be from 1 to 999, and not fewer than are on loan.";
    case ERR_NO_BOOK:          return "No book has that ID.";
    case ERR_NO_MEMBER:        return "No member has that ID.";
    case ERR_NO_LOAN:          return "No loan has that ID.";
    case ERR_NO_COPIES:        return "Every copy of this book is on loan.";
    case ERR_LOAN_LIMIT:       return "This member already has 3 books. Return one first.";
    case ERR_ALREADY_HAS:      return "This member already has a copy of this book.";
    case ERR_BOOK_OUT:         return "Copies are still on loan. Return them before removing the book.";
    case ERR_MEMBER_HAS_BOOKS: return "This member still has books. Return them before removing the member.";
    case ERR_RETURNED:         return "This book has already been returned.";
    case ERR_BAD_DATA:         return "This is not a valid library data file.";
    case ERR_DUPLICATE_ISBN:   return "Another book already has this ISBN.";
    case ERR_HAS_OVERDUE:      return "This member has an overdue book. Return it first.";
    default:                   return "Something went wrong.";
    }
}

/* Make room for one more item in a growing array. */
static int grow(void **items, int count, int *cap, size_t item_size)
{
    if (count < *cap) return LIB_OK;
    int new_cap = *cap ? *cap * 2 : 16;
    void *bigger = realloc(*items, (size_t)new_cap * item_size);
    if (!bigger) return ERR_MEMORY;
    *items = bigger;
    *cap = new_cap;
    return LIB_OK;
}

/* Copy text without surrounding spaces. Tabs and newlines become spaces,
 * because the data file uses them as separators. */
static int clean_copy(char *dst, size_t size, const char *src, int required)
{
    while (*src && isspace((unsigned char)*src)) src++;
    size_t len = strlen(src);
    while (len && isspace((unsigned char)src[len - 1])) len--;
    if (required && len == 0) return ERR_EMPTY;
    if (len >= size) return ERR_TOO_LONG;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)src[i];
        dst[i] = (c < 32 || c == 127) ? ' ' : (char)c;
    }
    dst[len] = '\0';
    return LIB_OK;
}

static int contains(const char *text, const char *query)
{
    size_t n = strlen(query);
    if (n == 0) return 1;
    for (; *text; text++) {
        size_t i = 0;
        while (i < n && text[i] &&
               tolower((unsigned char)text[i]) == tolower((unsigned char)query[i])) i++;
        if (i == n) return 1;
    }
    return 0;
}

/* ---------- dates ---------- */

/* Days since 1970-01-01, counting years from March so that the leap day
 * is always the last day of the year. */
int date_to_days(int y, int m, int d)
{
    if (m <= 2) y--;
    int era = y / 400;
    int yoe = y - era * 400;
    int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

void days_to_text(int days, char out[11])
{
    int z = days + 719468;
    int era = z / 146097;
    int doe = z - era * 146097;
    int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    int mp = (5 * doy + 2) / 153;
    int d = doy - (153 * mp + 2) / 5 + 1;
    int m = mp < 10 ? mp + 3 : mp - 9;
    int y = yoe + era * 400 + (m <= 2);
    char text[40];
    snprintf(text, sizeof text, "%04d-%02d-%02d", y, m, d);
    memcpy(out, text, 10);
    out[10] = '\0';
}

/* ---------- library ---------- */

void lib_init(Library *lib)
{
    memset(lib, 0, sizeof *lib);
    lib->next_book_id = lib->next_member_id = lib->next_loan_id = 1;
}

void lib_free(Library *lib)
{
    free(lib->books);
    free(lib->members);
    free(lib->loans);
    lib_init(lib);
}

/* ---------- books ---------- */

Book *lib_find_book(const Library *lib, int id)
{
    for (int i = 0; i < lib->book_count; i++)
        if (lib->books[i].id == id) return &lib->books[i];
    return NULL;
}

static int copies_out(const Library *lib, int book_id)
{
    int out = 0;
    for (int i = 0; i < lib->loan_count; i++)
        if (lib->loans[i].book_id == book_id && !lib->loans[i].returned) out++;
    return out;
}

int lib_available(const Library *lib, const Book *book)
{
    return book->copies - copies_out(lib, book->id);
}

int lib_book_matches(const Book *b, const char *query)
{
    return contains(b->title, query) || contains(b->author, query) ||
           contains(b->isbn, query) || contains(b->category, query);
}

/* Check the fields and build a Book. Nothing is stored unless all are valid. */
static int make_book(const Library *lib, Book *b, int id, const char *title,
                     const char *author, const char *isbn,
                     const char *category, int copies)
{
    int err;
    memset(b, 0, sizeof *b);
    b->id = id;
    if ((err = clean_copy(b->title, sizeof b->title, title, 1))) return err;
    if ((err = clean_copy(b->author, sizeof b->author, author, 1))) return err;
    if ((err = clean_copy(b->isbn, sizeof b->isbn, isbn, 0))) return err;
    if ((err = clean_copy(b->category, sizeof b->category, category, 0))) return err;
    if (copies < 1 || copies > MAX_COPIES) return ERR_COPIES;
    b->copies = copies;
    for (int i = 0; b->isbn[0] && i < lib->book_count; i++)
        if (lib->books[i].id != id && strcmp(lib->books[i].isbn, b->isbn) == 0)
            return ERR_DUPLICATE_ISBN;
    return LIB_OK;
}

static int push_book(Library *lib, const Book *b)
{
    int err = grow((void **)&lib->books, lib->book_count, &lib->book_cap, sizeof(Book));
    if (err) return err;
    lib->books[lib->book_count++] = *b;
    return LIB_OK;
}

int lib_add_book(Library *lib, const char *title, const char *author,
                 const char *isbn, const char *category, int copies)
{
    Book b;
    int err = make_book(lib, &b, lib->next_book_id, title, author, isbn, category, copies);
    if (err || (err = push_book(lib, &b))) return err;
    return lib->next_book_id++;
}

int lib_update_book(Library *lib, int id, const char *title, const char *author,
                    const char *isbn, const char *category, int copies)
{
    Book *old = lib_find_book(lib, id), b;
    if (!old) return ERR_NO_BOOK;
    int err = make_book(lib, &b, id, title, author, isbn, category, copies);
    if (err) return err;
    if (copies < copies_out(lib, id)) return ERR_COPIES;
    *old = b;
    return LIB_OK;
}

int lib_remove_book(Library *lib, int id)
{
    Book *b = lib_find_book(lib, id);
    if (!b) return ERR_NO_BOOK;
    if (copies_out(lib, id)) return ERR_BOOK_OUT;
    size_t after = (size_t)(lib->books + lib->book_count - (b + 1));
    memmove(b, b + 1, after * sizeof *b);
    lib->book_count--;
    return LIB_OK;
}

/* ---------- members ---------- */

Member *lib_find_member(const Library *lib, int id)
{
    for (int i = 0; i < lib->member_count; i++)
        if (lib->members[i].id == id) return &lib->members[i];
    return NULL;
}

int lib_member_loans(const Library *lib, int member_id)
{
    int n = 0;
    for (int i = 0; i < lib->loan_count; i++)
        if (lib->loans[i].member_id == member_id && !lib->loans[i].returned) n++;
    return n;
}

static int make_member(Member *m, int id, const char *name,
                       const char *email, const char *phone)
{
    int err;
    memset(m, 0, sizeof *m);
    m->id = id;
    if ((err = clean_copy(m->name, sizeof m->name, name, 1))) return err;
    if ((err = clean_copy(m->email, sizeof m->email, email, 0))) return err;
    return clean_copy(m->phone, sizeof m->phone, phone, 0);
}

static int push_member(Library *lib, const Member *m)
{
    int err = grow((void **)&lib->members, lib->member_count, &lib->member_cap, sizeof(Member));
    if (err) return err;
    lib->members[lib->member_count++] = *m;
    return LIB_OK;
}

int lib_add_member(Library *lib, const char *name, const char *email, const char *phone)
{
    Member m;
    int err = make_member(&m, lib->next_member_id, name, email, phone);
    if (err || (err = push_member(lib, &m))) return err;
    return lib->next_member_id++;
}

int lib_update_member(Library *lib, int id, const char *name,
                      const char *email, const char *phone)
{
    Member *old = lib_find_member(lib, id), m;
    if (!old) return ERR_NO_MEMBER;
    int err = make_member(&m, id, name, email, phone);
    if (err) return err;
    *old = m;
    return LIB_OK;
}

int lib_remove_member(Library *lib, int id)
{
    Member *m = lib_find_member(lib, id);
    if (!m) return ERR_NO_MEMBER;
    if (lib_member_loans(lib, id)) return ERR_MEMBER_HAS_BOOKS;
    size_t after = (size_t)(lib->members + lib->member_count - (m + 1));
    memmove(m, m + 1, after * sizeof *m);
    lib->member_count--;
    return LIB_OK;
}

/* ---------- loans ---------- */

Loan *lib_find_loan(const Library *lib, int id)
{
    for (int i = 0; i < lib->loan_count; i++)
        if (lib->loans[i].id == id) return &lib->loans[i];
    return NULL;
}

/* The fine so far for a book still out, or the final fine once returned. */
int lib_fine(const Loan *loan, int today)
{
    if (loan->returned) return loan->fine;
    return today > loan->due ? (today - loan->due) * FINE_PER_DAY : 0;
}

static int push_loan(Library *lib, const Loan *loan)
{
    int err = grow((void **)&lib->loans, lib->loan_count, &lib->loan_cap, sizeof(Loan));
    if (err) return err;
    lib->loans[lib->loan_count++] = *loan;
    return LIB_OK;
}

int lib_issue(Library *lib, int book_id, int member_id, int today)
{
    const Book *book = lib_find_book(lib, book_id);
    if (!book) return ERR_NO_BOOK;
    if (!lib_find_member(lib, member_id)) return ERR_NO_MEMBER;
    for (int i = 0; i < lib->loan_count; i++) {
        const Loan *l = &lib->loans[i];
        if (l->member_id != member_id || l->returned) continue;
        if (l->book_id == book_id) return ERR_ALREADY_HAS;
        if (today > l->due) return ERR_HAS_OVERDUE;
    }
    if (lib_member_loans(lib, member_id) >= MAX_LOANS) return ERR_LOAN_LIMIT;
    if (lib_available(lib, book) < 1) return ERR_NO_COPIES;

    Loan loan = { lib->next_loan_id, book_id, member_id, today, today + LOAN_DAYS, 0, 0 };
    int err = push_loan(lib, &loan);
    if (err) return err;
    return lib->next_loan_id++;
}

/* Returns the fine in rupees (0 if on time), or a negative error. */
int lib_return(Library *lib, int loan_id, int today)
{
    Loan *loan = lib_find_loan(lib, loan_id);
    if (!loan) return ERR_NO_LOAN;
    if (loan->returned) return ERR_RETURNED;
    loan->fine = lib_fine(loan, today);
    loan->returned = today;
    return loan->fine;
}

/* ---------- sample data ---------- */

int lib_add_samples(Library *lib, int today)
{
    static const struct { const char *title, *author, *isbn, *category; int copies; } books[] = {
        { "The C Programming Language", "Kernighan and Ritchie", "9780131103627", "Computing", 3 },
        { "Introduction to Algorithms", "Cormen, Leiserson, Rivest, Stein", "9780262033848", "Computing", 2 },
        { "Clean Code", "Robert C. Martin", "9780132350884", "Computing", 2 },
        { "Computer Networks", "Andrew S. Tanenbaum", "9780132126953", "Computing", 2 },
        { "Pride and Prejudice", "Jane Austen", "9780141439518", "Fiction", 1 },
        { "Moth Smoke", "Mohsin Hamid", "9781594486609", "Fiction", 2 },
        { "The Reluctant Fundamentalist", "Mohsin Hamid", "9780156034029", "Fiction", 2 },
        { "Ice-Candy-Man", "Bapsi Sidhwa", "9780140117677", "Fiction", 1 },
        { "A Brief History of Time", "Stephen Hawking", "9780553380163", "Science", 2 },
        { "Cosmos", "Carl Sagan", "9780345539434", "Science", 1 },
        { "Sapiens", "Yuval Noah Harari", "9780062316097", "History", 3 },
        { "The Silk Roads", "Peter Frankopan", "9781101912379", "History", 1 },
    };
    static const char *members[][3] = {
        { "Ayesha Khan", "ayesha@example.com", "" },
        { "Bilal Ahmed", "bilal@example.com", "" },
        { "Sana Malik", "sana@example.com", "" },
        { "Omar Farooq", "omar@example.com", "" },
    };
    int book[sizeof books / sizeof *books], member[sizeof members / sizeof *members];

    for (size_t i = 0; i < sizeof books / sizeof *books; i++)
        if ((book[i] = lib_add_book(lib, books[i].title, books[i].author, books[i].isbn,
                                    books[i].category, books[i].copies)) < 0) return book[i];
    for (size_t i = 0; i < sizeof members / sizeof *members; i++)
        if ((member[i] = lib_add_member(lib, members[i][0], members[i][1], members[i][2])) < 0)
            return member[i];

    int loans[][3] = { { 4, 1, 19 }, { 0, 0, 6 }, { 9, 2, 3 }, { 10, 0, 1 } };
    for (size_t i = 0; i < sizeof loans / sizeof *loans; i++) {
        int id = lib_issue(lib, book[loans[i][0]], member[loans[i][1]], today - loans[i][2]);
        if (id < 0) return id;
    }
    return LIB_OK;
}

/* ---------- growing text buffer ---------- */

typedef struct { char *text; size_t len, cap; int failed; } Text;

static void text_add(Text *t, const char *s, size_t n)
{
    if (t->failed) return;
    if (t->len + n + 1 > t->cap) {
        size_t cap = (t->len + n + 1) * 2;
        char *bigger = realloc(t->text, cap);
        if (!bigger) { t->failed = 1; return; }
        t->text = bigger;
        t->cap = cap;
    }
    memcpy(t->text + t->len, s, n);
    t->len += n;
    t->text[t->len] = '\0';
}

/* For short pieces only: numbers, dates and record layouts. */
#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
static void text_printf(Text *t, const char *fmt, ...)
{
    char piece[640];
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(piece, sizeof piece, fmt, args);
    va_end(args);
    if (n < 0 || (size_t)n >= sizeof piece) t->failed = 1;
    else text_add(t, piece, (size_t)n);
}

static void text_json(Text *t, const char *key, const char *value)
{
    text_printf(t, ",\"%s\":\"", key);
    for (; *value; value++) {
        unsigned char c = (unsigned char)*value;
        if (c == '"' || c == '\\') text_add(t, "\\", 1);
        if (c < 32) text_printf(t, "\\u%04x", c);
        else text_add(t, value, 1);
    }
    text_add(t, "\"", 1);
}

static char *text_finish(Text *t)
{
    if (!t->failed) return t->text;
    free(t->text);
    return NULL;
}

/* ---------- saving and loading ---------- */

/* One record per line, fields separated by tabs:
 *   LIBRARY1 next_book next_member next_loan
 *   B id copies title author isbn category
 *   M id name email phone
 *   L id book member issued due returned fine                              */
char *lib_save(const Library *lib)
{
    Text t = { 0 };
    text_printf(&t, FILE_HEADER "\t%d\t%d\t%d\n",
                lib->next_book_id, lib->next_member_id, lib->next_loan_id);
    for (int i = 0; i < lib->book_count; i++) {
        const Book *b = &lib->books[i];
        text_printf(&t, "B\t%d\t%d\t%s\t%s\t%s\t%s\n", b->id, b->copies,
                    b->title, b->author, b->isbn, b->category);
    }
    for (int i = 0; i < lib->member_count; i++) {
        const Member *m = &lib->members[i];
        text_printf(&t, "M\t%d\t%s\t%s\t%s\n", m->id, m->name, m->email, m->phone);
    }
    for (int i = 0; i < lib->loan_count; i++) {
        const Loan *l = &lib->loans[i];
        text_printf(&t, "L\t%d\t%d\t%d\t%d\t%d\t%d\t%d\n", l->id, l->book_id,
                    l->member_id, l->issued, l->due, l->returned, l->fine);
    }
    return text_finish(&t);
}

#define MAX_FIELDS 8

static int split(char *line, char *fields[MAX_FIELDS])
{
    int n = 0;
    fields[n++] = line;
    for (; *line; line++) {
        if (*line != '\t') continue;
        if (n == MAX_FIELDS) return -1;
        *line = '\0';
        fields[n++] = line + 1;
    }
    return n;
}

static int to_int(const char *s, int *out)
{
    char *end;
    long v = strtol(s, &end, 10);
    if (end == s || *end || v < 0 || v > 100000000L) return ERR_BAD_DATA;
    *out = (int)v;
    return LIB_OK;
}

static int load_line(Library *lib, char *line)
{
    char *f[MAX_FIELDS];
    int n = split(line, f), v[MAX_FIELDS] = { 0 }, err;

    if (n == 7 && strcmp(f[0], "B") == 0) {
        Book b;
        if (to_int(f[1], &v[1]) || to_int(f[2], &v[2])) return ERR_BAD_DATA;
        if (v[1] < 1 || v[1] >= lib->next_book_id || lib_find_book(lib, v[1])) return ERR_BAD_DATA;
        if (make_book(lib, &b, v[1], f[3], f[4], f[5], f[6], v[2])) return ERR_BAD_DATA;
        return push_book(lib, &b);
    }
    if (n == 5 && strcmp(f[0], "M") == 0) {
        Member m;
        if (to_int(f[1], &v[1])) return ERR_BAD_DATA;
        if (v[1] < 1 || v[1] >= lib->next_member_id || lib_find_member(lib, v[1])) return ERR_BAD_DATA;
        if (make_member(&m, v[1], f[2], f[3], f[4])) return ERR_BAD_DATA;
        return push_member(lib, &m);
    }
    if (n == 8 && strcmp(f[0], "L") == 0) {
        for (int i = 1; i < 8; i++)
            if ((err = to_int(f[i], &v[i]))) return err;
        Loan l = { v[1], v[2], v[3], v[4], v[5], v[6], v[7] };
        if (l.id < 1 || l.id >= lib->next_loan_id || lib_find_loan(lib, l.id)) return ERR_BAD_DATA;
        /* Old loans may name a removed book or member; open loans may not. */
        if (!l.returned) {
            const Book *b = lib_find_book(lib, l.book_id);
            if (!b || !lib_find_member(lib, l.member_id) || lib_available(lib, b) < 1)
                return ERR_BAD_DATA;
        }
        return push_loan(lib, &l);
    }
    return ERR_BAD_DATA;
}

int lib_load(Library *lib, const char *text)
{
    Library fresh;
    char *copy = malloc(strlen(text) + 1), *line = copy;
    int err = LIB_OK, first = 1;
    if (!copy) return ERR_MEMORY;
    strcpy(copy, text);
    lib_init(&fresh);

    while (line && *line && !err) {
        char *next = strchr(line, '\n');
        if (next) *next++ = '\0';
        size_t len = strlen(line);
        if (len && line[len - 1] == '\r') line[len - 1] = '\0';
        if (first) {
            char *f[MAX_FIELDS];
            if (split(line, f) != 4 || strcmp(f[0], FILE_HEADER) != 0 ||
                to_int(f[1], &fresh.next_book_id) || to_int(f[2], &fresh.next_member_id) ||
                to_int(f[3], &fresh.next_loan_id) || fresh.next_book_id < 1 ||
                fresh.next_member_id < 1 || fresh.next_loan_id < 1) err = ERR_BAD_DATA;
            first = 0;
        } else if (*line) {
            err = load_line(&fresh, line);
        }
        line = next;
    }
    if (first) err = ERR_BAD_DATA;
    free(copy);
    if (err) { lib_free(&fresh); return err; }
    lib_free(lib);
    *lib = fresh;
    return LIB_OK;
}

/* ---------- JSON for the web page ---------- */

char *lib_to_json(const Library *lib, const char *query, int today)
{
    Text t = { 0 };
    char date[11];

    text_printf(&t, "{\"loanDays\":%d,\"finePerDay\":%d,\"maxLoans\":%d,\"books\":[",
                LOAN_DAYS, FINE_PER_DAY, MAX_LOANS);
    for (int i = 0; i < lib->book_count; i++) {
        const Book *b = &lib->books[i];
        text_printf(&t, "%s{\"id\":%d,\"copies\":%d,\"available\":%d,\"match\":%s", i ? "," : "",
                    b->id, b->copies, lib_available(lib, b),
                    lib_book_matches(b, query) ? "true" : "false");
        text_json(&t, "title", b->title);
        text_json(&t, "author", b->author);
        text_json(&t, "isbn", b->isbn);
        text_json(&t, "category", b->category);
        text_add(&t, "}", 1);
    }
    text_printf(&t, "],\"members\":[");
    for (int i = 0; i < lib->member_count; i++) {
        const Member *m = &lib->members[i];
        text_printf(&t, "%s{\"id\":%d,\"loans\":%d", i ? "," : "",
                    m->id, lib_member_loans(lib, m->id));
        text_json(&t, "name", m->name);
        text_json(&t, "email", m->email);
        text_json(&t, "phone", m->phone);
        text_add(&t, "}", 1);
    }
    text_printf(&t, "],\"loans\":[");
    for (int i = 0; i < lib->loan_count; i++) {
        const Loan *l = &lib->loans[i];
        const Book *b = lib_find_book(lib, l->book_id);
        const Member *m = lib_find_member(lib, l->member_id);
        text_printf(&t, "%s{\"id\":%d,\"open\":%s,\"overdue\":%s,\"fine\":%d", i ? "," : "", l->id,
                    l->returned ? "false" : "true",
                    !l->returned && today > l->due ? "true" : "false", lib_fine(l, today));
        text_json(&t, "book", b ? b->title : "Removed book");
        text_json(&t, "member", m ? m->name : "Removed member");
        days_to_text(l->issued, date);
        text_json(&t, "issued", date);
        days_to_text(l->due, date);
        text_json(&t, "due", date);
        if (l->returned) days_to_text(l->returned, date);
        text_json(&t, "returned", l->returned ? date : "");
        text_add(&t, "}", 1);
    }
    text_printf(&t, "]}");
    return text_finish(&t);
}

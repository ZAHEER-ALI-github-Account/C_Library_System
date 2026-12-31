/* main.c - the terminal version. Data is kept in data/library.dat. */
#include "library.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char *data_path = "data/library.dat";

static int today(void)
{
    time_t now = time(NULL);
    const struct tm *t = localtime(&now);
    return date_to_days(t->tm_year + 1900, t->tm_mon + 1, t->tm_mday);
}

/* ---------- input ---------- */

/* Read one line. Ends the program cleanly if input is closed (Ctrl+D). */
static void ask(const char *prompt, char *out, size_t size)
{
    printf("%s: ", prompt);
    fflush(stdout);
    if (!fgets(out, (int)size, stdin)) { printf("\n"); exit(0); }
    char *end = strchr(out, '\n');
    if (end) { *end = '\0'; return; }
    for (int c = getchar(); c != '\n' && c != EOF; c = getchar()) { }
}

static int ask_int(const char *prompt)
{
    char line[32], *end;
    for (;;) {
        ask(prompt, line, sizeof line);
        long n = strtol(line, &end, 10);
        if (end != line && *end == '\0' && n >= 0 && n <= 100000000L) return (int)n;
        printf("Enter a whole number.\n");
    }
}

/* Like ask, but pressing Enter keeps the current value. */
static void ask_edit(const char *label, const char *current, char *out, size_t size)
{
    char prompt[200];
    snprintf(prompt, sizeof prompt, "%s [%s]", label, current);
    ask(prompt, out, size);
    if (!*out) snprintf(out, size, "%s", current);
}

/* ---------- file ---------- */

static int load_file(Library *lib)
{
    FILE *f = fopen(data_path, "rb");
    if (!f) return errno == ENOENT ? 1 : ERR_BAD_DATA;   /* 1 = first run */
    char *text = NULL;
    size_t len = 0, cap = 0, n;
    do {
        if (len + 4096 + 1 > cap) {
            cap = (len + 4096 + 1) * 2;
            char *bigger = realloc(text, cap);
            if (!bigger) { free(text); fclose(f); return ERR_MEMORY; }
            text = bigger;
        }
        n = fread(text + len, 1, 4096, f);
        len += n;
    } while (n > 0);
    int failed = ferror(f);
    fclose(f);
    text[len] = '\0';
    int err = failed ? ERR_BAD_DATA : lib_load(lib, text);
    free(text);
    return err;
}

/* Write a new file, then swap it in, so a crash cannot leave half a file. */
static void save_file(const Library *lib)
{
    char temp[512];
    char *text = lib_save(lib);
    snprintf(temp, sizeof temp, "%s.tmp", data_path);
    FILE *f = text ? fopen(temp, "wb") : NULL;
    int ok = f != NULL;
    if (f) {
        size_t len = strlen(text);
        ok = fwrite(text, 1, len, f) == len;
        if (fclose(f) != 0) ok = 0;
    }
#ifdef _WIN32
    if (ok) remove(data_path);   /* rename does not overwrite on Windows */
#endif
    if (ok && rename(temp, data_path) != 0) ok = 0;
    if (!ok) printf("Could not save to %s. Check that the folder exists.\n", data_path);
    free(text);
}

/* Print the outcome of a change and save if it worked. */
static void finish(const Library *lib, int result, const char *success)
{
    if (result < 0) { printf("%s\n", lib_error(result)); return; }
    printf("%s\n", success);
    save_file(lib);
}

/* ---------- lists ---------- */

static void list_books(const Library *lib, const char *query)
{
    int shown = 0;
    printf("\n%-5s %-34s %-24s %-14s %s\n", "ID", "Title", "Author", "Category", "Available");
    for (int i = 0; i < lib->book_count; i++) {
        const Book *b = &lib->books[i];
        if (!lib_book_matches(b, query)) continue;
        printf("%-5d %-34.34s %-24.24s %-14.14s %d of %d\n", b->id, b->title, b->author,
               b->category, lib_available(lib, b), b->copies);
        shown++;
    }
    if (!shown) printf("No books found.\n");
}

static void list_members(const Library *lib)
{
    printf("\n%-5s %-26s %-28s %-16s %s\n", "ID", "Name", "Email", "Phone", "Books");
    for (int i = 0; i < lib->member_count; i++) {
        const Member *m = &lib->members[i];
        printf("%-5d %-26.26s %-28.28s %-16.16s %d\n", m->id, m->name, m->email, m->phone,
               lib_member_loans(lib, m->id));
    }
    if (!lib->member_count) printf("No members yet.\n");
}

static void list_loans(const Library *lib, int open_only)
{
    int shown = 0, now = today();
    printf("\n%-5s %-30s %-20s %-11s %-11s %s\n", "ID", "Book", "Member", "Due", "Returned", "Fine");
    for (int i = 0; i < lib->loan_count; i++) {
        const Loan *l = &lib->loans[i];
        if (open_only && l->returned) continue;
        const Book *b = lib_find_book(lib, l->book_id);
        const Member *m = lib_find_member(lib, l->member_id);
        char due[11], back[11] = "-";
        days_to_text(l->due, due);
        if (l->returned) days_to_text(l->returned, back);
        printf("%-5d %-30.30s %-20.20s %-11s %-11s Rs %d%s\n", l->id,
               b ? b->title : "Removed book", m ? m->name : "Removed member", due, back,
               lib_fine(l, now), !l->returned && now > l->due ? "  OVERDUE" : "");
        shown++;
    }
    if (!shown) printf("No loans to show.\n");
}

/* ---------- menu actions ---------- */

static void add_book(Library *lib)
{
    char title[256], author[256], isbn[64], category[128];
    ask("Title", title, sizeof title);
    ask("Author", author, sizeof author);
    ask("ISBN (optional)", isbn, sizeof isbn);
    ask("Category (optional)", category, sizeof category);
    int copies = ask_int("Copies");
    finish(lib, lib_add_book(lib, title, author, isbn, category, copies), "Book added.");
}

static void edit_book(Library *lib)
{
    char title[256], author[256], isbn[64], category[128], copies[32], now[32];
    int id = ask_int("Book ID");
    const Book *b = lib_find_book(lib, id);
    if (!b) { printf("%s\n", lib_error(ERR_NO_BOOK)); return; }
    printf("Press Enter to keep the value in brackets.\n");
    ask_edit("Title", b->title, title, sizeof title);
    ask_edit("Author", b->author, author, sizeof author);
    ask_edit("ISBN", b->isbn, isbn, sizeof isbn);
    ask_edit("Category", b->category, category, sizeof category);
    snprintf(now, sizeof now, "%d", b->copies);
    ask_edit("Copies", now, copies, sizeof copies);
    finish(lib, lib_update_book(lib, id, title, author, isbn, category, atoi(copies)), "Book saved.");
}

static void add_member(Library *lib)
{
    char name[256], email[256], phone[64];
    ask("Name", name, sizeof name);
    ask("Email (optional)", email, sizeof email);
    ask("Phone (optional)", phone, sizeof phone);
    finish(lib, lib_add_member(lib, name, email, phone), "Member added.");
}

static void issue_book(Library *lib)
{
    char message[64], due[11];
    list_books(lib, "");
    int book = ask_int("Book ID");
    list_members(lib);
    int member = ask_int("Member ID");
    days_to_text(today() + LOAN_DAYS, due);
    snprintf(message, sizeof message, "Book issued. Due back on %s.", due);
    finish(lib, lib_issue(lib, book, member, today()), message);
}

static void return_book(Library *lib)
{
    char message[64];
    list_loans(lib, 1);
    int fine = lib_return(lib, ask_int("Loan ID"), today());
    snprintf(message, sizeof message, "Book returned. Fine: Rs %d.", fine);
    finish(lib, fine, message);
}

int main(int argc, char **argv)
{
    Library lib;
    char line[256];
    if (argc > 1) data_path = argv[1];
    lib_init(&lib);

    int status = load_file(&lib);
    if (status < 0) {
        /* Stop here: carrying on would overwrite a file that may be fixable. */
        fprintf(stderr, "Could not read %s: %s\n", data_path, lib_error(status));
        return 1;
    }
    if (status == 1) {
        ask("No data yet. Add sample books and members? (y/n)", line, sizeof line);
        if (line[0] == 'y' || line[0] == 'Y')
            finish(&lib, lib_add_samples(&lib, today()), "Samples added.");
    }

    for (;;) {
        printf("\nLibrary Management System\n"
               " 1  List books        7  List members\n"
               " 2  Search books      8  Add member\n"
               " 3  Add book          9  Remove member\n"
               " 4  Edit book        10  Books on loan\n"
               " 5  Remove book      11  Loan history\n"
               " 6  Issue book       12  Return book\n"
               " 0  Exit\n");
        switch (ask_int("Choose")) {
        case 0:  lib_free(&lib); return 0;
        case 1:  list_books(&lib, ""); break;
        case 2:  ask("Title, author, ISBN or category", line, sizeof line);
                 list_books(&lib, line); break;
        case 3:  add_book(&lib); break;
        case 4:  edit_book(&lib); break;
        case 5:  finish(&lib, lib_remove_book(&lib, ask_int("Book ID")), "Book removed."); break;
        case 6:  issue_book(&lib); break;
        case 7:  list_members(&lib); break;
        case 8:  add_member(&lib); break;
        case 9:  finish(&lib, lib_remove_member(&lib, ask_int("Member ID")), "Member removed."); break;
        case 10: list_loans(&lib, 1); break;
        case 11: list_loans(&lib, 0); break;
        case 12: return_book(&lib); break;
        default: printf("Choose a number from the menu.\n");
        }
    }
}

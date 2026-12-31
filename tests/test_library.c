#include "../src/library.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, checks;
#define CHECK(x) do { checks++; if (!(x)) { failures++; \
    printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)

int main(void)
{
    Library lib, other;
    char d[11];
    lib_init(&lib);
    lib_init(&other);

    /* dates */
    CHECK(date_to_days(1970, 1, 1) == 0);
    days_to_text(date_to_days(2028, 2, 29), d); CHECK(!strcmp(d, "2028-02-29"));
    days_to_text(date_to_days(2026, 12, 31) + 1, d); CHECK(!strcmp(d, "2027-01-01"));

    /* books */
    int b1 = lib_add_book(&lib, "  Cosmos\t", "Carl \"Sagan\"", "111", "Science", 1);
    int b2 = lib_add_book(&lib, "اردو کتاب", "Author", "", "", 5);
    int b3 = lib_add_book(&lib, "Third", "Author", "", "", 5);
    int b4 = lib_add_book(&lib, "Fourth", "Author", "", "", 5);
    CHECK(b1 == 1 && b4 == 4);
    CHECK(!strcmp(lib_find_book(&lib, b1)->title, "Cosmos"));
    CHECK(lib_add_book(&lib, "   ", "A", "", "", 1) == ERR_EMPTY);
    CHECK(lib_add_book(&lib, "T", "A", "", "", 0) == ERR_COPIES);
    CHECK(lib_add_book(&lib, "T", "A", "111", "", 1) == ERR_DUPLICATE_ISBN);
    char big[300]; memset(big, 'x', 299); big[299] = 0;
    CHECK(lib_add_book(&lib, big, "A", "", "", 1) == ERR_TOO_LONG);
    CHECK(lib_book_matches(lib_find_book(&lib, b1), "SAGAN"));
    CHECK(!lib_book_matches(lib_find_book(&lib, b1), "history"));

    /* issuing */
    int m1 = lib_add_member(&lib, "Ali", "", ""), m2 = lib_add_member(&lib, "Sara", "", "");
    int l1 = lib_issue(&lib, b1, m1, 1000);
    CHECK(l1 == 1);
    CHECK(lib_available(&lib, lib_find_book(&lib, b1)) == 0);
    CHECK(lib_issue(&lib, b1, m2, 1000) == ERR_NO_COPIES);
    CHECK(lib_issue(&lib, b1, m1, 1000) == ERR_ALREADY_HAS);
    CHECK(lib_issue(&lib, 99, m1, 1000) == ERR_NO_BOOK);
    CHECK(lib_issue(&lib, b2, 99, 1000) == ERR_NO_MEMBER);
    CHECK(lib_issue(&lib, b2, m1, 1000 + LOAN_DAYS + 1) == ERR_HAS_OVERDUE);
    CHECK(lib_issue(&lib, b2, m1, 1000) > 0 && lib_issue(&lib, b3, m1, 1000) > 0);
    CHECK(lib_issue(&lib, b4, m1, 1000) == ERR_LOAN_LIMIT);
    CHECK(lib_remove_book(&lib, b1) == ERR_BOOK_OUT);
    CHECK(lib_remove_member(&lib, m1) == ERR_MEMBER_HAS_BOOKS);

    /* returning */
    CHECK(lib_fine(lib_find_loan(&lib, l1), 1000 + LOAN_DAYS) == 0);
    CHECK(lib_return(&lib, l1, 1000 + LOAN_DAYS + 3) == 3 * FINE_PER_DAY);
    CHECK(lib_fine(lib_find_loan(&lib, l1), 9000) == 3 * FINE_PER_DAY);
    CHECK(lib_return(&lib, l1, 1020) == ERR_RETURNED);
    CHECK(lib_remove_book(&lib, b1) == LIB_OK && !lib_find_book(&lib, b1));

    /* save and load give back the same data */
    char *a = lib_save(&lib);
    CHECK(lib_load(&other, a) == LIB_OK);
    char *b = lib_save(&other);
    CHECK(!strcmp(a, b));
    CHECK(lib_add_book(&other, "New", "A", "", "", 1) == 5);

    /* a bad file is refused and leaves the data alone */
    int before = other.book_count;
    CHECK(lib_load(&other, "") == ERR_BAD_DATA);
    CHECK(lib_load(&other, "hello") == ERR_BAD_DATA);
    CHECK(lib_load(&other, "LIBRARY1\t2\t2\t2\nL\t1\t1\t1\t5\t9\t0\t0\n") == ERR_BAD_DATA);
    CHECK(other.book_count == before);

    char *json = lib_to_json(&lib, "", 1000);
    CHECK(json && strstr(json, "Removed book"));
    free(a); free(b); free(json);

    lib_free(&lib);
    CHECK(lib_add_samples(&lib, 20000) == LIB_OK);
    lib_free(&lib);
    lib_free(&other);
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}

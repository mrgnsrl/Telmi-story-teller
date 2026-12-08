#ifndef STORYTELLER_ARRAY_HELPER__
#define STORYTELLER_ARRAY_HELPER__

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

// Natural order: numbers compared by value, so "Saison 2" comes before "Saison 10" (alphabetical order put
// "Saison 1, Saison 10, Saison 2..." in the folders, and track 10 before track 2). Leading zeros are ignored
// ("03" == "3"); everything else is compared byte by byte, as strcmp does.
static int string_compareNatural(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0') {
        if (isdigit((unsigned char) *a) && isdigit((unsigned char) *b)) {
            const char *sa = a, *sb = b;
            while (*sa == '0') {
                sa++;
            }
            while (*sb == '0') {
                sb++;
            }
            const char *ea = sa, *eb = sb;
            while (isdigit((unsigned char) *ea)) {
                ea++;
            }
            while (isdigit((unsigned char) *eb)) {
                eb++;
            }
            size_t la = (size_t) (ea - sa), lb = (size_t) (eb - sb);
            if (la != lb) {
                return la < lb ? -1 : 1;
            }
            int cmp = strncmp(sa, sb, la);
            if (cmp != 0) {
                return cmp;
            }
            // same value: the one with fewer leading zeros first, so that the order stays total
            if ((ea - a) != (eb - b)) {
                return (ea - a) < (eb - b) ? -1 : 1;
            }
            a = ea;
            b = eb;
            continue;
        }
        if (*a != *b) {
            return (unsigned char) *a - (unsigned char) *b;
        }
        a++;
        b++;
    }
    return (unsigned char) *a - (unsigned char) *b;
}

static int compareAlpha(const void* a, const void* b)
{
    return string_compareNatural(*(const char**)a, *(const char**)b);
}

void sort(char** arr, int n)
{
    qsort(arr, n, sizeof(const char*), compareAlpha);
}

#endif // STORYTELLER_ARRAY_HELPER__

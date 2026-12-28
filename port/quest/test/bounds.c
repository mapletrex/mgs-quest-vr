/* Test builds only: names every place where the game reads past the end of a table while it plays. Once per place. */
#include <stdio.h>
struct loc { const char *file; unsigned line, col; }; struct type { unsigned short kind, info; char name[]; };
struct oob { struct loc at; struct type *array, *index; };
void __ubsan_handle_out_of_bounds(struct oob *d, unsigned i)
{
    static struct { struct oob *d; unsigned i; } seen[4096]; static int n; int k;
    for (k = 0; k < n; k++) if (seen[k].d == d && seen[k].i == i) return;
    if (n < 4096) { seen[n].d = d; seen[n++].i = i; }
    const char *f = d->at.file, *b = f; for (; *f; f++) if (*f == '/') b = f + 1;
    printf("[bounds] %s:%u:%u entry %d of %s\n", b, d->at.line, d->at.col, (int)i, d->array->name);
}
void __ubsan_handle_out_of_bounds_abort(struct oob *d, unsigned i) { __ubsan_handle_out_of_bounds(d, i); }

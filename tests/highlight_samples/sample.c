/* A block comment that goes on
 * over two lines, TODO with a note */
#include <stdio.h>
#define LIMIT 0x2F /* a comment behind it */
#if 0
int never(void);
#endif
static const char *names[] = {"one\n", "two %5.2f", 'c'};

int main(int argc, char **argv) {
    // a line comment that goes on \
       in the next line
    unsigned long n = 42UL + 017 + 1.5e-3f;
    for (int i = 0; i < argc; ++i)
        printf("%s: %d\t%%\n", argv[i], i); /* "no string" */
    return n == NULL ? 0 : 'x';
}

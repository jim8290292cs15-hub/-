#include <stdio.h>
#include <string.h>
#include "store.h"

int main(void)
{
    Store store;
    char line[130];

    store_init(&store);
    while (fgets(line, sizeof line, stdin) != NULL) {
        size_t length = strlen(line);
        if (length > 0 && line[length - 1] == '\n') {
            line[length - 1] = '\0';
        }
        if (!store_execute(&store, line)) {
            break;
        }
    }
    store_free(&store);
    return 0;
}
